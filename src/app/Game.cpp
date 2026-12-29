#include "app/Game.h"
#include <SDL.h>
#include <algorithm>
#include <chrono>
#include <utility>

namespace app {
using namespace GameConfig;
namespace {
constexpr float gameOverDuration = kGameOverHudFadeSeconds + kGameOverPanelDropSeconds;
constexpr float helpDuration = 7;

SDL_Keycode menuKey(Uint8 button) {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
        return SDLK_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        return SDLK_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
        return SDLK_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
        return SDLK_RIGHT;
    case SDL_CONTROLLER_BUTTON_A:
        return SDLK_RETURN;
    case SDL_CONTROLLER_BUTTON_B:
    case SDL_CONTROLLER_BUTTON_START:
        return SDLK_ESCAPE;
    default:
        return SDLK_UNKNOWN;
    }
}
} // namespace

Game::Game(std::filesystem::path settingsFile, bool visible, std::filesystem::path assetRoot)
    : renderer_(std::move(assetRoot), std::move(settingsFile), visible),
      controllersInitialized_(SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0) {}

Game::~Game() {
    if (controller_)
        SDL_GameControllerClose(controller_);
    if (controllersInitialized_)
        SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
}

int Game::run() {
    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    for (;;) {
        const auto now = Clock::now();
        if (!runFrame(std::chrono::duration<float>(now - previous).count()))
            return 0;
        previous = now;
    }
}

bool Game::runFrame(float elapsed) {
    const auto frameStart = phase_;

    handleEvents();
    if (pointer_.clickDelay > 0 && (pointer_.clickDelay -= elapsed) <= 0 && phase_ != Phase::Quit) {
        selection_ = std::exchange(pointer_.down, -1);
        activate();
    }
    if (phase_ == Phase::Quit)
        return false;

    if (phase_ != Phase::Playing)
        menuTime_ += elapsed;
    if (phase_ == Phase::Menu) {
        renderer_.renderMenu(menuTime_, selection_, pointer_.pressed());
        return true;
    }
    if (phase_ == Phase::Playing && frameStart == Phase::Playing) {
        helpElapsed_ = std::min(helpDuration, helpElapsed_ + elapsed);
        cameraElapsed_ = std::min(kCameraTransitionSeconds, cameraElapsed_ + elapsed);
        clock_.advance(elapsed, [this](float dt) { simulation_.update(dt); });
        if (simulation_.state().gameOver()) {
            phase_ = Phase::GameOver;
            showPage(MenuPage::GameOver);
        }
    } else if (phase_ == Phase::GameOver) {
        gameOverElapsed_ += elapsed;
    }

    renderer_.render(simulation_.state(), {.remainder = clock_.remainder(),
                                           .cameraBlend = cameraElapsed_ / kCameraTransitionSeconds,
                                           .controlsHelpAlpha = std::min(1.f, helpDuration - helpElapsed_),
                                           .gameOverElapsed = gameOverElapsed_,
                                           .selection = selection_,
                                           .pressed = pointer_.pressed(),
                                           .paused = phase_ == Phase::Paused,
                                           .menuTime = menuTime_});
    return true;
}

void Game::handleEvents() {
    SDL_Event event;
    while (phase_ != Phase::Quit && SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            phase_ = Phase::Quit;
            return;
        }
        if (event.type == SDL_CONTROLLERDEVICEADDED && !controller_ && SDL_IsGameController(event.cdevice.which))
            controller_ = SDL_GameControllerOpen(event.cdevice.which);
        if (event.type == SDL_CONTROLLERDEVICEREMOVED && controller_ && !SDL_GameControllerGetAttached(controller_))
            SDL_GameControllerClose(std::exchange(controller_, nullptr));

        const bool menu = phase_ != Phase::Playing;
        if (pointer_.clickDelay > 0 || (phase_ == Phase::GameOver && gameOverElapsed_ < gameOverDuration))
            continue;
        if (menu && event.type == SDL_MOUSEWHEEL) {
            const int steps = event.wheel.y % renderer_.menuItemCount();
            moveSelection(event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? steps : -steps);
            continue;
        }
        if (menu &&
            (event.type == SDL_MOUSEMOTION || event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP)) {
            handlePointer(event);
            continue;
        }

        SDL_Keycode key;
        if (event.type == SDL_CONTROLLERBUTTONDOWN && (menu || event.cbutton.button == SDL_CONTROLLER_BUTTON_START))
            key = menuKey(event.cbutton.button);
        else if (event.type == SDL_KEYDOWN) {
            key = event.key.keysym.sym;
            const bool scroll = key == SDLK_UP || key == SDLK_DOWN || key == SDLK_w || key == SDLK_s;
            if (event.key.repeat && !(menu && scroll))
                continue;
        } else {
            continue;
        }

        switch (key) {
        case SDLK_UP:
        case SDLK_w:
        case SDLK_DOWN:
        case SDLK_s:
            if (menu)
                moveSelection(key == SDLK_UP || key == SDLK_w ? -1 : 1);
            break;
        case SDLK_LEFT:
        case SDLK_a:
        case SDLK_RIGHT:
        case SDLK_d: {
            const int direction = key == SDLK_LEFT || key == SDLK_a ? -1 : 1;
            if (menu)
                renderer_.adjustMenuItem(selection_, direction);
            else
                simulation_.moveLane(direction);
            break;
        }
        case SDLK_RETURN:
        case SDLK_SPACE:
            if (menu)
                activate();
            break;
        case SDLK_ESCAPE:
            if (menu)
                back();
            else {
                phase_ = Phase::Paused;
                showPage(MenuPage::Pause);
            }
            break;
        case SDLK_BACKSPACE:
            if (menu && renderer_.menuPage() != MenuPage::Main)
                back();
            break;
        }
    }
}

void Game::handlePointer(const SDL_Event& event) {
    if (event.type == SDL_MOUSEMOTION) {
        pointer_.hover = renderer_.menuHitTest(event.motion.x, event.motion.y);
        if (pointer_.hover >= 0)
            selection_ = pointer_.hover;
        return;
    }
    if (event.button.button != SDL_BUTTON_LEFT)
        return;
    const int x = event.button.x, y = event.button.y;
    const int icon = renderer_.developerIconHitTest(x, y);
    pointer_.hover = renderer_.menuHitTest(x, y);
    if (event.type == SDL_MOUSEBUTTONDOWN) {
        pointer_.iconDown = icon;
        pointer_.down = icon < 0 ? pointer_.hover : -1;
        if (pointer_.down >= 0)
            selection_ = pointer_.down;
    } else if (pointer_.iconDown >= 0) {
        if (icon == pointer_.iconDown) {
            renderer_.clickDeveloperIcon(icon, event.button.clicks >= 2 && pointer_.lastIcon == icon);
            pointer_.lastIcon = icon;
        }
        pointer_.iconDown = -1;
    } else if (pointer_.pressed() >= 0) {
        pointer_.clickDelay = .14f;
    } else {
        pointer_.down = -1;
    }
}

void Game::moveSelection(int steps) {
    const int count = renderer_.menuItemCount();
    selection_ = (selection_ + steps + count) % count;
    pointer_.down = pointer_.hover = -1;
}

void Game::showPage(MenuPage page, int selection) {
    selection_ = selection;
    pointer_ = {};
    renderer_.setMenuPage(page, selection);
}

void Game::showMainMenu() {
    simulation_.reset();
    phase_ = Phase::Menu;
    showPage(MenuPage::Main);
}

void Game::startRun() {
    simulation_.reset();
    clock_.reset();
    cameraElapsed_ = gameOverElapsed_ = 0;
    if (helpElapsed_ < 0)
        helpElapsed_ = 0;
    pointer_ = {};
    phase_ = Phase::Playing;
}

void Game::back() {
    switch (renderer_.menuPage()) {
    case MenuPage::Main:
        break;
    case MenuPage::Options:
        if (phase_ == Phase::Paused)
            showPage(MenuPage::Pause, 2);
        else
            showPage(MenuPage::Main, 1);
        break;
    case MenuPage::AdvancedOptions:
        showPage(MenuPage::Options);
        moveSelection(-2); // Advanced is just above Back.
        break;
    case MenuPage::Credits:
        showPage(MenuPage::Main, 2);
        break;
    case MenuPage::GameOver:
        showMainMenu();
        break;
    case MenuPage::Pause:
        pointer_ = {};
        phase_ = Phase::Playing;
        break;
    case MenuPage::Quit:
        showPage(MenuPage::Pause, 3);
        break;
    }
}

void Game::activate() {
    switch (renderer_.menuPage()) {
    case MenuPage::Options:
    case MenuPage::AdvancedOptions:
        if (selection_ == renderer_.menuItemCount() - 1)
            back();
        else if (renderer_.menuPage() == MenuPage::Options && selection_ == renderer_.menuItemCount() - 2)
            showPage(MenuPage::AdvancedOptions);
        else
            renderer_.adjustMenuItem(selection_);
        break;
    case MenuPage::Credits:
        back();
        break;
    case MenuPage::GameOver:
        if (selection_ == 0)
            startRun();
        else
            back();
        break;
    case MenuPage::Pause:
        switch (selection_) {
        case 0:
            back();
            break;
        case 1:
            startRun();
            break;
        case 2:
            showPage(MenuPage::Options);
            break;
        case 3:
            showPage(MenuPage::Quit, 2);
            break;
        }
        break;
    case MenuPage::Quit:
        if (selection_ == 0)
            showMainMenu();
        else if (selection_ == 1)
            phase_ = Phase::Quit;
        else
            back();
        break;
    case MenuPage::Main:
        switch (selection_) {
        case 0:
            startRun();
            break;
        case 1:
            showPage(MenuPage::Options);
            break;
        case 2:
            showPage(MenuPage::Credits);
            break;
        case 3:
            phase_ = Phase::Quit;
            break;
        }
    }
}
} // namespace app
