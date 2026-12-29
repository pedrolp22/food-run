#pragma once

#include "engine/graphics/RenderSettings.h"
#include "engine/graphics/Scene.h"
#include <array>

namespace engine::graphics::detail {
class SceneVisibility;

struct PointLighting {
    std::array<float, kMaxPointLights * 4> positions{};
    std::array<float, kMaxPointLights * 3> radiance{};
    int count = 0;
    void selectVisible(const PointLighting& world, const SceneVisibility& visibility);
};

// Per-frame, view-independent lighting. All color conversions and validation
// happen once. Mirrored views select lights from the prepared list.
struct FrameLighting {
    math::Vec3 sunDirection;
    Color skyRadiance;
    Color horizonRadiance;
    Color sunRadiance;
    SkyPalette palette;
    Color hazeColor;
    Color fogColor;
    float panoramaNight;
    bool texturedClouds;
    PointLighting points;
    void prepare(const Scene& scene, const RenderSettings& settings);
};
} // namespace engine::graphics::detail
