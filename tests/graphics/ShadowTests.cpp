#include "WorldChecks.h"
#include "game/GameConfig.h"
#include <cmath>
#include <limits>

namespace graphics_test {
using namespace engine::graphics;

void shadowEdgeChecks(Size size) {
    constexpr int nativeSize = 256;
    RenderSettings settings;
    settings.retroSize = {nativeSize, nativeSize};
    settings.shadowMapSize = 256;
    settings.retroPixelStep = 0; // Keep this check about shadow shading.
    settings.retroDitherStrength = 0;
    SceneRenderer filtered(settings);
    settings.retroDitherStrength = 1;
    SceneRenderer dithered(settings);
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {0, 0, 0};
    scene.light.direction = {1.6f, .6f, 1};
    scene.light.ambient = .25f;
    scene.light.shadow.halfWidth = scene.light.shadow.halfHeight = 6;
    scene.light.shadow.lightDistance = 24;
    scene.light.shadow.farPlane = 64;
    scene.sky.sunSize = scene.sky.cloudCoverage = 0;
    Quad receiver;
    receiver.model = engine::math::scale({12, 12, 1});
    receiver.worldSize = {12, 12};
    receiver.normal = {0, 0, 1};
    receiver.color = {.74f, .67f, .55f};
    receiver.castsShadow = false;
    Quad caster;
    // The offscreen caster puts a broad shadow down the center of the receiver.
    caster.model =
        engine::math::multiply(engine::math::translation({3.2f, .8f, 2}), engine::math::scale({2.8f, 12, 1}));
    auto frame = [&](SceneRenderer& renderer) { return renderFrame(renderer, scene, size); };
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        filtered.setMode(mode);
        dithered.setMode(mode);
        scene.objects = {receiver};
        const auto fullyLit = frame(dithered);
        CHECK(frame(filtered) == fullyLit); // Lit flat colors remain clean.
        std::get<Quad>(scene.objects.front()).castsShadow = true;
        CHECK(frame(dithered) == fullyLit); // A sloping receiver must not cast speckles onto itself.
        scene.objects = {receiver};
        scene.objects.emplace_back(caster);
        const auto smooth = frame(filtered);
        const auto stippled = frame(dithered);
        if (mode != RenderMode::Psx) {
            CHECK(smooth == stippled);
            continue;
        }
        std::size_t changed = 0;
        for (int y = 0; y < size.height; ++y) {
            for (int x = 0; x < size.width; ++x) {
                const int nativeX = x * nativeSize / size.width;
                const auto index = (y * size.width + x) * 3;
                const bool same = smooth[index] == stippled[index] && smooth[index + 1] == stippled[index + 1] &&
                                  smooth[index + 2] == stippled[index + 2];
                if (nativeX < nativeSize / 8 || nativeX > nativeSize * 7 / 8 ||
                    (nativeX > nativeSize * .42f && nativeX < nativeSize * .58f)) {
                    CHECK(same); // Fully lit areas and the deep shadow stay solid.
                }
                changed += !same;
            }
        }
        CHECK(changed > 30);                // The actual cast-shadow edges get the ordered blend.
        CHECK(frame(dithered) == stippled); // No random/time-dependent shadow noise.
        // Follow the same material points during an integer-pixel camera pan.
        // A screen-anchored shadow pattern would flip between the two lighting colors.
        const float worldPixel = 8 * std::tan(engine::math::radians(30)) / nativeSize;
        const float fit = float(std::min(size.width, size.height)) / nativeSize;
        auto sample = [&](const auto& pixels, int nativeX, int nativeY, int channel) {
            const int x = int((size.width - nativeSize * fit) * .5f + (nativeX + .5f) * fit);
            const int y = int((size.height - nativeSize * fit) * .5f + (nativeY + .5f) * fit);
            return int(pixels[(y * size.width + x) * 3 + channel]);
        };
        for (int pan : {1, 2, 3}) {
            scene.camera.position.x = scene.camera.target.x = pan * worldPixel;
            const auto moving = frame(dithered);
            for (int y = nativeSize / 4; y < nativeSize * 3 / 4; ++y) {
                for (int x = nativeSize / 8; x < nativeSize * 7 / 8 - pan; ++x) {
                    for (int channel = 0; channel < 3; ++channel) {
                        // Presentation can differ by one RGB555 step; a shadow flip is much larger.
                        CHECK(std::abs(sample(moving, x, y, channel) - sample(stippled, x + pan, y, channel)) <= 10);
                    }
                }
            }
        }
        scene.camera.position.x = scene.camera.target.x = 0;
    }

    // A thin offscreen caster projects across the center of both maps. Move the finer
    // map sideways in light space to sample its interior, blend band and exterior.
    using namespace engine::math;
    caster.model = multiply(translation({3.2f, 1.2f, 2}), scale({.07f, 12, 1}));
    scene.objects = {receiver, caster};
    const auto side = normalize(cross({0, 1, 0}, scene.light.direction));
    auto shadow = [&](float offset) {
        scene.light.shadow.focusCenter = {side.x * offset, 0, side.z * offset};
        const auto pixels = frame(filtered);
        return int(pixels[3 * (size.height / 2 * size.width + size.width / 2)]);
    };
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        filtered.setMode(mode);
        scene.light.shadow.focusHalfExtent = .5f;
        const int fine = shadow(0);
        const int blended = shadow(.425f);
        const int coarse = shadow(.625f);
        CHECK(fine + 5 < blended && blended + 5 < coarse);
        scene.light.shadow.focusHalfExtent = 0;
        CHECK(shadow(0) == coarse);
    }
}

void ditheredShadowChecks(const game::GameAssets& assets, Size size) {
    using namespace engine::math;
    constexpr int nativeSize = 256;
    RenderSettings settings;
    settings.retroSize = {nativeSize, nativeSize};
    settings.shadowMapSize = 256;
    settings.retroPixelStep = 0;
    settings.psxDitheredShadows = true;
    SceneRenderer renderer(settings);
    CHECK(renderer.psxDitheredShadows());
    settings.psxDitheredShadowDarkness = 0;
    SceneRenderer previous(settings);
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {0, 0, 0};
    scene.light.direction = {1.6f, .6f, 1};
    scene.light.ambient = .25f;
    scene.light.shadow.halfWidth = scene.light.shadow.halfHeight = 6;
    scene.light.shadow.lightDistance = 24;
    scene.light.shadow.farPlane = 64;
    scene.sky.sunSize = scene.sky.cloudCoverage = 0;
    Quad receiver;
    receiver.model = scale({12, 12, 1});
    receiver.worldSize = {12, 12};
    receiver.normal = {0, 0, 1};
    receiver.color = {.74f, .67f, .55f};
    receiver.castsShadow = false;
    Quad textured = receiver;
    textured.texture = &assets.texture(game::TextureId::Sidewalk);
    Quad building = receiver;
    building.texture = &assets.texture(game::TextureId::Skyscraper);
    building.skyscraperWindows = true;
    Quad material = textured;
    material.pbrSurface = true;
    material.surfaceMaterial = {.94f, 0, .7f};
    Cube cube{scale({12, 12, .02f}), receiver.color};
    Cube materialCube = cube;
    materialCube.pbrSurface = true;
    materialCube.surfaceMaterial = {.45f, 0, 1};
    engine::assets::ModelData data;
    engine::assets::PrimitiveData primitive;
    primitive.vertices = {-6, -6, 0, 0, 0, 1, 0, 0, 6,  -6, 0, 0, 0, 1, 1, 0,
                          6,  6,  0, 0, 0, 1, 1, 1, -6, 6,  0, 0, 0, 1, 0, 1};
    primitive.indices = {0, 1, 2, 0, 2, 3};
    primitive.material.baseColor = {.74f, .67f, .55f, 1};
    data.primitives.push_back(primitive);
    Model model(data);
    const std::vector<DrawCommand> receivers = {receiver,
                                                textured,
                                                building,
                                                material,
                                                cube,
                                                materialCube,
                                                ModelInstance{identity(), &model},
                                                ModelInstance{identity(), &model, true}};
    Quad caster;
    caster.model = multiply(translation({3.2f, .8f, 2}), scale({2.8f, 12, 1}));
    auto frame = [&](SceneRenderer& target) { return renderFrame(target, scene, size); };
    const float fit = float(std::min(size.width, size.height)) / nativeSize;
    auto sample = [&](const auto& pixels, int x, int y, int channel) {
        const int outputX = int((size.width - nativeSize * fit) * .5f + (x + .5f) * fit);
        const int outputY = int((size.height - nativeSize * fit) * .5f + (y + .5f) * fit);
        return int(pixels[(outputY * size.width + outputX) * 3 + channel]);
    };
    for (const auto& surface : receivers) {
        for (float ambient : {.25f, .8f}) {
            scene.light.ambient = ambient;
            for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
                renderer.setMode(mode);
                previous.setMode(mode);
                renderer.setPsxDitheredShadows(false);
                CHECK(!renderer.psxDitheredShadows());
                scene.objects = {surface};
                const auto lit = frame(renderer);
                renderer.setPsxDitheredShadows(true);
                CHECK(renderer.psxDitheredShadows());
                CHECK(frame(renderer) == lit); // An unoccluded material must not acquire a checkerboard.
                CHECK(frame(previous) == lit);
                scene.objects.emplace_back(caster);
                const auto mesh = frame(renderer);
                const auto faint = frame(previous);
                renderer.setPsxDitheredShadows(false);
                const auto solid = frame(renderer);
                if (mode == RenderMode::Psx) {
                    std::size_t contrast = 0, strengthened = 0;
                    for (int y = nativeSize / 4; y < nativeSize * 3 / 4; ++y) {
                        for (int x = 110; x < 146; ++x) {
                            for (int channel = 0; channel < 3; ++channel) {
                                const int bright = sample(lit, x, y, channel);
                                const int dark = sample(solid, x, y, channel);
                                const int old = sample(faint, x, y, channel);
                                const int actual = sample(mesh, x, y, channel);
                                if ((x + y) % 2 != 0) {
                                    CHECK(std::abs(old - bright) <= 10);
                                    CHECK(std::abs(actual - bright) <= 10); // Holes still expose the lit texture.
                                } else {
                                    CHECK(std::abs(old - dark) <= 10); // Zero darkness preserves the former mesh look.
                                    CHECK(actual <= old + 10);
                                    strengthened += old - actual > 8;
                                    contrast += bright - actual > 20;
                                }
                            }
                        }
                    }
                    // More contrast even with strong ambient fill and metallic sky reflections.
                    CHECK(contrast > 1000 && strengthened > 1000 && mesh != solid);
                } else {
                    CHECK(mesh == solid && faint == solid); // Normal mode ignores both mesh settings.
                }
                renderer.setPsxDitheredShadows(true);
                CHECK(frame(renderer) == mesh);
                renderer.setPsxDitheredShadows(false);
                CHECK(frame(renderer) == solid); // Toggling back restores shadows without lingering state.
            }
            // Self-occlusion on a face turned away from the sun must not dither ambient fill.
            scene.light.direction.z = -1;
            scene.objects = {surface};
            renderer.setMode(RenderMode::Psx);
            const auto sunAway = frame(renderer);
            renderer.setPsxDitheredShadows(true);
            CHECK(frame(renderer) == sunAway);
            renderer.setPsxDitheredShadows(false);
            scene.light.direction.z = 1;
        }
    }
}

void subdivisionChecks(const game::GameAssets& assets, Size size) {
    using namespace engine::math;
    RenderSettings settings;
    settings.retroSize = {160, 160};
    settings.shadowMapSize = 64;
    settings.retroPixelStep = 0; // Isolate UV distortion from vertex coordinate rounding.
    settings.psxSubdivideQuads = false;
    SceneRenderer coarse(settings);
    settings.psxSubdivideQuads = true;
    SceneRenderer subdivided(settings);
    coarse.setMode(RenderMode::Psx);
    subdivided.setMode(RenderMode::Psx);
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {0, 0, 0};
    scene.sky.cloudCoverage = 0;
    scene.sky.sunSize = 0;
    Quad road;
    road.texture = &assets.texture(game::TextureId::Road);
    road.model = multiply(rotateX(radians(55)), scale({3, 4, 1}));
    road.worldSize = {3, 4};
    road.receivesShadow = road.castsShadow = false;
    for (bool pbr : {false, true}) {
        road.pbrSurface = pbr;
        road.model.values[14] = 0;
        road.affineStrength = 0;
        scene.objects = {road};
        coarse.render(scene, size);
        const auto reference = capture(size);
        road.affineStrength = 1;
        scene.objects = {road};
        coarse.render(scene, size);
        const auto warped = capture(size);
        subdivided.render(scene, size);
        const auto improved = capture(size);
        auto error = [&](const auto& frame) {
            std::uint64_t difference = 0;
            for (std::size_t i = 0; i < frame.size(); ++i) {
                difference += std::abs(int(frame[i]) - reference[i]);
            }
            return difference;
        };
        CHECK(error(improved) < error(warped) * .75);
        CHECK(improved != reference); // Every subdivided triangle still uses affine interpolation.
        GLuint query = 0;
        glGenQueries(1, &query);
        GLuint topology = 0;
        for (float distance : {0.0f, 3.0f, 10.0f, 60.0f}) {
            road.model.values[14] = -distance;
            scene.objects = {road};
            glBeginQuery(GL_PRIMITIVES_GENERATED, query);
            subdivided.render(scene, size);
            glEndQuery(GL_PRIMITIVES_GENERATED);
            GLuint primitives = 0;
            glGetQueryObjectuiv(query, GL_QUERY_RESULT, &primitives);
            if (distance == 0) {
                topology = primitives;
            }
            CHECK(primitives == topology); // Camera motion cannot switch the affine triangle grid.
        }
        glDeleteQueries(1, &query);
        checkState();
    }
}
} // namespace graphics_test
