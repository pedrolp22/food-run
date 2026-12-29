#include "game/GameConfig.h"
#include "game/GameState.h"
#include "game/WorldScene.h"
#include <algorithm>
#include <cmath>

namespace game {
using namespace engine::math;
using namespace engine::graphics;
using namespace GameConfig;

void WorldScene::addEntities(std::span<const Entity> entities, float travel) {
    // Draw solid obstacles before transparent cutouts.
    for (const auto& entity : entities) {
        if (entity.type != EntityType::Obstacle)
            continue;
        const bool cone = entity.textureIndex % 2 == 0;
        const auto& model = assets_.model(cone ? ModelId::Cone : ModelId::Barrier);
        const float z = entity.z + travel;
        const Vec3 position{laneToX(entity.lane) + track_.offset(z), -track_.drop(z), z};
        const auto size = cone ? Vec3{1, 1, 1} : Vec3{.75f * .9f, .9f, .9f};
        scene_.objects.emplace_back(ModelInstance{multiply(translation(position), scale(size)), &model, true});
    }
    for (const auto& entity : entities) {
        if (entity.type != EntityType::Obstacle) {
            auto visual = entity;
            visual.z += travel;
            scene_.objects.emplace_back(makeCollectibleSprite(visual, scene_.time));
        }
    }
}

Sprite WorldScene::makeCollectibleSprite(const Entity& entity, float animationTime) const {
    const auto [texture, mesh, outline] = assets_.collectible(entity);
    const float aspect = texture.aspect();
    constexpr float size = 1.5f;
    const Color edgeColor =
        entity.type == EntityType::SlowCollectible ? Color{.9f, .15f, .15f} : Color{.04f, .85f, .30f};
    const float width = size * std::min(aspect, 1.f);
    const float height = size / std::max(aspect, 1.f);
    // Use a shared, constant-speed turn; spawn times must not stagger identical items' rotation.
    const float turn = 2 * kPi * std::fmod(animationTime, kCollectibleSpinPeriod) / kCollectibleSpinPeriod;
    const float bob = 2 * kPi * std::fmod(animationTime, kCollectibleBobPeriod) / kCollectibleBobPeriod;
    const float bobY = .82f - track_.drop(entity.z) + std::sin(bob) * kCollectibleBobHeight;
    const Mat4 model = multiply(translation({laneToX(entity.lane) + track_.offset(entity.z), bobY, entity.z}),
                                multiply(rotateY(turn), scale({width, height, size * kCollectibleDepth})));
    Sprite sprite{model, &texture, edgeColor, entity.spawnTime, width / height};
    sprite.profile = &mesh;
    sprite.outlinePixels = kCollectibleOutlinePixels;
    sprite.ripple = {&outline, kCollectibleRipplePeriod, kCollectibleRippleWidthPixels, kCollectibleRippleOpacity};
    return sprite;
}

void WorldScene::addEffect(const CollectEffect& effect, float effectRemainder) {
    if (effect.item.type == EntityType::Obstacle || scene_.time < effect.time) {
        return;
    }
    // World time covers timestamp-only callers. Explicit age also advances after game over;
    // the fractional timestep keeps the burst smooth between simulation updates.
    const float age = std::max(scene_.time - effect.time, effect.age + std::max(effectRemainder, 0.0f));
    if (age >= kCollectBurstDuration) {
        return;
    }
    const auto sprite = makeCollectibleSprite(effect.item, effect.time);
    SpriteBurst burst;
    burst.model = sprite.model;
    burst.shape = sprite.ripple.shape;
    burst.color = sprite.rippleColor;
    burst.progress = age / kCollectBurstDuration;
    burst.initialPhase = std::fmod(std::max(effect.time - effect.item.spawnTime, 0.0f), kCollectibleRipplePeriod) /
                         kCollectibleRipplePeriod;
    burst.widthPixels = kCollectBurstWidthPixels;
    burst.opacity = kCollectBurstOpacity;
    scene_.effects.emplace_back(burst);
}

} // namespace game
