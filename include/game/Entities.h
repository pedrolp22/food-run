#pragma once

#include "game/GameConfig.h"

namespace game {
enum class EntityType { Obstacle, SlowCollectible, ScoreCollectible };
enum class GameOverReason { None, Obstacle, UnhealthyFood };
struct Entity {
    EntityType type = EntityType::Obstacle;
    int lane = GameConfig::kCenterLane;
    float z = 0;
    float spawnTime = 0;
    int textureIndex = 0;
};
struct CollectEffect {
    Entity item{EntityType::ScoreCollectible};
    float time = 0;
    float age = 0; // The burst can finish while the world is frozen.
    int lostHeart = -1; // HUD slot removed by this pickup.
};
} // namespace game
