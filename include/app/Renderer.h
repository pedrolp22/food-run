#pragma once

#include "game/GraphicsSettings.h"
#include <filesystem>
#include <memory>
#include <string>

namespace game {
struct GameState;
}

namespace app {
enum class MenuPage { Main, Credits, Options, AdvancedOptions, Pause, Quit, GameOver };

struct PlayFrame {
    float remainder = 0;
    float cameraBlend = 1;
    float controlsHelpAlpha = 0;
    float gameOverElapsed = 0;
    int selection = 0;
    int pressed = -1;
    bool paused = false;
    float menuTime = 0;
};

// Owns the window and all GPU resources. Construction requires an OpenGL display.
class Renderer {
  public:
    explicit Renderer(std::filesystem::path assetRoot = {}, std::filesystem::path settingsFile = {},
                      bool visible = true);
    ~Renderer();
    MenuPage menuPage() const;
    void setMenuPage(MenuPage page, int selection = 0);
    int menuItemCount() const;
    std::string menuItemValue(int selection) const;
    bool adjustMenuItem(int selection, int direction = 1);
    const game::GraphicsSettings& graphicsSettings() const;
    int menuHitTest(int x, int y) const;
    int developerIconHitTest(int x, int y) const;
    void clickDeveloperIcon(int icon, bool doubleClick = false);
    void renderMenu(float time, int selection, int pressed = -1);
    void render(const game::GameState& state, const PlayFrame& frame);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace app
