#pragma once

#include "app/Renderer.h"
#include "engine/assets/SpriteGeometry.h"
#include "engine/graphics/Scene.h"
#include "engine/platform/Window.h"
#include "game/GameAssets.h"
#include "game/MenuIconAnimation.h"
#include "game/PlayerCharacter.h"
#include <array>
#include <optional>
#include <vector>

namespace app {
// The opening scene is cached separately from the live world and borrows the same assets.
class Menu {
  public:
    Menu(const std::filesystem::path& root, engine::platform::Window& window, game::GraphicsSettings& preferences,
         const game::GameAssets& assets, const engine::graphics::Scene& opening);
    MenuPage page() const { return menuPage; }
    void setPage(MenuPage page, int selection);
    int itemCount() const;
    std::string itemValue(int selection) const;
    bool adjust(int selected, int direction);
    int hitTest(int x, int y) const;
    int developerIconHitTest(int x, int y) const;
    void clickDeveloperIcon(int icon, bool doubleClick);

    const engine::graphics::Scene& update(engine::graphics::Size size, float time, int selection, int pressed);
    void appendSign(engine::graphics::Scene& scene, engine::graphics::Size size, float time, int selection, int pressed,
                    float opacity = 1, float offsetY = 0);

  private:
    struct MenuItem {
        engine::graphics::Model label, value;
        std::string valueText;
        float halfWidth = 0, centerY = 0, hover = 0;
        engine::math::Mat4 transform = engine::math::identity();
    };
    struct DeveloperIcon {
        engine::graphics::Texture silhouette;
        engine::assets::SpriteGeometry geometry;
        engine::graphics::Model model;
        game::MenuIconAnimation animation;
        engine::math::Mat4 transform = engine::math::identity();
    };

    void refreshMenuValues();
    void layoutSign(const engine::graphics::Camera& camera, float time, int selection, int pressed, float offsetY);
    float menuAspect() const;
    std::optional<engine::math::Vec2> menuPointer(int x, int y) const;

    engine::platform::Window& window;
    game::GraphicsSettings& preferences;
    game::PlayerCharacter menuPlayer;
    engine::graphics::Model title, creditsLettering, menuCursor;
    std::vector<MenuItem> menuItems;
    std::array<DeveloperIcon, 3> developerIcons;
    engine::graphics::Scene menuScene;
    engine::graphics::Size drawable;
    std::size_t playerIndex;
    engine::math::Mat4 signTransform, signViewProjection;
    MenuPage menuPage = MenuPage::Main;
    float previousMenuTime = -1;
};
} // namespace app
