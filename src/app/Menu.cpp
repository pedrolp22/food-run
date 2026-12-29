#include "Menu.h"
#include "MenuModels.h"
#include "game/WorldScene.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace app {
using namespace engine::graphics;
using namespace engine::math;
namespace {
constexpr float kDeveloperNameLeft = -.90f;
constexpr float kDeveloperPixelSize = .046f;
constexpr float developerNameCenter(std::string_view name) {
    return kDeveloperNameLeft + textHalfWidth(name, kDeveloperPixelSize);
}
constexpr std::array<MenuTextLine, 7> kCreditsLines = {{
    {"Developed by:", .036f, 1.13f},
    {"DedThred", kDeveloperPixelSize, .73f, developerNameCenter("DedThred")},
    {"Lorenzzo", kDeveloperPixelSize, .37f, developerNameCenter("Lorenzzo")},
    {"rdhd", kDeveloperPixelSize, .01f, developerNameCenter("rdhd")},
    {"Main character", .034f, -.64f},
    {"model by", .034f, -.91f},
    {"AzDrekstar", .046f, -1.27f},
}};
constexpr float kCreditsBackY = -1.90f;
constexpr float kCreditsBackPixelSize = .055f;
constexpr std::array<std::string_view, 3> kDeveloperIconFiles = {"elio.png", "lorenzo.png", "pedro.png"};
constexpr float kDeveloperIconX = -1.22f, kDeveloperIconSize = .34f;
enum class GraphicsControl { None, DisplayMode, Quality, Style, RenderScale, Vsync, Shadows, Reflections };
struct MenuItemDefinition {
    std::string_view label;
    GraphicsControl control = GraphicsControl::None;
    bool game::GraphicsSettings::* toggle = nullptr;
};
constexpr MenuItemDefinition options[] = {{"Display mode", GraphicsControl::DisplayMode},
                                          {"VSync", GraphicsControl::Vsync},
                                          {"Graphics quality", GraphicsControl::Quality},
                                          {"Visual style", GraphicsControl::Style},
                                          {"Advanced"},
                                          {"Back"}};
constexpr MenuItemDefinition advancedOptions[] = {
    {"Resolution scale", GraphicsControl::RenderScale},
    {.label = "Anti-aliasing", .toggle = &game::GraphicsSettings::antiAliasing},
    {"Shadows", GraphicsControl::Shadows},
    {"Reflections", GraphicsControl::Reflections},
    {.label = "Ambient occlusion", .toggle = &game::GraphicsSettings::ambientOcclusion},
    {.label = "Material detail", .toggle = &game::GraphicsSettings::materialDetail},
    {.label = "Leaf particles", .toggle = &game::GraphicsSettings::foliageParticles},
    {"Back"}};
bool settingsPage(MenuPage page) {
    return page == MenuPage::Options || page == MenuPage::AdvancedOptions;
}
constexpr float kOptionPixelSize = .038f;
constexpr float kOptionHalfWidth = 2.75f;
struct PageDefinition {
    std::string_view title;
    std::span<const MenuItemDefinition> items;
    float titlePixel, labelPixel;
    float firstRowY, rowStep;
};
PageDefinition definition(MenuPage page, bool retroMode) {
    static constexpr MenuItemDefinition main[] = {{"PLAY"}, {"OPTIONS"}, {"CREDITS"}, {"EXIT"}};
    static constexpr MenuItemDefinition credits[] = {{"BACK"}};
    static constexpr MenuItemDefinition pause[] = {{"RESUME"}, {"RESTART"}, {"GRAPHICS"}, {"QUIT"}};
    static constexpr MenuItemDefinition quit[] = {{"MAIN MENU"}, {"DESKTOP"}, {"CANCEL"}};
    static constexpr MenuItemDefinition gameOver[] = {{"Play Again"}, {"Main Menu"}};
    switch (page) {
    case MenuPage::Main:
        return {"FOOD RUN", main, .043f, .068f, .662f, .66f};
    case MenuPage::Credits:
        return {"CREDITS", credits, .058f, kCreditsBackPixelSize, kCreditsBackY, 0};
    case MenuPage::Options:
        return {"OPTIONS", options, .074f, kOptionPixelSize, 1.12f, .44f};
    case MenuPage::AdvancedOptions: {
        // Resolution scaling and FXAA only affect the Normal renderer.
        const auto rows = std::span(advancedOptions).subspan(retroMode ? 2 : 0);
        return {"ADVANCED", rows, .074f, kOptionPixelSize, 1.12f, .44f};
    }
    case MenuPage::Pause:
        return {"PAUSED", pause, .074f, .054f, .55f, .54f};
    case MenuPage::Quit:
        return {"QUIT TO", quit, .074f, .054f, .48f, .60f};
    case MenuPage::GameOver:
        return {"Game Over!", gameOver, .038f, .025f, -.45f, .28f};
    }
    throw std::logic_error("Invalid menu page");
}
struct SignLayout {
    Vec2 center;
    float zoom, yaw, titleY;
};

SignLayout signLayout(MenuPage page, float aspect) {
    switch (page) {
    case MenuPage::Main:
        return {{aspect * .46f, .04f}, std::min(.88f * aspect / 3.2f, 1.54f / 3.5f), -18, 1.70f};
    case MenuPage::Credits:
        return {{aspect * .50f, .04f}, std::min(.90f * aspect / 3.2f, 1.6f / 4.2f), -18, 1.70f};
    case MenuPage::Options:
    case MenuPage::AdvancedOptions: {
        const float zoom = std::min(.28f, 1.82f * aspect / 6.f);
        return {{std::max(0.f, aspect - (kOptionHalfWidth + .52f) * zoom), .90f - 2.25f * zoom}, zoom, -6, 1.84f};
    }
    case MenuPage::Pause:
    case MenuPage::Quit:
        return {{0, .16f}, std::min(.48f * aspect, .43f), -13, 1.35f};
    case MenuPage::GameOver:
        return {{0, 0}, 1, -5, .56f};
    }
    throw std::logic_error("Invalid menu page");
}
} // namespace

Menu::Menu(const std::filesystem::path& root, engine::platform::Window& owner, game::GraphicsSettings& settings,
           const game::GameAssets& assets, const Scene& opening)
    : window(owner), preferences(settings), menuPlayer(*assets.model(game::ModelId::PlayerCat).animationData()),
      creditsLettering(makeMenuLettering(kCreditsLines)), menuCursor(makeMenuCursor()), menuScene(opening),
      drawable(window.drawableSize()) {
    menuScene.camera = game::menuCamera(menuAspect());
    const auto player =
        std::find_if(menuScene.objects.begin(), menuScene.objects.end(), [&](const DrawCommand& object) {
            const auto* model = std::get_if<ModelInstance>(&object);
            return model && model->model == &assets.model(game::ModelId::PlayerCat);
        });
    if (player == menuScene.objects.end())
        throw std::logic_error("Missing player in opening scene");
    playerIndex = player - menuScene.objects.begin();
    std::get<ModelInstance>(*player).pose = &menuPlayer.pose();
    for (std::size_t i = 0; i < developerIcons.size(); ++i) {
        auto& icon = developerIcons[i];
        const auto path = root / "textures" / "dev_icons" / kDeveloperIconFiles[i];
        icon.silhouette = Texture(path, {TextureFilter::Nearest, false, true, true, kDeveloperMatte});
        const auto size = icon.silhouette.size();
        icon.geometry = engine::assets::extrudeSprite(icon.silhouette.alphaMask(), size.width, size.height);
        icon.model = Model(makeDeveloperIcon(icon.geometry, path));
    }
    setPage(MenuPage::Main, 0);
}

int Menu::itemCount() const {
    return static_cast<int>(menuItems.size());
}

float Menu::menuAspect() const {
    return drawable.width > 0 && drawable.height > 0 ? float(drawable.width) / drawable.height : 1;
}
std::string Menu::itemValue(int selection) const {
    if (selection < 0 || selection >= itemCount())
        return {};
    const auto item = definition(menuPage, preferences.retroMode).items[selection];
    if (item.toggle)
        return preferences.*item.toggle ? "On" : "Off";
    constexpr std::array qualityNames = {"Off", "Low", "Medium", "High"};
    constexpr std::array presetNames = {"Low", "Medium", "High", "Custom"};
    switch (item.control) {
    case GraphicsControl::Quality:
        return presetNames[static_cast<int>(preferences.preset())];
    case GraphicsControl::DisplayMode:
        return preferences.displayMode == game::DisplayMode::Borderless ? "Fullscreen" : "Windowed";
    case GraphicsControl::Style:
        return preferences.retroMode ? "Retro" : "Normal";
    case GraphicsControl::RenderScale:
        return std::to_string(preferences.renderScale) + "%";
    case GraphicsControl::Vsync:
        if (window.vsync())
            return "On";
        return preferences.vsync ? "Unavailable" : "Off";
    case GraphicsControl::Shadows:
        return qualityNames[static_cast<int>(preferences.shadows)];
    case GraphicsControl::Reflections:
        return qualityNames[static_cast<int>(preferences.reflections)];
    default:
        return {};
    }
}
void Menu::refreshMenuValues() {
    for (int i = 0; i < itemCount(); ++i) {
        auto& item = menuItems[i];
        const std::string value = itemValue(i);
        if (value == item.valueText)
            continue;
        item.valueText = value;
        if (!value.empty())
            item.value = Model(makeMenuLettering(value, kOptionPixelSize));
    }
}
void Menu::setPage(MenuPage page, int selection) {
    menuPage = page;
    previousMenuTime = -1;
    const auto layout = definition(page, preferences.retroMode);
    title = Model(makeMenuLettering(layout.title, layout.titlePixel));
    for (auto& icon : developerIcons)
        icon.animation = {};
    menuItems.resize(layout.items.size());
    for (std::size_t i = 0; i < layout.items.size(); ++i) {
        const auto& row = layout.items[i];
        auto& item = menuItems[i];
        item.hover = 0;
        item.label = Model(makeMenuLettering(row.label, layout.labelPixel));
        item.halfWidth = textHalfWidth(row.label, layout.labelPixel);
        item.centerY = layout.firstRowY - layout.rowStep * i;
        if (settingsPage(page) && row.control == GraphicsControl::None && !row.toggle)
            item.centerY -= .16f;
    }
    if (settingsPage(page))
        refreshMenuValues();
    menuScene.camera = game::menuCamera(menuAspect());
    layoutSign(menuScene.camera, 0, selection, -1, 0);
    previousMenuTime = -1;
}
bool Menu::adjust(int selected, int direction) {
    using game::GraphicsPreset;
    using game::GraphicsQuality;
    const auto definitions = definition(menuPage, preferences.retroMode).items;
    if (selected < 0 || selected >= static_cast<int>(definitions.size()))
        return false;
    const auto cycle = [direction](int value, int count) { return (value + (direction < 0 ? count - 1 : 1)) % count; };
    const auto& item = definitions[selected];
    switch (item.control) {
    case GraphicsControl::None:
        if (!item.toggle)
            return false;
        preferences.*item.toggle = !(preferences.*item.toggle);
        break;
    case GraphicsControl::DisplayMode: {
        const auto mode = preferences.displayMode == game::DisplayMode::Windowed ? game::DisplayMode::Borderless
                                                                                 : game::DisplayMode::Windowed;
        if (!window.setBorderless(mode == game::DisplayMode::Borderless))
            return false;
        preferences.displayMode = mode;
        break;
    }
    case GraphicsControl::Quality: {
        const auto preset = preferences.preset();
        const int current =
            preset == GraphicsPreset::Custom ? static_cast<int>(GraphicsPreset::High) : static_cast<int>(preset);
        preferences.applyPreset(static_cast<GraphicsPreset>(cycle(current, 3)));
        break;
    }
    case GraphicsControl::Style:
        preferences.retroMode = !preferences.retroMode;
        break;
    case GraphicsControl::RenderScale: {
        constexpr std::array scales = {50, 75, 100};
        const int current = preferences.renderScale == 50 ? 0 : preferences.renderScale == 75 ? 1 : 2;
        preferences.renderScale = scales[cycle(current, 3)];
        break;
    }
    case GraphicsControl::Vsync:
        preferences.vsync = !preferences.vsync;
        window.setVsync(preferences.vsync);
        break;
    case GraphicsControl::Shadows:
        preferences.shadows = static_cast<GraphicsQuality>(cycle(static_cast<int>(preferences.shadows), 4));
        break;
    case GraphicsControl::Reflections:
        preferences.reflections = static_cast<GraphicsQuality>(cycle(static_cast<int>(preferences.reflections), 4));
        break;
    }
    refreshMenuValues();
    return true;
}
void Menu::layoutSign(const Camera& camera, float time, int selection, int pressed, float offsetY) {
    const auto layout = signLayout(menuPage, menuAspect());
    const Mat4 anchor = translation({layout.center.x, layout.center.y + offsetY, 0});
    const float zoom = layout.zoom;
    signTransform = multiply(foregroundTransform(camera),
                             multiply(anchor, multiply(rotateY(radians(layout.yaw)), scale({zoom, zoom, zoom}))));
    signViewProjection = camera.viewProjection(menuAspect());

    const float dt = previousMenuTime < 0 ? 1.0f : std::clamp(time - previousMenuTime, 0.0f, .1f);
    previousMenuTime = time;
    const float response = 1 - std::exp(-12 * dt);
    if (menuPage == MenuPage::Credits) {
        for (std::size_t i = 0; i < developerIcons.size(); ++i) {
            auto& icon = developerIcons[i];
            icon.animation.advance(dt);
            const auto pose = icon.animation.pose();
            const Vec3 anchor{kDeveloperIconX + pose.offsetX * kDeveloperIconSize, kCreditsLines[i + 1].centerY, .065f};
            icon.transform = multiply(
                signTransform,
                multiply(translation(anchor),
                         multiply(rotation({0, 0, 1}, pose.roll),
                                  multiply(rotateY(pose.yaw), scale({kDeveloperIconSize, kDeveloperIconSize, .08f})))));
        }
    }
    const bool options = settingsPage(menuPage);
    const float fit = menuPage == MenuPage::GameOver ? std::min(1.f, menuAspect() / 1.30f) : 1;
    for (int i = 0; i < itemCount(); ++i) {
        auto& item = menuItems[i];
        item.hover = std::lerp(item.hover, i == selection ? 1.f : 0.f, response);
        const bool down = i == pressed;
        const float s = fit * (1 + (options ? .022f : .06f) * item.hover - (down ? .07f : 0));
        const float x = menuPage == MenuPage::Main ? (static_cast<float>(i) - 1.5f) * .10f : 0;
        item.transform =
            multiply(signTransform,
                     multiply(translation({x, item.centerY, .06f * item.hover - (down ? .10f : 0)}), scale({s, s, s})));
    }
}
std::optional<Vec2> Menu::menuPointer(int x, int y) const {
    int width = 0, height = 0;
    SDL_GetWindowSize(window.nativeHandle(), &width, &height);
    if (width <= 0 || height <= 0 || x < 0 || y < 0 || x >= width || y >= height)
        return std::nullopt;
    return Vec2{2.f * x / width - 1, 1 - 2.f * y / height};
}
int Menu::hitTest(int x, int y) const {
    const auto pointer = menuPointer(x, y);
    if (!pointer)
        return -1;
    const auto project = [](const Mat4& m, Vec3 p) {
        const float w = m.values[3] * p.x + m.values[7] * p.y + m.values[11] * p.z + m.values[15];
        const Vec3 v = transformPoint(m, p);
        return Vec2{v.x / w, v.y / w};
    };
    const auto side = [](Vec2 a, Vec2 b, Vec2 p) { return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x); };
    const bool options = settingsPage(menuPage);
    const float height = options ? .178f : menuPage == MenuPage::GameOver ? .115f : .26f;
    for (int i = 0; i < itemCount(); ++i) {
        const auto& item = menuItems[i];
        const float half = options && !item.valueText.empty() ? kOptionHalfWidth : item.halfWidth + .15f;
        const Mat4 projected = multiply(signViewProjection, item.transform);
        const std::array<Vec2, 4> corners = {
            project(projected, {-half, -height, .105f}), project(projected, {half, -height, .105f}),
            project(projected, {half, height, .105f}), project(projected, {-half, height, .105f})};
        bool positive = false, negative = false;
        for (int edge = 0; edge < 4; ++edge) {
            const float cross = side(corners[edge], corners[(edge + 1) % 4], *pointer);
            positive |= cross > 0;
            negative |= cross < 0;
        }
        if (!(positive && negative))
            return i;
    }
    return -1;
}
int Menu::developerIconHitTest(int x, int y) const {
    if (menuPage != MenuPage::Credits)
        return -1;
    const auto pointer = menuPointer(x, y);
    if (!pointer)
        return -1;
    const auto& camera = menuScene.camera;
    const Vec3 forward = normalize(camera.target - camera.position);
    const Vec3 right = normalize(cross(forward, camera.up));
    const Vec3 up = cross(right, forward);
    const float sy = pointer->y * std::tan(radians(camera.verticalFov) * .5f);
    const float sx = pointer->x * std::tan(radians(camera.verticalFov) * .5f) * menuAspect();
    const Vec3 direction = normalize({forward.x + right.x * sx + up.x * sy, forward.y + right.y * sx + up.y * sy,
                                      forward.z + right.z * sx + up.z * sy});
    int hit = -1;
    float nearest = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < developerIcons.size(); ++i) {
        const auto& icon = developerIcons[i];
        const Mat4 inverse = inverseAffine(icon.transform);
        const Vec3 origin = transformPoint(inverse, camera.position);
        const Vec3 ray = transformPoint(inverse, {camera.position.x + direction.x, camera.position.y + direction.y,
                                                  camera.position.z + direction.z}) -
                         origin;
        // Reject the enclosing box before testing the pixel contour and alpha cutout.
        const auto center = icon.model.boundsCenter(), half = icon.model.boundsHalfExtent();
        const std::array o = {origin.x, origin.y, origin.z}, d = {ray.x, ray.y, ray.z};
        const std::array c = {center.x, center.y, center.z}, h = {half.x, half.y, half.z};
        float enter = 0, leave = nearest;
        bool outside = false;
        for (int axis = 0; axis < 3; ++axis) {
            if (std::abs(d[axis]) < 1e-7f) {
                outside |= o[axis] < c[axis] - h[axis] || o[axis] > c[axis] + h[axis];
            } else {
                const float a = (c[axis] - h[axis] - o[axis]) / d[axis];
                const float b = (c[axis] + h[axis] - o[axis]) / d[axis];
                enter = std::max(enter, std::min(a, b));
                leave = std::min(leave, std::max(a, b));
            }
        }
        if (outside || enter > leave)
            continue;
        const auto& geometry = icon.geometry;
        for (std::size_t triangle = 0; triangle < geometry.indices.size(); triangle += 3) {
            std::array<const float*, 3> v{};
            for (int corner = 0; corner < 3; ++corner)
                v[corner] = geometry.vertices.data() +
                            geometry.indices[triangle + corner] * engine::assets::SpriteGeometry::stride;
            const Vec3 a{v[0][0], v[0][1], v[0][2]};
            const Vec3 ab = Vec3{v[1][0], v[1][1], v[1][2]} - a;
            const Vec3 ac = Vec3{v[2][0], v[2][1], v[2][2]} - a;
            const Vec3 p = cross(ray, ac);
            const float determinant = dot(ab, p);
            if (std::abs(determinant) < 1e-7f)
                continue;
            const Vec3 offset = origin - a;
            const float u = dot(offset, p) / determinant;
            const Vec3 q = cross(offset, ab);
            const float vWeight = dot(ray, q) / determinant;
            const float distance = dot(ac, q) / determinant;
            if (u < 0 || vWeight < 0 || u + vWeight > 1 || distance < 0 || distance >= nearest)
                continue;
            const float uvX = v[0][3] * (1 - u - vWeight) + v[1][3] * u + v[2][3] * vWeight;
            const float uvY = v[0][4] * (1 - u - vWeight) + v[1][4] * u + v[2][4] * vWeight;
            const auto size = icon.silhouette.size();
            const int px = std::clamp(int(uvX * size.width), 0, size.width - 1);
            const int py = std::clamp(int(uvY * size.height), 0, size.height - 1);
            if (icon.silhouette.alphaMask()[py * size.width + px] < 26)
                continue;
            nearest = distance;
            hit = static_cast<int>(i);
        }
    }
    return hit;
}

void Menu::clickDeveloperIcon(int icon, bool doubleClick) {
    if (menuPage == MenuPage::Credits && icon >= 0 && icon < static_cast<int>(developerIcons.size()))
        developerIcons[icon].animation.click(doubleClick);
}

const Scene& Menu::update(Size size, float time, int selection, int pressed) {
    drawable = size;
    menuScene.camera = game::menuCamera(menuAspect());
    menuPlayer.updateMenu(time);
    auto& cat = std::get<ModelInstance>(menuScene.objects.at(playerIndex));
    cat.transform = menuPlayer.transform({GameConfig::kMenuCatX, 0, GameConfig::kMenuCatZ}, 0);
    menuScene.foregroundObjects.clear();
    appendSign(menuScene, size, time, selection, pressed);
    return menuScene;
}

void Menu::appendSign(Scene& scene, Size size, float time, int selection, int pressed, float opacity, float offsetY) {
    drawable = size;
    const int selected = std::clamp(selection, 0, itemCount() - 1);
    layoutSign(scene.camera, time, selected, pressed, offsetY);
    const auto layout = signLayout(menuPage, menuAspect());
    const bool options = settingsPage(menuPage);
    const auto addModel = [&](const Model& model, const Mat4& transform, float emission = 1) {
        scene.foregroundObjects.emplace_back(ModelInstance{.transform = transform,
                                                           .model = &model,
                                                           .pbrSurface = true,
                                                           .emissiveScale = emission,
                                                           .opacity = opacity});
    };
    const float fit = menuPage == MenuPage::GameOver ? std::min(1.f, menuAspect() / 1.30f) : 1;
    addModel(title, multiply(signTransform, multiply(translation({0, layout.titleY, 0}), scale({fit, fit, fit}))));
    if (menuPage == MenuPage::Credits) {
        addModel(creditsLettering, signTransform);
        for (const auto& icon : developerIcons)
            addModel(icon.model, icon.transform);
    }
    for (int i = 0; i < itemCount(); ++i) {
        const auto& item = menuItems[i];
        const float emission = 1 + .8f * item.hover;
        const bool hasValue = options && !item.valueText.empty();
        const float labelX = hasValue ? -kOptionHalfWidth + item.halfWidth : 0;
        addModel(item.label, multiply(item.transform, translation({labelX, 0, 0})), emission);
        if (hasValue) {
            const float valueX = kOptionHalfWidth - textHalfWidth(item.valueText, kOptionPixelSize);
            addModel(item.value, multiply(item.transform, translation({valueX, 0, 0})), emission);
        }
    }
    const auto& item = menuItems[selected];
    const bool settingsRow = options && !item.valueText.empty();
    const float cursorX = settingsRow ? -kOptionHalfWidth - .16f : -item.halfWidth - .23f;
    const float cursorSize = options || menuPage == MenuPage::GameOver ? .62f : 1;
    addModel(menuCursor, multiply(item.transform, multiply(translation({cursorX, 0, .04f}),
                                                           scale({cursorSize, cursorSize, cursorSize}))));
}
} // namespace app
