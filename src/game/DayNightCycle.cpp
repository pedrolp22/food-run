#include "game/DayNightCycle.h"
#include "engine/math/Math.h"
#include <algorithm>
#include <cmath>

namespace game {
using namespace GameConfig;
static_assert(kDayNightScoreInterval > 0);
static_assert(kDayNightTransitionSeconds > kDuskHoldSeconds && kDuskHoldSeconds >= 0);
void DayNightCycle::update(int score, float deltaTime) {
    if (!std::isfinite(deltaTime) || deltaTime <= 0) {
        return;
    }
    const int milestone = std::max(score, 0) / kDayNightScoreInterval;
    if (milestone != milestone_) {
        from_ = nightBlend();
        milestone_ = milestone;
        target_ = milestone % 2 ? 1.0f : 0.0f;
        elapsed_ = from_ == target_ ? kDayNightTransitionSeconds : 0;
    } else {
        elapsed_ = std::min(elapsed_ + deltaTime, kDayNightTransitionSeconds);
    }
}
float DayNightCycle::nightBlend(float timeAhead) const {
    const float ahead = std::isfinite(timeAhead) ? std::max(timeAhead, 0.0f) : 0;
    const float elapsed = std::min(elapsed_ + ahead, kDayNightTransitionSeconds);
    if (elapsed >= kDayNightTransitionSeconds) {
        return target_;
    }
    constexpr float travel = (kDayNightTransitionSeconds - kDuskHoldSeconds) * .5f;
    if (elapsed < travel) {
        return std::lerp(from_, .5f, engine::math::smoothstep(0, travel, elapsed));
    }
    if (elapsed <= travel + kDuskHoldSeconds) {
        return .5f;
    }
    return std::lerp(.5f, target_,
                     engine::math::smoothstep(travel + kDuskHoldSeconds, kDayNightTransitionSeconds, elapsed));
}
} // namespace game
