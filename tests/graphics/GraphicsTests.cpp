#include "TempDirectory.h"
#include "WorldChecks.h"
#include "engine/graphics/Model.h"
#include "engine/platform/Window.h"
#include "game/GameConfig.h"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <limits>
#include <vector>

using namespace engine::graphics;
using namespace graphics_test;
namespace {
void lensChecks(SceneRenderer& renderer, Size size) {
    using namespace engine::math;
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {0, 0, 0};
    scene.sky.top = scene.sky.bottom = {.15f, .25f, .4f};
    scene.sky.sunSize = 0;
    scene.sky.cloudCoverage = 0;
    Quad pole;
    pole.model = multiply(translation({.9f, 0, 0}), scale({.12f, 6, 1}));
    pole.color = {1, .1f, .1f};
    pole.normal = {0, 0, 1};
    pole.receivesShadow = pole.castsShadow = false;
    scene.objects = {pole};
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        auto frame = [&](float strength) {
            scene.camera.fisheyeStrength = strength;
            return renderFrame(renderer, scene, size);
        };
        const auto linear = frame(0);
        const auto subtle = frame(GameConfig::kCameraFisheyeStrength);
        CHECK(subtle != linear);
        const auto curved = frame(.25f);
        CHECK(curved != subtle && frame(.25f) == curved);
        const float fit = std::min(size.width / 240.0f, size.height / 320.0f);
        const float contentHeight = mode == RenderMode::Normal ? size.height : 320 * fit;
        const int centerY = size.height / 2;
        const int upperY = int(centerY + contentHeight * .3f);
        auto poleCenter = [&](const auto& pixels, int y) {
            float sum = 0;
            int count = 0;
            for (int x = 0; x < size.width; ++x) {
                const auto index = (y * size.width + x) * 3;
                if (pixels[index] > 160 && pixels[index] > pixels[index + 2] + 80) {
                    sum += x;
                    ++count;
                }
            }
            CHECK(count > 0);
            return sum / count;
        };
        CHECK(std::abs(poleCenter(linear, centerY) - poleCenter(linear, upperY)) < 1);
        CHECK(poleCenter(curved, centerY) > poleCenter(curved, upperY) + 1); // Visible barrel curvature.
        // Check the four camera-image corners, excluding legitimate letterboxing.
        const float contentWidth = mode == RenderMode::Normal ? size.width : 240 * fit;
        for (int y : {int((size.height - contentHeight) / 2) + 2, int((size.height + contentHeight) / 2) - 3}) {
            for (int x : {int((size.width - contentWidth) / 2) + 2, int((size.width + contentWidth) / 2) - 3}) {
                const auto index = (y * size.width + x) * 3;
                CHECK(curved[index] + curved[index + 1] + curved[index + 2] > 40);
            }
        }
        CHECK(frame(0) == linear);
        CHECK(frame(-1) == linear);
        CHECK(frame(std::numeric_limits<float>::quiet_NaN()) == linear);
        CHECK(frame(1) == curved); // Clamp excessive strength.
        scene.menu.visible = true;
        const auto menu = frame(0);
        CHECK(frame(.25f) != menu); // The game view keeps its lens underneath the menu.
        scene.menu.visible = false;
    }
    renderer.setMode(RenderMode::Normal);
}

void menuOverlayChecks(game::WorldScene& world, SceneRenderer& renderer, Size size) {
    // Match the facade's frozen opening scene, with UI animation on a separate clock.
    Scene scene = world.build();
    auto frame = [&](float lens, bool menu, float uiTime = 0, int selection = 0) {
        scene.camera.fisheyeStrength = lens;
        scene.menu = {.visible = menu, .selection = selection, .time = uiTime};
        return renderFrame(renderer, scene, size);
    };
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        const auto background = frame(.25f, false);
        const auto menu = frame(.25f, true);
        const auto pulsing = frame(.25f, true, .4f);
        const auto navigating = frame(.25f, true, .4f, 1);
        const auto linearMenu = frame(0, true);
        CHECK(menu != background && pulsing != menu && navigating != pulsing);
        CHECK(frame(.25f, true, .4f, 1) == navigating);
        CHECK(frame(.25f, false) == background); // Starting play removes every part of the overlay.
        const float fit = std::min(size.width / 240.0f, size.height / 320.0f);
        const float width = mode == RenderMode::Normal ? size.width : 240 * fit;
        const float height = mode == RenderMode::Normal ? size.height : 320 * fit;
        const float left = (size.width - width) * .5f;
        const float top = (size.height + height) * .5f;
        std::size_t preserved = 0, titlePixels = 0;
        for (int y = 0; y < size.height; ++y) {
            for (int x = 0; x < size.width; ++x) {
                const int uiX = int(std::floor((x + .5f - left) / width * 240));
                const int uiY = int(std::floor((top - y - .5f) / height * 320));
                const bool title = uiX >= 12 && uiX <= 228 && uiY >= 54 && uiY <= 72;
                const bool options = uiX >= 51 && uiX <= 189 && uiY >= 125 && uiY <= 243;
                const auto index = (y * size.width + x) * 3;
                for (int channel = 0; channel < 3; ++channel) {
                    if (!title && !options) {
                        CHECK(menu[index + channel] == background[index + channel]);
                        CHECK(pulsing[index + channel] == background[index + channel]);
                        CHECK(navigating[index + channel] == background[index + channel]);
                        ++preserved; // Transparent pixels retain the frozen world, sky, lens and letterboxing.
                    }
                }
                if (title && menu[index] > 230 && menu[index + 1] > 185 && menu[index + 2] < 80) {
                    for (int channel = 0; channel < 3; ++channel) {
                        CHECK(menu[index + channel] == linearMenu[index + channel]);
                    }
                    ++titlePixels; // Opaque text stays straight and in front of foreground buildings.
                }
            }
        }
        CHECK(preserved > static_cast<std::size_t>(size.width) * size.height && titlePixels > 100);
    }
    renderer.setMode(RenderMode::Normal);
}

void ambientOcclusionChecks(Size size) {
    using namespace engine::math;
    RenderSettings plainSettings;
    plainSettings.screenSpaceAmbientOcclusion = false;
    plainSettings.worldReflectionMapSize = 0;
    plainSettings.planarReflectionSize = 0;
    auto aoSettings = plainSettings;
    aoSettings.screenSpaceAmbientOcclusion = true;
    SceneRenderer plain(plainSettings), ao(aoSettings);
    Scene scene;
    scene.camera.position = {0, 4, 7};
    scene.camera.target = {0, 0, 0};
    scene.camera.fisheyeStrength = .2f;
    Quad floor;
    floor.model = multiply(rotateX(kPi * .5f), scale({40, 40, 1}));
    floor.color = {.65f, .65f, .65f};
    floor.normal = {0, 1, 0};
    floor.receivesShadow = false;
    floor.castsShadow = false;
    scene.objects.emplace_back(floor);
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        plain.setMode(mode);
        ao.setMode(mode);
        plain.render(scene, size);
        const auto unoccluded = capture(size);
        ao.render(scene, size);
        const auto flat = capture(size);
        std::size_t changed = 0;
        for (std::size_t i = 0; i < flat.size(); i += 3) {
            if (int(unoccluded[i]) - int(flat[i]) > 8)
                ++changed;
        }
        // A flat plane has no ambient occluders, even through the lens.
        CHECK(changed < static_cast<std::size_t>(size.width * size.height / 500));
        Cube block;
        block.model = multiply(translation({0, .5f, 0}), scale({1, 1, 1}));
        block.color = {.65f, .65f, .65f};
        scene.objects.emplace_back(block);
        plain.render(scene, size);
        const auto contactPlain = capture(size);
        ao.render(scene, size);
        const auto contactAo = capture(size);
        changed = 0;
        for (std::size_t i = 0; i < contactAo.size(); i += 3) {
            if (int(contactPlain[i]) - int(contactAo[i]) > 8)
                ++changed;
        }
        CHECK(changed > 5); // Contact shading remains active.
        scene.objects.pop_back();
    }
}

void cutoutAndOutlineChecks(Size size) {
    using namespace engine::math;
    TempDirectory fixture;
    const auto path = fixture.path / "whisker.tga";
    // One covered texel in an otherwise transparent card, displayed one texel per raster pixel.
    std::vector<unsigned char> tga(18 + 4 * size.width, 0);
    tga[2] = 2;
    tga[12] = static_cast<unsigned char>(size.width);
    tga[13] = static_cast<unsigned char>(size.width >> 8);
    tga[14] = 1;
    tga[16] = 32;
    tga[17] = 8;
    std::fill_n(tga.begin() + 18 + 4 * (size.width / 2), 4, 255);
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(tga.data()), tga.size());
    Texture stripe(path, {TextureFilter::Nearest});
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {};
    scene.camera.fisheyeStrength = .03f;
    scene.sky.texturedClouds[0] = {.texture = &stripe, .opacity = 0};
    Quad wall;
    wall.model = scale({16, 16, 1});
    wall.color = {.45f, .52f, .60f};
    wall.receivesShadow = wall.castsShadow = false;
    Quad card = wall;
    constexpr float separation = .23f;
    const float fullHeight = 2 * (4 - separation) * std::tan(radians(scene.camera.verticalFov) * .5f);
    card.model = multiply(translation({0, 0, separation}), scale({fullHeight * size.width / size.height, 1.8f, 1}));
    card.texture = &stripe;
    card.color = {1, 1, 1};
    card.alphaCutoff = .5f;
    auto settings = RenderSettings{.retroSize = size,
                                   .shadows = false,
                                   .retroPixelStep = 0,
                                   .retroDitherStrength = 0,
                                   .screenSpaceAmbientOcclusion = false,
                                   .worldReflectionMapSize = 0};
    SceneRenderer renderer(settings);
    const auto frame = [&] { return renderFrame(renderer, scene, size); };
    for (const auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        renderer.setSettings(settings);
        scene.objects = {wall};
        const auto behind = frame();
        scene.objects.emplace_back(card);
        const auto withWhisker = frame();
        CHECK(difference(behind, withWhisker) > .005); // The thin feature survives its alpha cutoff.
        auto effects = settings;
        effects.screenSpaceAmbientOcclusion = true;
        effects.outlineStrength = .86f;
        effects.outlineWidth = 2;
        renderer.setSettings(effects);
        CHECK(frame() == withWhisker); // The cutout neither darkens itself nor casts a halo on the wall.

        scene.objects.back() = Cube{translation({0, 0, .7f}), {.86f, .68f, .29f}};
        effects.screenSpaceAmbientOcclusion = false;
        renderer.setSettings(effects);
        const auto outlined = frame();
        renderer.setSettings(settings);
        const auto bare = frame();
        const auto middle = ((size.height / 2) * size.width + size.width / 2) * 3;
        CHECK(outlined[middle] == bare[middle] && outlined[0] == bare[0]);
        int changed = 0;
        for (std::size_t i = 0; i < outlined.size(); i += 3)
            changed += int(bare[i]) > int(outlined[i]) + 9;
        CHECK(changed > 40 && changed < size.width * size.height / 12);

        effects.outlineWidth = 1;
        renderer.setSettings(effects);
        const auto narrow = frame();
        if (mode == RenderMode::Psx)
            CHECK(narrow == outlined);
        else
            CHECK(difference(bare, narrow) < difference(bare, outlined));
    }
}

void silhouetteOutlineChecks(Size size) {
    using namespace engine::math;
    // Both parts belong to one model. The nearer surface overlaps the other at an interior seam.
    engine::assets::ModelData data;
    const auto addFace = [&](float left, float right, float z) {
        auto& face = data.primitives.emplace_back();
        for (const float y : {-.85f, .85f}) {
            for (const float x : {left, right})
                face.vertices.insert(face.vertices.end(), {x, y, z, 0, 0, 1, 0, 0});
        }
        face.indices = {0, 1, 2, 2, 1, 3};
        face.material.metallic = 0;
        face.material.alphaCutoff = .5f;
    };
    addFace(-.3f, .8f, 0);
    constexpr float seam = .24f, front = .4f;
    addFace(-.8f, seam, front);
    Model model(data);
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {};
    scene.light.direction = {0, 0, 1};
    scene.sky.cloudCoverage = 0;
    const float pixelScale = size.height * .5f / std::tan(radians(scene.camera.verticalFov) * .5f);
    const int seamX = size.width / 2 + int(seam * pixelScale / (4 - front));
    RenderSettings plain{.retroSize = size,
                         .shadows = false,
                         .retroPixelStep = 0,
                         .retroDitherStrength = 0,
                         .screenSpaceAmbientOcclusion = false,
                         .worldReflectionMapSize = 0};
    auto ink = plain;
    ink.outlineStrength = 1;
    SceneRenderer renderer(plain);
    for (const auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        for (const bool material : {false, true}) {
            scene.objects = {ModelInstance{.model = &model, .pbrSurface = material}};
            renderer.setSettings(plain);
            const auto bare = renderFrame(renderer, scene, size);
            renderer.setSettings(ink);
            const auto outlined = renderFrame(renderer, scene, size);
            std::get<ModelInstance>(scene.objects.front()).silhouetteOutline = true;
            const auto silhouette = renderFrame(renderer, scene, size);
            int seamPixels = 0;
            for (int y = size.height / 2 - 20; y < size.height / 2 + 20; ++y) {
                for (int x = seamX - 4; x <= seamX + 4; ++x) {
                    const auto i = (y * size.width + x) * 3;
                    seamPixels += int(bare[i]) > int(outlined[i]) + 8;
                    CHECK(silhouette[i] == bare[i]);
                }
            }
            CHECK(seamPixels > 20);
            CHECK(difference(silhouette, bare) > .03); // Ink still traces the outer silhouette.
        }
    }
}

void celShadingChecks(Size size) {
    using namespace engine::math;
    engine::assets::PrimitiveData ramp;
    for (const float y : {-1.f, 1.f}) {
        for (const float x : {-1.f, 1.f}) {
            const float lit = x < 0 ? .22f : .41f;
            ramp.vertices.insert(ramp.vertices.end(), {x, y, 0, std::sqrt(1 - lit * lit), 0, lit, 0, 0});
        }
    }
    ramp.indices = {0, 1, 2, 2, 1, 3};
    engine::assets::ModelData data;
    data.primitives.push_back(std::move(ramp));
    Model model(data);
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {};
    scene.light.direction = {0, 0, 1};
    scene.light.ambient = .1f;
    scene.sky.cloudCoverage = 0;
    RenderSettings smooth{.retroSize = size,
                          .shadows = false,
                          .retroPixelStep = 0,
                          .retroDitherStrength = 0,
                          .screenSpaceAmbientOcclusion = false,
                          .worldReflectionMapSize = 0};
    auto banded = smooth;
    banded.celShadingStrength = 1;
    SceneRenderer renderer(smooth);
    const auto horizontalContrast = [&](const auto& pixels) {
        const auto row = size.height / 2 * size.width;
        return std::abs(int(pixels[(row + size.width / 3) * 3]) - int(pixels[(row + 2 * size.width / 3) * 3]));
    };
    const auto frame = [&] { return renderFrame(renderer, scene, size); };
    for (const auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        renderer.setSettings(smooth);
        scene.objects = {ModelInstance{.model = &model}};
        const auto gradient = frame();
        CHECK(horizontalContrast(gradient) > 12);
        renderer.setSettings(banded);
        CHECK(horizontalContrast(frame()) <= 2); // Both samples fall inside the same diffuse light band.
        std::get<ModelInstance>(scene.objects.front()).pbrSurface = true;
        const auto metal = frame();
        renderer.setSettings(smooth);
        CHECK(frame() == metal); // The pure-metal material receives specular light only.
    }
    // A window overlay reaches beyond the retro content rectangle and preserves its native edges and lighting.
    const float aspect = float(size.width) / size.height;
    scene.objects.clear();
    scene.overlaySpace = OverlaySpace::Window;
    scene.overlayObjects = {ModelInstance{
        .transform = multiply(translation({aspect * .8f, 0, 0}), scale({aspect * .18f, .12f, 1})), .model = &model}};
    renderer.setMode(RenderMode::Normal);
    renderer.setSettings(smooth);
    const auto overlay = frame();
    banded.renderScale = .50f;
    banded.retroSize = {80, 320};
    banded.retroPixelStep = 2;
    banded.outlineStrength = 1;
    renderer.setSettings(banded);
    for (const auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        const auto styled = frame();
        const int left = int(.84f * size.width), right = int(.96f * size.width);
        for (int y = size.height / 2 - 5; y < size.height / 2 + 5; ++y) {
            const auto start = (y * size.width + left) * 3;
            CHECK(std::equal(overlay.begin() + start, overlay.begin() + start + (right - left) * 3,
                             styled.begin() + start));
        }
        CHECK(bool(glIsEnabled(GL_DITHER)) == (mode == RenderMode::Normal));
    }

    scene.overlayObjects.clear();
    scene.objects = {ModelInstance{.model = &model}};
    const auto placeForeground = [&](float z, float fit = 1.f) {
        const float height = (4 - z) * std::tan(radians(scene.camera.verticalFov) * .5f);
        return multiply(translation({aspect * .8f * height, 0, z}),
                        scale({aspect * .18f * height * fit, .12f * height * fit, 1}));
    };
    scene.foregroundObjects = {ModelInstance{.transform = placeForeground(1), .model = &model}};
    renderer.setMode(RenderMode::Normal);
    renderer.setSettings(smooth);
    const auto foreground = frame();
    for (const auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        renderer.setSettings(banded);
        const auto styled = frame();
        CHECK(difference(foreground, styled) > .1); // World shading and raster still respond to their settings.
        const int left = int(.84f * size.width), right = int(.96f * size.width);
        for (int y = size.height / 2 - 5; y < size.height / 2 + 5; ++y) {
            const auto start = (y * size.width + left) * 3;
            CHECK(std::equal(foreground.begin() + start, foreground.begin() + start + (right - left) * 3,
                             styled.begin() + start));
        }
    }
    data.primitives.front().material.baseColor = {1, 0, 0, 1};
    const Model fartherModel(data);
    scene.foregroundObjects.emplace_back(ModelInstance{.transform = placeForeground(-1, .85f), .model = &fartherModel});
    renderer.setMode(RenderMode::Normal);
    renderer.setSettings(smooth);
    CHECK(frame() == foreground); // An extruded foreground face can hide geometry drawn later.

    // The light can see this blocker behind the camera. It must never darken the UI.
    scene.objects = {Cube{multiply(translation({0, 0, 6}), scale({8, 8, 1}))}};
    scene.light.shadow.focusHalfExtent = 3;
    auto shadows = smooth;
    shadows.shadows = true;
    shadows.shadowMapSize = 256;
    for (const auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        renderer.setSettings(smooth);
        const auto unshadowed = frame();
        renderer.setSettings(shadows);
        CHECK(frame() == unshadowed);
    }
}

void foregroundSpriteChecks(const game::GameAssets& assets, Size size) {
    using namespace engine::math;
    using game::TextureId;
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {};
    scene.sky.cloudCoverage = 0;
    SceneRenderer renderer(
        RenderSettings{.shadows = false, .screenSpaceAmbientOcclusion = false, .worldReflectionMapSize = 0});
    const auto icon = [&](TextureId id, float yaw) {
        return Sprite{.model = multiply(rotateY(yaw), scale({1, 1, .24f})),
                      .texture = &assets.texture(id),
                      .rippleColor = {.85f, .56f, .22f},
                      .profile = &assets.spriteMesh(id),
                      .outlinePixels = 1};
    };
    const int center = ((size.height / 2) * size.width + size.width / 2) * 3;
    scene.foregroundObjects = {icon(TextureId::HeartRed, radians(-14))};
    const auto normal = renderFrame(renderer, scene, size);
    CHECK(normal[center] > 220 && normal[center + 1] < 100);
    renderer.setMode(RenderMode::Psx);
    const auto retro = renderFrame(renderer, scene, size);
    CHECK(std::equal(normal.begin() + center, normal.begin() + center + 3, retro.begin() + center));
    scene.foregroundBursts.push_back({.model = std::get<Sprite>(scene.foregroundObjects.front()).model,
                                      .shape = &assets.spriteOutline(TextureId::HeartRed),
                                      .color = {1, .08f, .12f},
                                      .progress = .24f,
                                      .widthPixels = .85f});
    const auto wave = renderFrame(renderer, scene, size);
    CHECK(difference(retro, wave) > .12);
    scene.foregroundBursts.clear();
    CHECK(renderFrame(renderer, scene, size) == retro);
    scene.foregroundObjects = {icon(TextureId::HeartLost, radians(-14))};
    const auto lost = renderFrame(renderer, scene, size);
    CHECK(lost[center] < 100);
    scene.foregroundObjects.clear();
    const auto background = renderFrame(renderer, scene, size);
    scene.foregroundObjects = {icon(TextureId::HeartRed, kPi * .5f)};
    const auto edge = renderFrame(renderer, scene, size);
    CHECK(difference(edge, background) > .12); // The extruded heart stays visible edge-on.

    auto star = icon(TextureId::PointsStar, 0);
    star.iridescence = .59f;
    auto side = icon(TextureId::PointsStar, kPi * .5f);
    side.iridescence = star.iridescence;
    const int offset = (size.height / 28) * 3;
    const auto colorDistance = [](const auto& a, int first, const auto& b, int second) {
        return std::abs(int(a[first]) - b[second]) + std::abs(int(a[first + 1]) - b[second + 1]) +
               std::abs(int(a[first + 2]) - b[second + 2]);
    };
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        scene.foregroundObjects = {star};
        scene.time = 0;
        const auto start = renderFrame(renderer, scene, size);
        scene.time = .6f;
        const auto later = renderFrame(renderer, scene, size);
        CHECK(colorDistance(start, center - offset, start, center + offset) > 60);
        for (int point : {center - offset, center, center + offset}) {
            CHECK(colorDistance(start, point, later, point) > 60); // The hue moves across the painted face.
        }
        const int outside = center + 4 * offset;
        CHECK(colorDistance(start, outside, later, outside) <= 3);

        scene.foregroundObjects = {side};
        scene.time = 0;
        const auto sideStart = renderFrame(renderer, scene, size);
        scene.time = .6f;
        const auto sideLater = renderFrame(renderer, scene, size);
        const int depthOffset = std::max(1, size.height / 96) * 3;
        // One contour wall has constant texture coordinates across its depth.
        CHECK(colorDistance(sideStart, center - depthOffset, sideStart, center + depthOffset) > 22);
        CHECK(colorDistance(sideStart, center, sideLater, center) > 22);
    }
}

void runtimeSettingsChecks(const game::GameAssets& assets, Size size) {
    using namespace engine::math;
    RenderSettings settings;
    settings.worldReflectionMapSize = 0;
    settings.planarReflectionSize = 0;
    settings.screenSpaceAmbientOcclusion = false;
    settings.shadowMapSize = 512;
    SceneRenderer renderer(settings);
    Scene scene;
    scene.camera.position = {0, 4, 7};
    scene.camera.target = {0, 0, 0};
    scene.camera.fisheyeStrength = .1f;
    scene.light.shadow.center = {0, 0, 0};
    scene.light.shadow.halfWidth = scene.light.shadow.halfHeight = 10;
    Quad ground;
    ground.model = multiply(rotateX(kPi * .5f), scale({30, 30, 1}));
    ground.normal = {0, 1, 0};
    ground.color = {.7f, .7f, .7f};
    scene.objects.emplace_back(ground);
    scene.objects.emplace_back(Cube{translation({0, .5f, 0}), {.9f, .1f, .05f}});
    const auto frame = [&] { return renderFrame(renderer, scene, size); };
    const auto baseline = frame();
    auto changed = settings;
    changed.shadows = false;
    renderer.setSettings(changed);
    const auto unshadowed = frame();
    std::size_t brighter = 0;
    for (std::size_t i = 0; i < baseline.size(); i += 3) {
        if (int(unshadowed[i]) > int(baseline[i]) + 10)
            ++brighter;
    }
    CHECK(brighter > 20);
    renderer.setSettings(settings);
    CHECK(frame() == baseline);
    changed = settings;
    changed.renderScale = .5f;
    renderer.setSettings(changed);
    CHECK(frame() != baseline);
    changed = settings;
    changed.antiAliasing = true;
    renderer.setSettings(changed);
    CHECK(frame() != baseline);
    renderer.setSettings(settings);
    CHECK(frame() == baseline);
    renderer.setMode(RenderMode::Psx);
    const auto retro = frame();
    changed.renderScale = .5f;
    renderer.setSettings(changed);
    CHECK(frame() == retro); // Normal resolution/FXAA preferences preserve the pixel raster.
    renderer.render(scene, size, {384, 216});
    checkState();
    CHECK(capture(size) != retro);
    CHECK(renderer.settings().retroSize.width == settings.retroSize.width);
    CHECK(renderer.settings().retroSize.height == settings.retroSize.height);
    CHECK(frame() == retro); // The override applies only to the supplied view.
    renderer.render(scene, size, {size.width / 2 + 1, size.height / 2 + 1});
    const auto fitted = capture(size);
    const auto lit = [&](int x, int y) {
        const auto i = (y * size.width + x) * 3;
        return fitted[i] || fitted[i + 1] || fitted[i + 2];
    };
    CHECK(lit(0, 0) && lit(size.width - 1, 0) && lit(0, size.height - 1) && lit(size.width - 1, size.height - 1));
    checkThrows([&] { renderer.render(scene, size, {0, 216}); });
    renderer.setMode(RenderMode::Normal);
    renderer.setSettings(settings);
    Quad particle;
    particle.model = multiply(translation({-1, 1, 1}), scale({.8f, .8f, 1}));
    particle.color = {1, 0, 1};
    scene.particles.push_back(particle);
    CHECK(frame() != baseline);
    changed = settings;
    changed.foliageParticles = false;
    renderer.setSettings(changed);
    CHECK(frame() == baseline);
    changed.renderScale = 0;
    checkThrows([&] { renderer.setSettings(changed); });
    CHECK(near(renderer.settings().renderScale, 1));
    game::WorldScene world(assets);
    CHECK(!world.build({.time = 1}).particles.empty());
    world.setFoliageParticles(false);
    CHECK(world.build({.time = 1}).particles.empty());
    world.setFoliageParticles(true);
    CHECK(!world.build({.time = 1}).particles.empty());
}

void sceneChecks() {
    engine::platform::Window window({"Renderer regression tests", {360, 640}, true, false});
    game::GameAssets assets(TEST_ASSET_DIR);
    game::WorldScene world(assets);
    SceneRenderer renderer;
    ambientOcclusionChecks(window.drawableSize());
    cutoutAndOutlineChecks(window.drawableSize());
    silhouetteOutlineChecks(window.drawableSize());
    celShadingChecks(window.drawableSize());
    foregroundSpriteChecks(assets, window.drawableSize());
    runtimeSettingsChecks(assets, window.drawableSize());
    CHECK(!renderer.psxDitheredShadows());
    for (float scroll : {0.0f, 5.0f, 37.0f, 99.0f, 1217.0f}) {
        buildingShaderChecks(assets, world, scroll);
    }
    skyCloudChecks(window.drawableSize());
    const Texture skybox(std::filesystem::path(TEST_FIXTURE_DIR) / "skybox.png", {TextureFilter::Nearest, false, true});
    skyPanoramaChecks(skybox, window.drawableSize());
    texturedSkyChecks(assets, world, skybox, window.drawableSize());
    skyCycleChecks(assets, world, window.drawableSize());
    buildingMaterialChecks(assets, window.drawableSize());
    streetMaterialChecks(assets, world, window.drawableSize());
    sceneryChecks(assets, world, window.drawableSize());
    streetLampChecks(assets, world, window.drawableSize());
    surfaceDetailChecks(assets, window.drawableSize());
    gameReflectionChecks(assets, world, window.drawableSize());
    streetBumpChecks(assets, window.drawableSize());
    sidewalkSamplingChecks(assets, world, window.drawableSize());
    shadowEdgeChecks(window.drawableSize());
    ditheredShadowChecks(assets, window.drawableSize());
    collectibleChecks(assets, world, renderer, window.drawableSize());
    spriteDitherChecks(assets, window.drawableSize());
    collectionBurstChecks(world, renderer, window.drawableSize());
    subdivisionChecks(assets, window.drawableSize());
    lensChecks(renderer, window.drawableSize());
    const std::vector<game::Entity> entities = {
        {game::EntityType::Obstacle, 0, -2, 0, 0},          {game::EntityType::Obstacle, 2, -8, 0, 1},
        {game::EntityType::ScoreCollectible, 1, -13, 0, 0}, {game::EntityType::SlowCollectible, 0, -19, 0, 1},
        {game::EntityType::Obstacle, 1, -35, 0, 0},         {game::EntityType::Obstacle, 0, -60, 0, 1}};
    const std::vector<game::CollectEffect> effects = {{{game::EntityType::ScoreCollectible, 2, -4}, 1.8f}};
    const game::WorldFrame sample{.roadScroll = 5, .time = 2, .entities = entities, .effects = effects};
    for (Size requested : {Size{360, 640}, Size{640, 360}, Size{240, 384}}) {
        window.setSize(requested);
        SDL_PumpEvents();
        renderer.render(world.build(sample), window.drawableSize());
        window.swap();
        SDL_PumpEvents();
        const Size size = window.drawableSize();
        menuOverlayChecks(world, renderer, size);
        if (size.width > size.height) {
            skyCloudChecks(size); // Square cloud pixels and angular discs in landscape too.
        }
        renderer.setRetroMode(false);
        renderer.render(world.build(sample), size);
        const auto normal = capture(size);
        checkState();
        CHECK(std::count_if(normal.begin(), normal.end(), [](auto value) { return value > 30; }) > 1000);
        renderer.setRetroMode(true);
        renderer.render(world.build(sample), size);
        const auto retro = capture(size);
        CHECK(retro != normal);
        checkState();
        renderer.setRetroMode(true);
        renderer.render(world.build(sample), size);
        CHECK(!glIsEnabled(GL_DITHER)); // Explicit PS1 dithering replaces driver dithering.
        CHECK(capture(size) == retro);
        renderer.setRetroMode(false);
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, 0, 1, 1);
        glDepthFunc(GL_ALWAYS);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glBlendEquation(GL_FUNC_SUBTRACT);
        glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        glEnable(GL_SAMPLE_COVERAGE);
        glDisable(GL_MULTISAMPLE);
        renderer.render(world.build(sample), size);
        CHECK(capture(size) == normal);
        for (int frame = 0; frame < 12; ++frame) {
            constexpr RenderMode modes[] = {RenderMode::Normal, RenderMode::Psx};
            renderer.setMode(modes[frame % 2]);
            renderer.render(world.build({.playerX = (frame % 3 - 1) * 2.2f,
                                         .roadScroll = frame * 3.0f,
                                         .time = frame / 60.0f,
                                         .entities = entities}),
                            size);
            checkState();
        }
    }
    // Reusable API: draw a scene with no Subway assets or world builder.
    Scene scene;
    scene.camera.position = {0, 4, 7};
    scene.objects.emplace_back(Cube{engine::math::identity(), {0.2f, 0.6f, 1}});
    renderer.setRetroMode(false);
    renderer.render(scene, window.drawableSize());
    checkState();
    renderer.render(scene, {0, 0});
    CHECK(glGetError() == GL_NO_ERROR);
}
void ownershipChecks() {
    // A second independent context verifies teardown/recreation and loading failure recovery.
    engine::platform::Window window({"Resource lifetime tests", {160, 160}, false, false});
    constexpr std::array<std::uint8_t, 3> matte = {69, 40, 60};
    const auto rgba = [](const Texture& texture) {
        std::vector<unsigned char> pixels(texture.size().width * texture.size().height * 4);
        glBindTexture(GL_TEXTURE_2D, texture.id());
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        return pixels;
    };
    for (const auto name : {"elio.png", "lorenzo.png", "pedro.png"}) {
        const auto path = std::filesystem::path(TEST_ASSET_DIR) / "textures/dev_icons" / name;
        Texture source(path, {TextureFilter::Nearest});
        Texture cutout(path, {TextureFilter::Nearest, false, false, true, matte});
        const auto before = rgba(source), after = rgba(cutout);
        const auto alpha = cutout.alphaMask();
        CHECK(std::count(alpha.begin(), alpha.end(), 0) > 30);
        CHECK(std::count(alpha.begin(), alpha.end(), 255) > 100);
        for (std::size_t pixel = 0; pixel < alpha.size(); ++pixel) {
            CHECK(after[pixel * 4 + 3] == alpha[pixel]); // GPU cutout agrees with geometry and picking.
            for (int channel = 0; channel < 3; ++channel)
                CHECK(before[pixel * 4 + channel] == after[pixel * 4 + channel]);
        }
    }
    // An opaque matte inside the artwork stays intact; existing source alpha wins.
    TempDirectory folder;
    const auto fixture = folder.path / "matte.tga";
    std::array<unsigned char, 18 + 5 * 5 * 4> image{};
    image[2] = 2; // Uncompressed true-color TGA, BGRA pixels.
    image[12] = image[14] = 5;
    image[16] = 32;
    image[17] = 8 | 0x20; // Alpha bits and top-left image origin.
    for (int y = 0; y < 5; ++y) {
        for (int x = 0; x < 5; ++x) {
            auto* pixel = image.data() + 18 + (y * 5 + x) * 4;
            const bool wall = x >= 1 && x <= 3 && y >= 1 && y <= 3 && (x != 2 || y != 2);
            pixel[0] = wall ? 200 : matte[2];
            pixel[1] = wall ? 200 : matte[1];
            pixel[2] = wall ? 200 : matte[0];
            pixel[3] = 255;
        }
    }
    const auto writeFixture = [&] {
        std::ofstream output(fixture, std::ios::binary);
        output.write(reinterpret_cast<const char*>(image.data()), image.size());
        CHECK(output.good());
    };
    writeFixture();
    Texture recovered(fixture, {TextureFilter::Mipmapped, false, false, true, matte});
    CHECK(recovered.alphaMask()[0] == 0 && recovered.alphaMask()[12] == 255);
    CHECK(recovered.maxMipLevel() == 2);
    image[18 + 3] = 77;
    writeFixture();
    Texture preserved(fixture, {TextureFilter::Nearest, false, false, true, matte});
    CHECK(preserved.alphaMask()[0] == 77 && preserved.alphaMask()[1] == 255);
    Texture flipped(fixture, {TextureFilter::Nearest, false, true, true, matte});
    CHECK(flipped.alphaMask()[20] == 77 && flipped.alphaMask()[0] == 255);
    checkThrows([] { Texture missing("/nonexistent/subway-texture.png"); });
    Texture original(std::filesystem::path(TEST_ASSET_DIR) / "textures/collectibles/water.png",
                     {TextureFilter::Nearest, false, true, true});
    const auto id = original.id();
    const std::vector<unsigned char> alpha(original.alphaMask().begin(), original.alphaMask().end());
    {
        Texture moved(std::move(original));
        CHECK(original.id() == 0 && moved.id() == id);
        CHECK(std::equal(alpha.begin(), alpha.end(), moved.alphaMask().begin(), moved.alphaMask().end()));
        Texture assigned;
        assigned = std::move(moved);
        CHECK(moved.id() == 0 && assigned.id() == id);
        CHECK(std::equal(alpha.begin(), alpha.end(), assigned.alphaMask().begin(), assigned.alphaMask().end()));
        CHECK(glIsTexture(id));
    }
    CHECK(!glIsTexture(id));
    checkThrows([] { Mesh invalid({}, 0, {}); });
    CHECK(glGetError() == GL_NO_ERROR);
}
} // namespace
int main() {
    try {
        sceneChecks();
        ownershipChecks();
        std::cout << "Graphics tests passed: both modes, resizing, stable output, state and resource lifetimes\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
