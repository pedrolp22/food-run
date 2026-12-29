#pragma once

#include "game/DayNightCycle.h"
#include "game/Entities.h"
#include "game/GameConfig.h"
#include <vector>

namespace game {
struct GameState {
    GameOverReason gameOverReason = GameOverReason::None;
    int targetLane = GameConfig::kCenterLane;
    float playerX = GameConfig::kLanePositions[GameConfig::kCenterLane];
    float speed = GameConfig::kInitialSpeed;
    float roadScroll = 0;
    float time = 0;
    int score = 0;
    int healthyFoods = 0;
    int health = GameConfig::kMaxHealth;
    DayNightCycle dayNight;
    std::vector<Entity> entities;
    std::vector<CollectEffect> collectEffects;
    float scoreMilestoneTime = -1;

    void addScore(int points) {
        const int previousMilestone = score / GameConfig::kScoreMilestoneInterval;
        score += points;
        if (score / GameConfig::kScoreMilestoneInterval > previousMilestone)
            scoreMilestoneTime = time;
    }

    bool gameOver() const { return gameOverReason != GameOverReason::None; }
};
float laneToX(int lane);
// Deterministic domain operation, independent of rendering, input and wall-clock time.
void resolveCollisions(GameState& state);
// Transient feedback keeps advancing when gameplay is frozen.
void updateCollectEffects(GameState& state, float deltaTime);
} // namespace game
