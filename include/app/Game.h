#pragma once

#include "app/Renderer.h"
#include "engine/time/FixedStep.h"
#include "game/Simulation.h"
#include <filesystem>

struct _SDL_GameController;
union SDL_Event;

namespace app {
class Game {
  public:
    explicit Game(std::filesystem::path settingsFile = {}, bool visible = true, std::filesystem::path assetRoot = {});
    ~Game();
    int run();
    // Pump SDL events and render one frame on the window thread. False requests shutdown.
    [[nodiscard]] bool runFrame(float elapsed);

  private:
    enum class Phase { Menu, Playing, Paused, GameOver, Quit };
    struct Pointer {
        int down = -1;
        int hover = -1;
        int iconDown = -1;
        int lastIcon = -1;
        float clickDelay = 0;
        int pressed() const { return down == hover ? down : -1; }
    };

    void handleEvents();
    void handlePointer(const SDL_Event& event);
    void moveSelection(int steps);
    void activate();
    void showPage(MenuPage page, int selection = 0);
    void showMainMenu();
    void back();
    void startRun();

    Renderer renderer_;
    game::Simulation simulation_;
    engine::time::FixedStep clock_;
    _SDL_GameController* controller_ = nullptr;
    bool controllersInitialized_ = false;
    Phase phase_ = Phase::Menu;
    Pointer pointer_;
    int selection_ = 0;
    float menuTime_ = 0;
    float cameraElapsed_ = 0;
    float helpElapsed_ = -1;
    float gameOverElapsed_ = 0;
};
} // namespace app
