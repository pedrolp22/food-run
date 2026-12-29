#include "WorldChecks.h"
#include "game/GameConfig.h"
#include <cmath>
#include <limits>

namespace graphics_test {
using namespace engine::graphics;

void collectibleChecks(const game::GameAssets& assets, game::WorldScene& world, SceneRenderer& renderer, Size size) {
    using namespace engine::math;
    const auto spriteAt = [&](float time, const game::Entity& entity, float remainder = 0.f) {
        const auto& scene =
            world.build({.time = time, .entities = {&entity, 1}, .movementRemainder = remainder, .playerSpeed = 10});
        for (const auto& object : scene.objects) {
            if (const auto* sprite = std::get_if<Sprite>(&object)) {
                return *sprite;
            }
        }
        throw std::runtime_error("Missing collectible sprite");
    };
    game::Entity entity{game::EntityType::ScoreCollectible, 1, 0, 0, 0};
    CHECK(near(spriteAt(0, entity, .005f).model.values[14], entity.z + .05f));
    for (auto type : {game::EntityType::ScoreCollectible, game::EntityType::SlowCollectible}) {
        entity.type = type;
        for (int index = 0; index < 3; ++index) {
            entity.textureIndex = index;
            const auto sprite = spriteAt(0, entity);
            CHECK(sprite.texture == &assets.collectible(entity).texture);
            CHECK(sprite.profile == &assets.collectible(entity).mesh && sprite.profile->count() > 12);
            CHECK(sprite.ripple.shape == &assets.collectible(entity).outline);
            CHECK(sprite.ripple.shape->distanceField().id() != 0);
            CHECK(type == game::EntityType::ScoreCollectible ? sprite.rippleColor.g > sprite.rippleColor.r
                                                             : sprite.rippleColor.r > sprite.rippleColor.g);
            const auto alpha = sprite.texture->alphaMask();
            CHECK(alpha.size() ==
                  static_cast<std::size_t>(sprite.texture->size().width) * sprite.texture->size().height);
        }
    }
    float previousAngle = 0;
    for (int frame = 0; frame <= 100; ++frame) {
        const float time = GameConfig::kCollectibleSpinPeriod - .05f + frame * .001f;
        const auto sprite = spriteAt(time, entity);
        const auto normal = transformNormal(sprite.model, {1, 0, 0});
        const float angle = std::atan2(-normal.z, normal.x);
        if (frame) {
            CHECK(near(std::remainder(angle - previousAngle, 2 * kPi),
                       2 * kPi * .001f / GameConfig::kCollectibleSpinPeriod));
        }
        previousAngle = angle;
        entity.spawnTime = time - .1f;
        CHECK(spriteAt(time, entity).model.values == sprite.model.values);
    }

    entity.type = game::EntityType::SlowCollectible;
    entity.textureIndex = 1; // Burger, with transparent padding and a nonrectangular silhouette.
    Sprite item = spriteAt(0, entity);
    item.ripple.shape = nullptr; // Test the solid profile independently of its animated outer ripple.
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {0, 0, 0};
    scene.sky.top = scene.sky.bottom = {0.2f, 0.3f, 0.4f};
    scene.sky.cloudCoverage = 0; // Keep the comparison background uniform.
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        scene.objects.clear();
        renderer.render(scene, size);
        const auto background = capture(size);
        for (float angle : {0.0f, kPi * .25f, kPi * .5f, kPi, kPi * 1.5f}) {
            item.model = multiply(rotateY(angle),
                                  scale({1.5f, 1.5f / item.texture->aspect(), 1.5f * GameConfig::kCollectibleDepth}));
            scene.objects = {item};
            renderer.render(scene, size);
            const auto pixels = capture(size);
            std::size_t visible = 0;
            for (std::size_t i = 0; i < pixels.size(); i += 3) {
                if (std::abs(int(pixels[i]) - background[i]) + std::abs(int(pixels[i + 1]) - background[i + 1]) +
                        std::abs(int(pixels[i + 2]) - background[i + 2]) >
                    40) {
                    ++visible;
                }
            }
            CHECK(visible > 250); // Real side walls must remain visible at both edge-on angles.
            checkState();
            if (angle == 0) {
                scene.time += 1;
                renderer.render(scene, size);
                const auto laterPixels = capture(size);
                CHECK(laterPixels == pixels); // Steady solid shading includes partially covered edge pixels.
            }
        }
    }
    item.model = scale({1.5f, 1.5f / item.texture->aspect(), 1.5f * GameConfig::kCollectibleDepth});
    item.spawnTime = 0;
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        scene.time = .3f;
        scene.objects.clear();
        renderer.render(scene, size);
        const auto background = capture(size);
        item.ripple.shape = nullptr;
        scene.objects = {item};
        renderer.render(scene, size);
        const auto body = capture(size);
        item.ripple.shape = &assets.collectible(entity).outline;
        item.rippleColor = {.04f, .85f, .3f};
        scene.objects = {item};
        renderer.render(scene, size);
        const auto green = capture(size);
        std::size_t outside = 0;
        for (std::size_t i = 0; i < green.size(); i += 3) {
            if (body[i] == background[i] && body[i + 1] == background[i + 1] && body[i + 2] == background[i + 2] &&
                green[i + 1] > body[i + 1] + 10 && green[i + 1] - body[i + 1] > 2 * (green[i] - body[i])) {
                ++outside;
            }
        }
        CHECK(outside > 250); // Color extends outside the silhouette, including beyond the original image bounds.
        const auto center = (size.height / 2 * size.width + size.width / 2) * 3;
        CHECK(green[center] == body[center] && green[center + 1] == body[center + 1]);
        scene.time += .3f;
        renderer.render(scene, size);
        CHECK(capture(size) != green);
        // A foreground object must occlude both the collectible and all of its ripple.
        Quad blocker;
        blocker.model = multiply(translation({0, 0, 1}), scale({4, 4, 1}));
        blocker.normal = {0, 0, 1};
        blocker.receivesShadow = blocker.castsShadow = false;
        scene.objects = {blocker};
        renderer.render(scene, size);
        const auto hidden = capture(size);
        scene.objects.emplace_back(item);
        renderer.render(scene, size);
        CHECK(capture(size) == hidden);
        checkState();
    }
    renderer.setMode(RenderMode::Normal);
}
void spriteDitherChecks(const game::GameAssets& assets, Size size) {
    using namespace engine::math;
    RenderSettings settings;
    settings.retroSize = {120, 160};
    settings.shadowMapSize = 64;
    settings.worldReflectionMapSize = 0;
    settings.retroDitherStrength = 0;
    SceneRenderer clean(settings);
    settings.retroDitherStrength = 1;
    SceneRenderer dithered(settings);
    clean.setMode(RenderMode::Psx);
    dithered.setMode(RenderMode::Psx);

    std::array<float, 128> ramp;
    for (std::size_t index = 0; index < ramp.size(); ++index) {
        ramp[index] = (40.0f + index) / 255;
    }
    Texture gradient = Texture::fromRedChannel({128, 1}, ramp);
    Quad backdrop;
    backdrop.texture = &gradient;
    backdrop.model = multiply(translation({0, 0, -1}), scale({5, 8, 1}));
    backdrop.color = {1, 1, 1};
    backdrop.castsShadow = backdrop.receivesShadow = false;
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {0, 0, 0};
    scene.light.ambient = 1;
    scene.time = .3f;
    const auto frame = [&](SceneRenderer& renderer) {
        return renderFrame(renderer, scene, size);
    };
    game::Entity entity;
    entity.type = game::EntityType::SlowCollectible;
    entity.textureIndex = 1;
    Sprite item;
    item.texture = &gradient;
    item.outlinePixels = 0;
    item.model = scale({1.5f, 1.5f, .12f});
    Quad foreground = backdrop;
    foreground.model = multiply(translation({0, 0, .4f}), scale({.4f, 2, 1}));
    for (float lens : {0.0f, .15f}) {
        scene.camera.fisheyeStrength = lens;
        scene.objects = {backdrop};
        scene.effects.clear();
        const auto world = frame(clean);
        for (int kind = 0; kind < 3; ++kind) {
            item.profile = kind ? &assets.collectible(entity).mesh : nullptr;
            item.texture = kind == 2 ? &assets.collectible(entity).texture : &gradient;
            item.ripple.shape = kind == 2 ? &assets.collectible(entity).outline : nullptr;
            scene.objects = {backdrop, item};
            scene.effects.clear();
            if (kind == 2) {
                SpriteBurst burst;
                burst.model = item.model;
                burst.shape = item.ripple.shape;
                burst.color = {.1f, .8f, .3f};
                burst.progress = .2f;
                scene.effects = {burst};
            }
            const auto sprite = frame(clean);
            const auto actual = frame(dithered);
            std::size_t spritePixels = 0, worldDitherPixels = 0;
            for (std::size_t index = 0; index < actual.size(); index += 3) {
                const bool changed =
                    !std::equal(sprite.begin() + index, sprite.begin() + index + 3, world.begin() + index);
                const bool equal =
                    std::equal(sprite.begin() + index, sprite.begin() + index + 3, actual.begin() + index);
                if (changed) {
                    CHECK(equal); // Sprite artwork, silhouettes and glow never acquire the scene's pattern.
                    ++spritePixels;
                } else if (!equal) {
                    ++worldDitherPixels;
                }
            }
            CHECK(spritePixels > 100 && worldDitherPixels > 100); // The visible 3D ramp still dithers.
            scene.objects = {backdrop, item, foreground};
            const auto occluded = frame(dithered);
            scene.objects = {backdrop, foreground, item};
            CHECK(frame(dithered) == occluded); // Depth determines the exemption, regardless of submission order.
        }
    }
}

void collectionBurstChecks(game::WorldScene& world, SceneRenderer& renderer, Size size) {
    SpriteBurst preview;
    for (auto type : {game::EntityType::ScoreCollectible, game::EntityType::SlowCollectible}) {
        for (int index = 0; index < 3; ++index) {
            const game::Entity item{type, 1, 2.1f, .7f, index};
            constexpr float pickupTime = 4.99f;
            const auto before = world.build({.time = pickupTime, .entities = {&item, 1}});
            const auto sprite = std::get<Sprite>(before.objects.back());
            game::CollectEffect event{item, pickupTime};
            const auto& immediate = world.build({.time = pickupTime, .effects = {&event, 1}});
            CHECK(immediate.effects.size() == 1);
            const auto burst = std::get<SpriteBurst>(immediate.effects.front());
            CHECK(burst.model.values == sprite.model.values); // Same position, height, bob, aspect and rotation.
            CHECK(burst.shape == sprite.ripple.shape && burst.progress == 0);
            CHECK(burst.color.r == sprite.rippleColor.r && burst.color.g == sprite.rippleColor.g);
            CHECK(near(burst.initialPhase,
                       std::fmod(pickupTime - item.spawnTime, sprite.ripple.period) / sprite.ripple.period));
            const auto& middle =
                world.build({.time = pickupTime + GameConfig::kCollectBurstDuration * .5f, .effects = {&event, 1}});
            CHECK(near(std::get<SpriteBurst>(middle.effects.front()).progress, .5f));
            CHECK(std::get<SpriteBurst>(middle.effects.front()).model.values == burst.model.values);
            // Frozen world time after game over still interpolates feedback between simulation steps.
            event.age = GameConfig::kCollectBurstDuration * .5f;
            const auto& frozen = world.build({.time = pickupTime, .effects = {&event, 1}, .effectRemainder = .004f});
            CHECK(near(std::get<SpriteBurst>(frozen.effects.front()).progress,
                       .5f + .004f / GameConfig::kCollectBurstDuration));
            CHECK(std::get<SpriteBurst>(frozen.effects.front()).model.values == burst.model.values);
            event.age = GameConfig::kCollectBurstDuration;
            CHECK(world.build({.time = pickupTime, .effects = {&event, 1}}).effects.empty());
            event.age = 0;
            CHECK(world.build({.time = pickupTime - .01f, .effects = {&event, 1}}).effects.empty());
            preview = burst;
        }
    }
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {0, 0, 0};
    scene.sky.top = scene.sky.bottom = {.03f, .03f, .03f};
    preview.model = engine::math::multiply(engine::math::rotateY(.4f), engine::math::scale({1.5f, 1.5f, .075f}));
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        scene.effects.clear();
        renderer.render(scene, size);
        const auto background = capture(size);
        double previousEnergy = 1e30;
        for (float progress : {0.0f, .3f, .7f, 1.0f}) {
            preview.progress = progress;
            scene.effects = {preview};
            renderer.render(scene, size);
            const auto pixels = capture(size);
            double energy = 0;
            for (std::size_t i = 0; i < pixels.size(); ++i) {
                energy += std::max(int(pixels[i]) - background[i], 0);
            }
            CHECK(energy < previousEnergy); // Immediate peak, followed by a short fade.
            if (progress == 0) {
                CHECK(energy > 10000);
            }
            if (progress == 1) {
                CHECK(pixels == background);
            }
            previousEnergy = energy;
            checkState();
        }
    }
    renderer.setMode(RenderMode::Normal);
}
} // namespace graphics_test
