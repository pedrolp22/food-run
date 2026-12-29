#include "game/GameState.h"
#include <algorithm>
#include <cmath>

namespace game {
using namespace GameConfig;

float laneToX(int lane) {
    return kLanePositions[std::clamp(lane, 0, kLaneCount - 1)];
}

void resolveCollisions(GameState& state) {
    std::erase_if(state.entities, [&](const Entity& entity) {
        const bool touching = std::abs(entity.z - kPlayerZ) <= kCollisionZRange &&
                              std::abs(laneToX(entity.lane) - state.playerX) <= kCollisionXRange;
        if (!touching)
            return false;

        if (entity.type == EntityType::Obstacle) {
            state.gameOverReason = GameOverReason::Obstacle;
            return false; // Keep the obstacle in the final frame.
        }

        const bool healthy = entity.type == EntityType::ScoreCollectible;
        if (healthy) {
            state.addScore(100);
            ++state.healthyFoods;
        }
        const int previousHealth = state.health;
        state.health = std::clamp(state.health + (healthy ? 1 : -1), 0, kMaxHealth);
        state.speed = std::clamp(state.speed + (healthy ? 1.8f : -1.8f), kMinSpeed, kMaxSpeed);
        if (state.health == 0)
            state.gameOverReason = GameOverReason::UnhealthyFood;
        state.collectEffects.push_back(
            {.item = entity, .time = state.time, .lostHeart = state.health < previousHealth ? state.health : -1});
        return true;
    });
}
} // namespace game
