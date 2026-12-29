#include "TempDirectory.h"
#include "TestSupport.h"
#include "app/Game.h"
#include "game/GameConfig.h"
#include "game/GameState.h"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <glad/glad.h>
#include <iostream>
#include <limits>
#include <vector>

using app::Game;
using app::Renderer;

namespace {
struct MenuTargets {
    std::array<float, 2> play;
    std::array<std::array<float, 2>, 3> icons;
};
MenuTargets menuHitChecks(const std::filesystem::path& config) {
    game::GraphicsSettings preferences;
    preferences.ditheredShadows = true;
    preferences.distanceFog = false;
    CHECK(preferences.save(config));
    Renderer renderer(TEST_ASSET_DIR, config, false);
    SDL_PumpEvents();
    renderer.renderMenu(0, 0);
    auto* window = SDL_GL_GetCurrentWindow();
    CHECK(window != nullptr);
    const auto checkLayout = [&](int itemCount) {
        CHECK(renderer.menuItemCount() == itemCount);
        int width = 0, height = 0;
        SDL_GetWindowSize(window, &width, &height);
        std::vector<int> count(itemCount), sumX(itemCount), sumY(itemCount);
        for (int y = 0; y < height; y += 5) {
            for (int x = 0; x < width; x += 5) {
                const int hit = renderer.menuHitTest(x, y);
                if (hit >= 0) {
                    CHECK(hit < itemCount);
                    ++count[hit];
                    sumX[hit] += x;
                    sumY[hit] += y;
                }
            }
        }
        std::vector<std::array<float, 2>> centers(itemCount);
        for (int i = 0; i < itemCount; ++i) {
            CHECK(count[i] > 3); // Every control is visible and reachable on this one page.
            CHECK(renderer.menuHitTest(sumX[i] / count[i], sumY[i] / count[i]) == i);
            centers[i] = {float(sumX[i]) / count[i] / width, float(sumY[i]) / count[i] / height};
        }
        CHECK(renderer.menuHitTest(-1, 0) == -1);
        CHECK(renderer.menuHitTest(width, height) == -1);
        return centers;
    };
    const auto main = checkLayout(4);
    const auto checkIcons = [&] {
        int width = 0, height = 0;
        SDL_GetWindowSize(window, &width, &height);
        std::array<std::vector<std::array<int, 2>>, 3> pixels;
        for (int y = 0; y < height; y += 4) {
            for (int x = 0; x < width; x += 4) {
                const int hit = renderer.developerIconHitTest(x, y);
                if (hit >= 0) {
                    CHECK(hit < 3 && renderer.menuHitTest(x, y) == -1);
                    pixels[hit].push_back({x, y});
                }
            }
        }
        std::array<std::array<float, 2>, 3> centers{};
        for (int i = 0; i < 3; ++i) {
            CHECK(pixels[i].size() > 4);
            int sumX = 0, sumY = 0;
            for (const auto point : pixels[i]) {
                sumX += point[0];
                sumY += point[1];
            }
            const int cx = sumX / int(pixels[i].size()), cy = sumY / int(pixels[i].size());
            int best = std::numeric_limits<int>::max();
            for (const auto point : pixels[i]) {
                const int distance = (point[0] - cx) * (point[0] - cx) + (point[1] - cy) * (point[1] - cy);
                if (distance < best) {
                    centers[i] = {float(point[0]) / width, float(point[1]) / height};
                    best = distance;
                }
            }
            // The transparent corners inside the enclosing rectangle are not clickable.
            const auto [left, right] =
                std::minmax_element(pixels[i].begin(), pixels[i].end(), [](auto a, auto b) { return a[0] < b[0]; });
            const auto [top, bottom] =
                std::minmax_element(pixels[i].begin(), pixels[i].end(), [](auto a, auto b) { return a[1] < b[1]; });
            const int rectangleSamples = ((*right)[0] - (*left)[0] + 4) / 4 * ((*bottom)[1] - (*top)[1] + 4) / 4;
            CHECK(int(pixels[i].size()) < rectangleSamples);
        }
        CHECK(centers[0][1] < centers[1][1] && centers[1][1] < centers[2][1]);
        CHECK(renderer.developerIconHitTest(-1, 0) == -1);
        CHECK(renderer.developerIconHitTest(width, height) == -1);
        return centers;
    };
    using Page = app::MenuPage;
    renderer.setMenuPage(Page::Credits);
    renderer.renderMenu(.4f, 0);
    checkLayout(1);
    const auto icons = checkIcons();
    renderer.clickDeveloperIcon(0);
    renderer.renderMenu(.43f, 0);
    renderer.clickDeveloperIcon(0, true);
    for (int frame = 1; frame <= 11; ++frame)
        renderer.renderMenu(.43f + frame * .1f, 0);
    CHECK(checkIcons() == icons); // Both reactions finish; the portraits do not spin at idle.
    renderer.setMenuPage(Page::Options);
    CHECK(renderer.developerIconHitTest(int(icons[0][0] * 720), int(icons[0][1] * 1280)) == -1);
    renderer.renderMenu(.5f, 0);
    checkLayout(6);
    CHECK(renderer.menuItemValue(0) == "Windowed");
    CHECK(game::GraphicsSettings::load(config).vsync);
    CHECK(renderer.menuItemValue(1) == (SDL_GL_GetSwapInterval() == 1 ? "On" : "Unavailable"));
    CHECK(renderer.adjustMenuItem(1));
    CHECK(!game::GraphicsSettings::load(config).vsync);
    CHECK(renderer.menuItemValue(1) == (SDL_GL_GetSwapInterval() == 1 ? "On" : "Off"));
    CHECK(renderer.adjustMenuItem(1));
    CHECK(game::GraphicsSettings::load(config).vsync);
    CHECK(renderer.menuItemValue(1) == (SDL_GL_GetSwapInterval() == 1 ? "On" : "Unavailable"));
    CHECK(renderer.menuItemValue(2) == "High");
    CHECK(renderer.adjustMenuItem(2));
    CHECK(renderer.menuItemValue(2) == "Low");
    CHECK(game::GraphicsSettings::load(config).renderScale == 50);
    CHECK(renderer.adjustMenuItem(2) && renderer.adjustMenuItem(2));
    CHECK(renderer.menuItemValue(2) == "High");
    CHECK(!renderer.adjustMenuItem(4) && !renderer.adjustMenuItem(5));
    renderer.setMenuPage(Page::AdvancedOptions);
    renderer.renderMenu(.52f, 0);
    checkLayout(8);
    CHECK(renderer.menuItemValue(0) == "100%");
    CHECK(renderer.adjustMenuItem(0, -1));
    CHECK(renderer.graphicsSettings().renderScale == 75);
    CHECK(renderer.adjustMenuItem(1));
    CHECK(renderer.graphicsSettings().antiAliasing);
    CHECK(renderer.adjustMenuItem(2));
    CHECK(renderer.graphicsSettings().shadows == game::GraphicsQuality::Off);
    CHECK(renderer.adjustMenuItem(3));
    CHECK(renderer.graphicsSettings().reflections == game::GraphicsQuality::Off);
    CHECK(renderer.adjustMenuItem(4));
    CHECK(!renderer.graphicsSettings().ambientOcclusion);
    CHECK(renderer.adjustMenuItem(5) && renderer.adjustMenuItem(6));
    CHECK(!renderer.graphicsSettings().materialDetail && !renderer.graphicsSettings().foliageParticles);
    renderer.setMenuPage(Page::Options);
    CHECK(renderer.menuItemValue(3) == "Normal" && renderer.adjustMenuItem(3));
    CHECK(renderer.menuItemValue(3) == "Retro");
    const auto saved = game::GraphicsSettings::load(config);
    CHECK(saved.retroMode && saved.ditheredShadows && !saved.distanceFog && saved.antiAliasing);
    CHECK(renderer.menuItemCount() == 6 && renderer.menuItemValue(4).empty());
    CHECK(saved.renderSettings().celShadingStrength > 0 && saved.renderSettings().outlineStrength > 0);
    renderer.setMenuPage(Page::AdvancedOptions);
    renderer.renderMenu(.6f, 0);
    CHECK(!glIsEnabled(GL_DITHER));
    checkLayout(6);
    CHECK(renderer.menuItemValue(0) == "Off" && !renderer.adjustMenuItem(5));
    renderer.setMenuPage(Page::Options);
    CHECK(renderer.adjustMenuItem(3));
    CHECK(renderer.menuItemValue(2) == "Custom");
    CHECK(renderer.adjustMenuItem(2, -1) && renderer.adjustMenuItem(2));
    CHECK(renderer.menuItemValue(2) == "High");
    for (const auto size : {std::array{1001, 651}, std::array{720, 964}}) {
        SDL_SetWindowSize(window, size[0], size[1]);
        renderer.setMenuPage(Page::Main);
        for (int retro = 0; retro <= 1; ++retro) {
            renderer.setMenuPage(Page::Options);
            if (retro)
                CHECK(renderer.adjustMenuItem(3));
            const int advancedCount = retro ? 6 : 8;
            for (const auto page : {Page::Options, Page::AdvancedOptions, Page::Main, Page::Credits}) {
                renderer.setMenuPage(page);
                SDL_PumpEvents();
                renderer.renderMenu(1.0f + retro, 0);
                CHECK(bool(glIsEnabled(GL_DITHER)) == !retro);
                checkLayout(page == Page::Options           ? 6
                            : page == Page::AdvancedOptions ? advancedCount
                            : page == Page::Main            ? 4
                                                            : 1);
                if (page == Page::Credits)
                    checkIcons();
            }
            game::GameState paused;
            paused.score = GameConfig::kScoreMilestoneInterval - 50;
            paused.entities = {{game::EntityType::ScoreCollectible, GameConfig::kCenterLane, GameConfig::kPlayerZ},
                               {game::EntityType::SlowCollectible, GameConfig::kCenterLane, GameConfig::kPlayerZ}};
            game::resolveCollisions(paused);
            renderer.render(paused, {.remainder = .09f, .controlsHelpAlpha = 1});
            for (const auto page : {Page::Pause, Page::Options, Page::AdvancedOptions, Page::Quit}) {
                renderer.setMenuPage(page);
                renderer.render(paused, {.paused = true});
                CHECK(bool(glIsEnabled(GL_DITHER)) == !retro);
                checkLayout(page == Page::Pause             ? 4
                            : page == Page::Options         ? 6
                            : page == Page::AdvancedOptions ? advancedCount
                                                            : 3);
            }
            renderer.setMenuPage(Page::GameOver);
            game::GameState end;
            end.gameOverReason = retro ? game::GameOverReason::UnhealthyFood : game::GameOverReason::Obstacle;
            end.score = 1234;
            end.healthyFoods = 7;
            renderer.render(
                end, {.gameOverElapsed = GameConfig::kGameOverHudFadeSeconds + GameConfig::kGameOverPanelDropSeconds});
            checkLayout(2);
            CHECK(glGetError() == GL_NO_ERROR);
        }
        renderer.setMenuPage(Page::Options);
        CHECK(renderer.adjustMenuItem(3)); // Restore normal presentation for the next size.
    }
    return {main[0], icons};
}
} // namespace

int main() try {
    TempDirectory folder;
    const auto config = folder.path / "game.cfg";
    const auto targets = menuHitChecks(config);
    Game game(config, false, TEST_ASSET_DIR);
    auto* window = SDL_GL_GetCurrentWindow();
    CHECK(window != nullptr);
    // Keep input and rendering on SDL's window thread, independent of shader compilation time.
    const auto frame = [&](float seconds = 1.f / 60) { CHECK(game.runFrame(seconds)); };
    int width = 0, height = 0;
    SDL_GetWindowSize(window, &width, &height);
    const auto click = [&](const std::array<float, 2>& point, int clicks = 1) {
        SDL_Event mouse{};
        mouse.type = SDL_MOUSEMOTION;
        mouse.motion.x = int(point[0] * width);
        mouse.motion.y = int(point[1] * height);
        CHECK(SDL_PushEvent(&mouse) == 1);
        mouse = {};
        mouse.type = SDL_MOUSEBUTTONDOWN;
        mouse.button.button = SDL_BUTTON_LEFT;
        mouse.button.clicks = clicks;
        mouse.button.x = int(point[0] * width);
        mouse.button.y = int(point[1] * height);
        CHECK(SDL_PushEvent(&mouse) == 1);
        mouse.type = SDL_MOUSEBUTTONUP;
        CHECK(SDL_PushEvent(&mouse) == 1);
    };
    const auto key = [](SDL_Keycode code, bool repeat = false) {
        SDL_Event event{};
        event.type = SDL_KEYDOWN;
        event.key.keysym.sym = code;
        event.key.repeat = repeat;
        CHECK(SDL_PushEvent(&event) == 1);
    };
    const auto button = [](Uint8 code) {
        SDL_Event event{};
        event.type = SDL_CONTROLLERBUTTONDOWN;
        event.cbutton.button = code;
        CHECK(SDL_PushEvent(&event) == 1);
    };
    const auto wheel = [](int steps) {
        SDL_Event event{};
        event.type = SDL_MOUSEWHEEL;
        event.wheel.y = steps;
        CHECK(SDL_PushEvent(&event) == 1);
    };

    frame();
    button(SDL_CONTROLLER_BUTTON_DPAD_DOWN); // Options.
    button(SDL_CONTROLLER_BUTTON_A);
    wheel(2); // Advanced, immediately above Back.
    key(SDLK_RETURN);
    key(SDLK_LEFT); // Resolution scale 100% -> 75%.
    key(SDLK_ESCAPE);
    wheel(2);             // Graphics quality, starting on Advanced.
    key(SDLK_DOWN, true); // Held navigation keys also scroll.
    key(SDLK_RETURN);     // Visual style to Retro.
    key(SDLK_ESCAPE);
    frame();
    const auto changed = game::GraphicsSettings::load(config);
    CHECK(changed.renderScale == 75 && changed.retroMode);

    key(SDLK_DOWN); // Credits, after returning from Options.
    key(SDLK_RETURN);
    for (const auto point : targets.icons) {
        click(point);
        click(point, 2);
    }
    key(SDLK_ESCAPE);
    key(SDLK_RETURN); // Returning keeps Credits selected.
    key(SDLK_RETURN); // Back.
    click(targets.play);
    frame();
    frame(.15f); // Finish the Play button press.

    // This sequence changes the visual style if the click left us on the main menu.
    key(SDLK_DOWN);
    key(SDLK_RETURN);
    wheel(-3);
    key(SDLK_LEFT);
    frame();
    CHECK(game::GraphicsSettings::load(config).retroMode);
    key(SDLK_g);
    key(SDLK_f);
    key(SDLK_h);
    frame();
    CHECK(std::strcmp(SDL_GetWindowTitle(window), GameConfig::kWindowTitle) == 0);
    CHECK(game::GraphicsSettings::load(config).retroMode);
    for (auto code : {SDLK_RIGHT, SDLK_r, SDLK_LEFT}) {
        key(code);
        frame();
    }
    key(SDLK_ESCAPE);
    wheel(-2); // Graphics on the pause page.
    key(SDLK_RETURN);
    wheel(-3);
    key(SDLK_RETURN); // Preview Normal mode.
    wheel(-1);
    key(SDLK_RETURN); // Advanced.
    key(SDLK_LEFT);   // Resolution scale 75% -> 50%.
    key(SDLK_ESCAPE); // Return to Options.
    frame();
    const auto paused = game::GraphicsSettings::load(config);
    CHECK(paused.renderScale == 50 && !paused.retroMode);

    key(SDLK_ESCAPE); // Back to Pause.
    key(SDLK_ESCAPE); // Resume.
    frame();
    button(SDL_CONTROLLER_BUTTON_START);
    key(SDLK_DOWN);
    key(SDLK_RETURN); // Restart.
    frame();
    key(SDLK_ESCAPE);
    key(SDLK_UP);
    key(SDLK_RETURN); // Quit confirmation, with Cancel selected.
    key(SDLK_RETURN); // Cancel.
    key(SDLK_RETURN); // Quit confirmation again.
    key(SDLK_ESCAPE); // Cancel via Escape.
    key(SDLK_RETURN);
    key(SDLK_UP);
    key(SDLK_UP);
    key(SDLK_RETURN); // Quit to Main Menu.
    frame();
    key(SDLK_DOWN);
    key(SDLK_RETURN); // Open Options from Main.
    wheel(2);
    key(SDLK_RETURN); // Advanced.
    key(SDLK_RIGHT);
    frame();
    CHECK(game::GraphicsSettings::load(config).renderScale == 75);

    key(SDLK_ESCAPE);
    key(SDLK_ESCAPE);
    key(SDLK_ESCAPE); // Escape on Main keeps the window open.
    frame();
    key(SDLK_UP);
    key(SDLK_RETURN);
    key(SDLK_ESCAPE);
    key(SDLK_UP);
    key(SDLK_RETURN);
    key(SDLK_UP); // Desktop.
    frame();
    key(SDLK_RETURN);
    CHECK(!game.runFrame(1.f / 60));
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
