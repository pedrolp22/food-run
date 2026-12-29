#include "engine/math/TrackCurve.h"
#include <algorithm>
#include <stdexcept>

namespace engine::math {
TrackCurve::TrackCurve(TrackCurveSettings settings) : settings_(settings) {
    if (settings.rampDistance <= 0 || settings.farZ >= settings.anchorZ) {
        throw std::invalid_argument("Invalid track curve range");
    }
}

float TrackCurve::ease(float z) const {
    return smoothstep(0, settings_.rampDistance, settings_.anchorZ - z);
}

float TrackCurve::drop(float z) const {
    const float anchorZ = settings_.anchorZ;
    const float dz = anchorZ - z;
    if (dz <= 0.0f) {
        return 0.0f;
    }
    return settings_.curvature * dz * dz * ease(z);
}

float TrackCurve::offset(float z) const {
    const float anchorZ = settings_.anchorZ;
    const float dz = anchorZ - z;
    if (dz <= 0.0f) {
        return 0.0f;
    }
    const float dzToFar = std::max(dz, anchorZ - settings_.farZ);
    const float arc = (dz / dzToFar) * (dz / dzToFar);
    return settings_.lateralSway * arc * ease(z);
}

Vec3 TrackCurve::normal(float z, float length) const {
    if (length <= 0) {
        throw std::invalid_argument("Invalid track segment length");
    }
    return normalize({0.0f, 1.0f, (drop(z + length * 0.5f) - drop(z - length * 0.5f)) / length});
}

void TrackCurve::bendSegment(Mat4& model, float z, float length, int axis) const {
    if (length <= 0) {
        throw std::invalid_argument("Invalid track segment length");
    }
    if (axis != 1 && axis != 2) {
        throw std::invalid_argument("Track axis must be Y or Z");
    }
    const float nearZ = z + length * 0.5f;
    const float farZ = z - length * 0.5f;
    // Adjacent segments share endpoints, so receivers have no steps or shadow seams.
    const float nearX = offset(nearZ), farX = offset(farZ);
    const float nearDrop = drop(nearZ), farDrop = drop(farZ);
    model.values[axis * 4] = nearX - farX;
    model.values[axis * 4 + 1] = farDrop - nearDrop;
    model.values[12] += (nearX + farX) * .5f - offset(z);
    model.values[13] += drop(z) - (nearDrop + farDrop) * .5f;
}
} // namespace engine::math
