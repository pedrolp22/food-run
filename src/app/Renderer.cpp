#include "app/Renderer.h"
#include "Hud.h"
#include "Menu.h"
#include "engine/graphics/SceneRenderer.h"
#include "game/GameState.h"
#include "game/WorldScene.h"
#include <SDL.h>
#include <iostream>

namespace app {
using namespace engine::graphics;
using namespace GameConfig;
namespace {
std::filesystem::path defaultAssetRoot() {
    std::unique_ptr<char, decltype(&SDL_free)> base(SDL_GetBasePath(), SDL_free);
    const auto folder =
        base ? std::filesystem::path(reinterpret_cast<const char8_t*>(base.get())) : std::filesystem::current_path();
    const auto root = folder / "assets";
#ifndef SUBWAY_PORTABLE_RELEASE
    if (!std::filesystem::is_directory(root))
        return SUBWAY_ASSET_DIR;
#endif
    return root;
}

} // namespace

struct Renderer::Impl {
    std::filesystem::path settingsFile;
    game::GraphicsSettings preferences;
    // Members are destroyed in reverse order. The context must outlive all GPU resources.
    engine::platform::Window window;
    SceneRenderer graphics;
    game::GameAssets assets;
    game::WorldScene world;
    Menu menu;
    Hud hud;

    Impl(const std::filesystem::path& root, const std::filesystem::path& config, bool visible)
        : settingsFile(config), preferences(game::GraphicsSettings::load(config)),
          window({.title = kWindowTitle,
                  .size = {720, 1280},
                  .visible = visible,
                  .vsync = preferences.vsync,
                  .borderless = preferences.displayMode == game::DisplayMode::Borderless}),
          graphics(preferences.renderSettings()), assets(root, kMipmappedTextures), world(assets),
          menu(root, window, preferences, assets, world.build({.cameraBlend = 0})), hud(assets) {
        applyPreferences();
    }

    void applyPreferences() {
        graphics.setSettings(preferences.renderSettings());
        graphics.setRetroMode(preferences.retroMode);
        world.setFoliageParticles(preferences.foliageParticles);
        if (!preferences.save(settingsFile))
            std::cerr << "Could not save graphics settings to " << settingsFile << '\n';
    }

    void draw(const Scene& scene, Size drawable) {
        graphics.render(scene, drawable, game::retroRasterFor(drawable));
        window.swap();
    }
};

Renderer::Renderer(std::filesystem::path root, std::filesystem::path config, bool visible) {
    if (root.empty())
        root = defaultAssetRoot();
    if (config.empty())
        config = root.parent_path() / "game.cfg";
    impl_ = std::make_unique<Impl>(root, config, visible);
}
Renderer::~Renderer() = default;

MenuPage Renderer::menuPage() const {
    return impl_->menu.page();
}
void Renderer::setMenuPage(MenuPage page, int selection) {
    if (menuPage() != page || page == MenuPage::GameOver)
        impl_->menu.setPage(page, selection);
}
int Renderer::menuItemCount() const {
    return impl_->menu.itemCount();
}
std::string Renderer::menuItemValue(int selection) const {
    return impl_->menu.itemValue(selection);
}
const game::GraphicsSettings& Renderer::graphicsSettings() const {
    return impl_->preferences;
}
bool Renderer::adjustMenuItem(int selection, int direction) {
    if (!impl_->menu.adjust(selection, direction))
        return false;
    impl_->applyPreferences();
    return true;
}
int Renderer::menuHitTest(int x, int y) const {
    return impl_->menu.hitTest(x, y);
}
int Renderer::developerIconHitTest(int x, int y) const {
    return impl_->menu.developerIconHitTest(x, y);
}
void Renderer::clickDeveloperIcon(int icon, bool doubleClick) {
    impl_->menu.clickDeveloperIcon(icon, doubleClick);
}

void Renderer::renderMenu(float time, int selection, int pressed) {
    const auto drawable = impl_->window.drawableSize();
    if (drawable.width <= 0 || drawable.height <= 0)
        return;
    const auto& scene = impl_->menu.update(drawable, time, selection, pressed);
    impl_->draw(scene, drawable);
}

void Renderer::render(const game::GameState& state, const PlayFrame& frame) {
    const auto drawable = impl_->window.drawableSize();
    if (drawable.width <= 0 || drawable.height <= 0)
        return;
    const float aspect = static_cast<float>(drawable.width) / drawable.height;
    // Only the burst and the death animation continue after the final simulation tick.
    const float ahead = state.gameOver() ? 0 : frame.remainder;
    auto& scene = impl_->world.build({.playerX = state.playerX,
                                      .roadScroll = state.roadScroll,
                                      .time = state.time + ahead,
                                      .entities = state.entities,
                                      .effects = state.collectEffects,
                                      .effectRemainder = state.gameOver() ? frame.gameOverElapsed : ahead,
                                      .movementRemainder = ahead,
                                      .nightBlend = state.dayNight.nightBlend(ahead),
                                      .playerSpeed = state.gameOver() ? 0 : state.speed,
                                      .cameraBlend = frame.cameraBlend,
                                      .aspect = aspect,
                                      .deathReason = state.gameOverReason,
                                      .deathProgress = frame.gameOverElapsed / kPlayerDeathAnimationSeconds});
    if (frame.paused)
        impl_->menu.appendSign(scene, drawable, frame.menuTime, frame.selection, frame.pressed);
    else
        impl_->hud.append(scene, state, frame, drawable, impl_->menu);
    impl_->draw(scene, drawable);
}
} // namespace app
