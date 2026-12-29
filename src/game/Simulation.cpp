#include "game/Simulation.h"
#include <algorithm>
#include <cmath>

namespace game {
using namespace GameConfig;
Simulation::Simulation(std::uint32_t seed) : randomEngine_(seed) {}
void Simulation::reset() {
    state_ = GameState{};
    spawnTimer_ = 1;
    scoreAccumulator_ = 0;
}
void Simulation::moveLane(int direction) {
    if (!state_.gameOver()) {
        state_.targetLane = std::clamp(state_.targetLane + std::clamp(direction, -1, 1), 0, kLaneCount - 1);
    }
}
void Simulation::update(float deltaTime) {
    if (deltaTime <= 0 || !std::isfinite(deltaTime)) {
        return;
    }
    // Advance old bursts before detecting pickups, so new feedback starts at full brightness.
    updateCollectEffects(state_, deltaTime);
    if (state_.gameOver()) {
        return;
    }

    state_.time += deltaTime;

    updatePlayer(deltaTime);
    updateWorld(deltaTime);
    resolveCollisions(state_);

    scoreAccumulator_ += state_.speed * deltaTime * 3.0f;
    const int distancePoints = static_cast<int>(scoreAccumulator_);
    if (distancePoints > 0) {
        state_.addScore(distancePoints);
        scoreAccumulator_ -= static_cast<float>(distancePoints);
    }
    state_.dayNight.update(state_.score, deltaTime);
}

void updateCollectEffects(GameState& state, float deltaTime) {
    if (deltaTime <= 0 || !std::isfinite(deltaTime)) {
        return;
    }
    for (auto& effect : state.collectEffects) {
        effect.age += deltaTime;
    }
    std::erase_if(state.collectEffects,
                  [](const CollectEffect& effect) { return effect.age >= kCollectBurstDuration; });
}

void Simulation::updatePlayer(float deltaTime) {
    const float targetX = laneToX(state_.targetLane);
    const float blend = std::min(1.0f, kLaneChangeSpeed * deltaTime);
    state_.playerX += (targetX - state_.playerX) * blend;
}

void Simulation::updateWorld(float deltaTime) {
    const float distance = state_.speed * deltaTime;
    state_.roadScroll += distance;

    spawnTimer_ -= deltaTime;
    if (spawnTimer_ <= 0.0f) {
        spawnEntity();
        spawnTimer_ = std::uniform_real_distribution<float>(.55f, 1.15f)(randomEngine_);
    }
    for (auto& entity : state_.entities)
        entity.z += distance;
    std::erase_if(state_.entities, [](const Entity& entity) { return entity.z > kDespawnZ; });
}

void Simulation::spawnEntity() {
    const float roll = std::uniform_real_distribution<float>(0, 1)(randomEngine_);
    const EntityType type = roll > .78f   ? EntityType::ScoreCollectible
                            : roll > .56f ? EntityType::SlowCollectible
                                          : EntityType::Obstacle;
    const int lane = std::uniform_int_distribution<int>(0, kLaneCount - 1)(randomEngine_);
    const int variant = std::uniform_int_distribution<int>(0, type == EntityType::Obstacle ? 1 : 2)(randomEngine_);
    state_.entities.push_back({type, lane, kSpawnZ, state_.time, variant});
}
} // namespace game
