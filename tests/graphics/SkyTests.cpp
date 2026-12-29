#include "WorldChecks.h"
#include "game/GameConfig.h"
#include <cmath>
#include <limits>

namespace graphics_test {
using namespace engine::graphics;

void skyCloudChecks(Size size) {
    using namespace engine::math;
    RenderSettings settings;
    settings.retroSize = size; // Compare projections without letterboxing.
    SceneRenderer renderer(settings);
    Scene base;
    base.camera.position = {0, 8, 0};
    base.camera.target = {0, 8.25f, -1};
    base.sky.sunSize = base.sky.cloudCoverage = 0;
    Scene scene = base;
    auto frame = [&] {
        return renderFrame(renderer, scene, size);
    };
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        scene = base;
        const auto clear = frame();
        for (std::size_t i = 2; i < clear.size(); i += 3) {
            CHECK(clear[i] > 215); // The blue sky continues to the horizon, without a gray silhouette.
        }
        scene.camera.position = {80, 24, -60};
        scene.camera.target = {80, 24.25f, -61};
        CHECK(frame() == clear); // The distant dome does not follow camera translation.
        scene = base;
        scene.camera.target = {1, 8.25f, 0};
        CHECK(difference(frame(), clear) < .1); // Clear-sky haze has no fabricated horizon geometry.
        scene.camera.target = base.camera.target;
        CHECK(frame() == clear); // A complete turn returns to the same sky.

        // Camera roll rotates the sky gradient with geometry.
        scene.camera.up = {0, -1, 0};
        const auto rolled = frame();
        double rollError = 0;
        for (std::size_t pixel = 0; pixel < clear.size() / 3; ++pixel) {
            for (int channel = 0; channel < 3; ++channel) {
                rollError +=
                    std::abs(int(rolled[pixel * 3 + channel]) - clear[clear.size() - (pixel + 1) * 3 + channel]);
            }
        }
        CHECK(rollError / clear.size() < 1.5);
        scene = base;
        scene.camera.target = {0, 9, -0.125f};
        const auto overhead = frame();
        CHECK(difference(overhead, clear) > 10); // Pitch moves the horizon out of view.
        for (std::size_t i = 2; i < overhead.size(); i += 3) {
            CHECK(overhead[i] > 200); // No black pole at high elevation.
        }

        scene = base;
        scene.sky.cloudCoverage = Sky{}.cloudCoverage;
        const auto day = frame();
        scene.camera.target = {1, 8.25f, 0};
        CHECK(frame() != day); // Clouds retain their world positions as the camera turns.
        scene.camera.target = base.camera.target;
        CHECK(frame() == day);
        scene.time = .05f;
        CHECK(frame() == day); // Wind advances at four ticks per second, without noise reseeding.
        scene.time = 8;
        const auto drift = frame();
        CHECK(drift != day);
        // This view's bottom rays are below the world horizon. Wind must not
        // turn the clear horizon into an animated fog strip.
        const auto horizonEnd = static_cast<std::size_t>(size.height * .15f) * size.width * 3;
        CHECK(std::equal(day.begin(), day.begin() + horizonEnd, drift.begin()));
        const auto visibleCloudPixels = [&](const auto& pixels) {
            std::size_t count = 0;
            for (std::size_t i = 0; i < pixels.size(); i += 3) {
                if (std::abs(int(pixels[i]) - clear[i]) + std::abs(int(pixels[i + 1]) - clear[i + 1]) +
                        std::abs(int(pixels[i + 2]) - clear[i + 2]) >
                    8) {
                    ++count;
                }
            }
            return count;
        };
        const auto cloudPixels = visibleCloudPixels(day);
        CHECK(cloudPixels > day.size() / 30 && cloudPixels < day.size() * .15); // Default has open blue gaps.
        scene.time = 0;
        scene.sky.cloudCoverage = 1;
        const auto overcast = frame();
        CHECK(overcast != day);
        CHECK(visibleCloudPixels(overcast) > cloudPixels * 1.5); // Coverage fills clouds rather than a fog overlay.
        scene.sky.cloudCoverage = Sky{}.cloudCoverage;
        scene.light.direction = {1, 2, -1};
        CHECK(frame() != day); // Density-derived shading responds to the sun.
        scene.light.direction = base.light.direction;
        scene.camera.position.x = scene.camera.target.x = 20;
        const auto parallax = frame();
        CHECK(parallax != day); // Finite cloud layers have subtle positional depth.
        CHECK(std::equal(day.begin(), day.begin() + horizonEnd, parallax.begin()));

        scene = base;
        scene.sky.cloudCoverage = Sky{}.cloudCoverage;
        scene.camera.target = {-.001f, 8.25f, 1};
        const auto seamLeft = frame();
        scene.camera.target.x = .001f;
        CHECK(difference(frame(), seamLeft) < 3); // No longitude seam through 180 degrees.
        scene.camera.target = {0, 9, 0};
        scene.camera.up = {0, 0, -1};
        const auto zenith = frame();
        CHECK(zenith != day);
        scene.sky.nightBlend = 1;
        CHECK(frame() != zenith);

        // Locate the sun's white core and compare it to the same perspective
        // projection used by world objects; zoom changes angular disc size.
        scene = base;
        scene.camera.target = {0, 8, -1};
        scene.light.direction = {.14f, .25f, -1};
        scene.sky.sunSize = 14;
        auto discArea = [&](const auto& pixels, bool moon = false) {
            double xSum = 0, ySum = 0;
            int count = 0;
            for (int y = 0; y < size.height; ++y) {
                for (int x = 0; x < size.width; ++x) {
                    const auto index = (y * size.width + x) * 3;
                    const bool core = moon ? pixels[index] > 180 && pixels[index] < 220 && pixels[index + 1] > 165 &&
                                                 pixels[index + 2] > 130 && pixels[index + 2] < 165
                                           : pixels[index] > 240 && pixels[index + 1] > 240 && pixels[index + 2] > 240;
                    if (core) {
                        xSum += x + .5;
                        ySum += y + .5;
                        ++count;
                    }
                }
            }
            CHECK(count > 50);
            const auto dir = normalize(scene.light.direction);
            const Vec3 point = {dir.x * 100, scene.camera.position.y + dir.y * 100, dir.z * 100};
            const auto projection = scene.camera.viewProjection(float(size.width) / size.height);
            const auto clip = transformPoint(projection, point);
            const auto& m = projection.values;
            const float w = m[3] * point.x + m[7] * point.y + m[11] * point.z + m[15];
            CHECK(std::abs(xSum / count - (clip.x / w * .5f + .5f) * size.width) < 4);
            CHECK(std::abs(ySum / count - (clip.y / w * .5f + .5f) * size.height) < 4);
            return count;
        };
        const auto wideSun = discArea(frame());
        scene.camera.verticalFov = 40;
        const auto zoomedSun = discArea(frame());
        CHECK(zoomedSun > wideSun * 2 && zoomedSun < wideSun * 3);
        scene.sky.sunSize = 0;
        const auto noSun = frame();
        scene.sky.nightBlend = 1;
        const auto night = frame();
        CHECK(night != noSun);
        CHECK(discArea(night, true) > zoomedSun * 2); // The stylized moon stays at the light's bearing.
        scene.camera.position = {80, 24, -60};
        scene.camera.target = {80, 24, -61};
        CHECK(frame() == night);

        scene = base;
        scene.camera.position = {0, 0, 4};
        scene.camera.target = {0, 0, 0};
        scene.objects = {Cube{identity(), {.95f, .05f, .05f}}};
        const auto occlusion = frame();
        const auto center = (size.height / 2 * size.width + size.width / 2) * 3;
        CHECK(occlusion[center] > occlusion[center + 1] + 40); // Sky never writes scene depth.
    }
}

void skyPanoramaChecks(const Texture& skybox, Size size) {
    RenderSettings settings;
    settings.retroSize = size;
    SceneRenderer renderer(settings);
    Scene scene;
    scene.sky.panorama = &skybox;
    constexpr float scrollSpeed = .002f;
    scene.sky.panoramaScrollSpeed = scrollSpeed;
    scene.camera.position = {0, 0, 0};
    scene.camera.target = {0, .3f, -1};
    const auto frame = [&] {
        return renderFrame(renderer, scene, size);
    };
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        scene.camera.position = {0, 0, 0};
        scene.camera.target = {0, .3f, -1};
        scene.sky.nightBlend = 0;
        scene.time = 0;
        const auto panorama = frame();
        scene.sky.cloudCoverage = 1;
        CHECK(frame() == panorama); // The bitmap path does not generate animated procedural clouds.
        scene.time = 8;
        const auto scrolled = frame();
        CHECK(difference(scrolled, panorama) > 1); // Gentle horizontal drift in either rendering mode.
        CHECK(frame() == scrolled);                // A frozen game clock also freezes the panorama.
        scene.sky.panoramaScrollSpeed = 0;
        CHECK(frame() == panorama); // Zero speed retains the original stationary sky.
        scene.sky.panoramaScrollSpeed = scrollSpeed;
        scene.time = 2 / scrollSpeed;
        CHECK(difference(frame(), panorama) < .1); // The full mirrored wrap returns without a visible jump.
        scene.time = 0;
        scene.camera.position = {20, 3, -8};
        scene.camera.target = {20, 3.3f, -9};
        CHECK(difference(frame(), panorama) < .1); // World direction, independent of camera translation.
        scene.camera.target = {21, 3.3f, -8};
        CHECK(difference(frame(), panorama) > 2); // Camera yaw samples a different part of the supplied image.
        scene.time = 8;
        scene.camera.target = {20.001f, 3.3f, -7};
        const auto seam = frame();
        scene.camera.target.x = 19.999f;
        CHECK(difference(frame(), seam) < 1); // Mirrored wrap has no seam or mip-level stripe.
        scene.sky.nightBlend = 1;
        CHECK(difference(frame(), seam) > 10);
        scene.sky.nightBlend = 0;
        scene.time = 0;
        scene.camera.target = {20, 3.3f, -9};
        scene.sky.panorama = nullptr;
        CHECK(difference(frame(), panorama) > 10); // Clearing the borrowed bitmap restores the procedural sky.
        scene.sky.panorama = &skybox;
    }
}

void texturedSkyChecks(const game::GameAssets& assets, game::WorldScene& world, const Texture& skybox, Size size) {
    using namespace engine::math;
    RenderSettings settings;
    settings.retroSize = size;
    settings.shadowMapSize = 64;
    settings.worldReflectionMapSize = 32;
    settings.planarReflectionSize = 0;
    settings.psxDistanceFog = true;
    settings.psxFogStart = 2;
    settings.psxFogEnd = 4;
    SceneRenderer renderer(settings);
    Scene scene = world.build();
    CHECK(!scene.sky.panorama && scene.sky.hasTexturedClouds()); // The game replaces the bitmap with authored clouds.
    scene.objects.clear();
    scene.particles.clear(); // Isolate directional sky motion from the new world-space leaf layer.
    scene.camera.position = {0, 0, 0};
    scene.camera.target = {0, .2f, -1};
    scene.camera.fisheyeStrength = 0;
    for (auto id : {game::TextureId::Cloud1, game::TextureId::Cloud2, game::TextureId::Cloud3}) {
        const auto& texture = assets.texture(id);
        std::vector<unsigned char> pixels(texture.size().width * texture.size().height * 4);
        glBindTexture(GL_TEXTURE_2D, texture.id());
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        int transparent = 0, visible = 0, partial = 0;
        for (std::size_t index = 3; index < pixels.size(); index += 4) {
            transparent += pixels[index] == 0;
            visible += pixels[index] > 0;
            partial += pixels[index] > 0 && pixels[index] < 255;
        }
        CHECK(transparent > 100 && visible > 100 && partial > 100); // Preserve each PNG's real alpha channel.
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    const auto frame = [&] {
        return renderFrame(renderer, scene, size);
    };
    const auto mean = [](const auto& pixels, int channel) {
        double sum = 0;
        for (std::size_t index = channel; index < pixels.size(); index += 3) {
            sum += pixels[index];
        }
        return sum / (pixels.size() / 3);
    };
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        scene.sky.nightBlend = scene.time = 0;
        scene.camera.target = {0, .2f, -1};
        const auto day = frame();
        CHECK(mean(day, 2) > mean(day, 0) + 20);
        Quad exterior;
        exterior.model = translation({0, .2f, -1.5f});
        exterior.normal = {0, 0, -1};
        exterior.castsShadow = exterior.receivesShadow = false;
        exterior.oneSided = true;
        scene.objects = {exterior};
        CHECK(frame() == day);
        std::get<Quad>(scene.objects.front()).normal.z = 1;
        CHECK(difference(frame(), day) > .5);
        scene.objects.clear();
        const auto layers = scene.sky.texturedClouds;
        for (auto& layer : scene.sky.texturedClouds) {
            layer.opacity = 0;
        }
        const auto gradient = frame();
        int clouds = 0, uncovered = 0;
        for (std::size_t index = 0; index < day.size(); index += 3) {
            if (std::equal(day.begin() + index, day.begin() + index + 3, gradient.begin() + index)) {
                ++uncovered;
            } else {
                ++clouds;
            }
        }
        CHECK(clouds > 500 && uncovered > 500); // Transparent texels reveal the gradient around cloud silhouettes.
        scene.sky.texturedClouds = layers;
        scene.time = 20;
        const auto moving = frame();
        CHECK(difference(moving, day) > .2);
        CHECK(frame() == moving); // The same game time never advances the cloud scroll.
        ++scene.sky.layoutSeed;
        CHECK(difference(frame(), moving) > .2); // A different seed redistributes cloud positions and sizes.
        --scene.sky.layoutSeed;
        for (auto& layer : scene.sky.texturedClouds) {
            layer.curvature = layer.warpStrength = 0;
        }
        CHECK(difference(frame(), moving) > .1); // Curved projection and billowing affect the authored silhouettes.
        scene.sky.texturedClouds = layers;
        for (auto& layer : scene.sky.texturedClouds) {
            layer.scrollSpeed = 0;
        }
        const auto stillWind = frame();
        scene.time = 28;
        CHECK(difference(frame(), stillWind) > .05); // Deformation moves the clouds even without horizontal drift.
        scene.sky.texturedClouds = layers;
        scene.time = 20;
        scene.camera.position = {20, 3, -8};
        scene.camera.target = {20, 3.2f, -9};
        CHECK(difference(frame(), moving) < .1); // Cloud positions stay in the world as the camera moves.
        scene.camera.position = {0, 0, 0};
        scene.camera.target = {.001f, .2f, 1};
        const auto seam = frame();
        scene.camera.target.x = -.001f;
        CHECK(difference(frame(), seam) < 1); // Repeated angular bands join across the longitude wrap.
        scene.camera.target = {0, .2f, -1};
        scene.time = 0;
        scene.sky.nightBlend = .5f;
        const auto dusk = frame();
        CHECK(mean(dusk, 0) > mean(dusk, 1) + 25 && mean(dusk, 0) > mean(dusk, 2) + 8);
        scene.sky.nightBlend = .51f;
        const double duskChange = difference(frame(), dusk);
        CHECK(duskChange > .1 && duskChange < 3); // Continuous palette interpolation instead of five steps.
        scene.sky.nightBlend = 1;
        const auto night = frame();
        CHECK(mean(night, 0) + mean(night, 1) + mean(night, 2) < (mean(day, 0) + mean(day, 1) + mean(day, 2)) * .5);
        const auto starSettings = scene.sky.stars;
        for (auto& layer : scene.sky.texturedClouds) {
            layer.opacity = 0;
        }
        scene.sky.stars.density = 0;
        const auto darkSky = frame();
        scene.sky.stars = starSettings;
        const auto stars = frame();
        int starPixels = 0;
        for (std::size_t index = 0; index < stars.size(); index += 3) {
            starPixels += int(stars[index]) - darkSky[index] + int(stars[index + 1]) - darkSky[index + 1] +
                              int(stars[index + 2]) - darkSky[index + 2] >
                          20;
        }
        CHECK(starPixels > 20 && starPixels < size.width * size.height / 10); // Sparse, visible stars at night.
        CHECK(frame() == stars);
        scene.time = 2;
        CHECK(difference(frame(), stars) > .005); // Brightness twinkles while positions remain fixed.
        scene.sky.stars.twinkleStrength = 0;
        const auto steadyStars = frame();
        scene.time = 7;
        CHECK(frame() == steadyStars);
        scene.camera.position = {8, 4, 3};
        scene.camera.target = {8, 4.2f, 2};
        CHECK(difference(frame(), steadyStars) < .01); // Stars stay in the world when the camera translates.
        scene.camera.position = {0, 0, 0};
        scene.camera.target = {0, .2f, -1};
        ++scene.sky.layoutSeed;
        CHECK(difference(frame(), steadyStars) > .02);
        --scene.sky.layoutSeed;
        scene.sky.nightBlend = 0;
        const auto daytime = frame();
        scene.sky.stars.density = 0;
        CHECK(frame() == daytime); // Stars disappear in daylight.
        scene.sky.nightBlend = 1;
        scene.sky.stars = starSettings;
        scene.time = 0;
        scene.sky.texturedClouds = layers;
        scene.sky.stars.density = 0;
        const auto cloudyNight = frame();
        scene.sky.stars = starSettings;
        CHECK(difference(frame(), cloudyNight) < difference(stars, darkSky)); // Clouds occlude the star field.
        if (mode == RenderMode::Psx) {
            scene.camera.target = {0, 0, -1};
            for (float phase : {0.0f, .5f, 1.0f}) {
                scene.sky.nightBlend = phase;
                const auto horizon = frame();
                Quad distant;
                distant.model = multiply(translation({0, 0, -8}), scale({100, 100, 1}));
                distant.castsShadow = distant.receivesShadow = false;
                scene.objects = {distant};
                const auto fog = frame();
                const auto index = ((size.height / 2 - 2) * size.width + size.width / 2) * 3;
                CHECK(std::equal(horizon.begin() + index, horizon.begin() + index + 3, fog.begin() + index));
                scene.objects.clear(); // Day, rose dusk and night fog meet their corresponding sky horizons.
            }
        }
        scene.camera.position = {0, 0, 1.5f}; // Keep the pane nearer than the fog start.
        scene.camera.target = {0, 0, 0};
        scene.sky.nightBlend = .5f;
        Quad window;
        window.model = scale({4, 5, 1});
        window.normal = {0, 0, 1};
        window.texture = &assets.texture(game::TextureId::Skyscraper);
        window.materialTextures = assets.materialTextures(game::TextureId::Skyscraper);
        window.buildingSurface = true;
        window.castsShadow = false;
        scene.objects = {window};
        const auto reflected = frame();
        scene.sky.panorama = &skybox;
        CHECK(frame() == reflected); // Authored clouds take precedence over an older bitmap in glass too.
        scene.sky.panorama = nullptr;
        scene.objects.clear();
        scene.camera.position = {0, 0, 0};
    }
}
} // namespace graphics_test
