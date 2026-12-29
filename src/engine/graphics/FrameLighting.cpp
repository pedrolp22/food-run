#include "FrameLighting.h"
#include "SceneVisibility.h"
#include <algorithm>
#include <cmath>

namespace engine::graphics::detail {
using namespace math;
namespace {
float linearChannel(float value) {
    value = std::isfinite(value) ? std::max(value, 0.0f) : 0;
    return value <= .04045f ? value / 12.92f : std::pow((value + .055f) / 1.055f, 2.4f);
}
Color linearColor(Color color) {
    return {linearChannel(color.r), linearChannel(color.g), linearChannel(color.b)};
}
} // namespace
void PointLighting::selectVisible(const PointLighting& world, const SceneVisibility& visibility) {
    count = 0;
    for (int light = 0; light < world.count; ++light) {
        const auto* position = world.positions.data() + light * 4;
        const float radius = position[3];
        if (visibility.visible({{position[0], position[1], position[2]}, {radius, radius, radius}})) {
            std::copy_n(position, 4, positions.data() + count * 4);
            std::copy_n(world.radiance.data() + light * 3, 3, radiance.data() + count * 3);
            ++count;
        }
    }
}
void FrameLighting::prepare(const Scene& scene, const RenderSettings& settings) {
    sunDirection = normalize(scene.light.direction);
    sunRadiance = linearColor(scene.sky.sunColor);
    palette = scene.sky.palette();
    texturedClouds = scene.sky.hasTexturedClouds();
    panoramaNight = std::floor(std::clamp(scene.sky.nightBlend, 0.0f, 1.0f) * 4 + .5f) / 4;
    const auto tint = [night = panoramaNight](Color day, Color dark) {
        return Color{day.r * (1 - night) + dark.r * night, day.g * (1 - night) + dark.g * night,
                     day.b * (1 - night) + dark.b * night};
    };
    const auto sky = texturedClouds ? palette.top : tint(scene.sky.top, {.045f, .055f, .14f});
    hazeColor = texturedClouds ? palette.horizon : tint(scene.sky.bottom, {.38f, .31f, .40f});
    fogColor = settings.psxFogFollowsSky ? hazeColor : tint(settings.psxFogColor, settings.psxNightFogColor);
    skyRadiance = linearColor(sky);
    horizonRadiance = linearColor(hazeColor);
    points.count = 0;
    for (const auto& light : scene.pointLights) {
        if (!std::isfinite(light.position.x) || !std::isfinite(light.position.y) || !std::isfinite(light.position.z) ||
            !std::isfinite(light.radius) || light.radius <= 0 || !std::isfinite(light.intensity) ||
            light.intensity <= 0 || !std::isfinite(light.color.r) || !std::isfinite(light.color.g) ||
            !std::isfinite(light.color.b)) {
            continue;
        }
        const int index = points.count;
        points.positions[index * 4] = light.position.x;
        points.positions[index * 4 + 1] = light.position.y;
        points.positions[index * 4 + 2] = light.position.z;
        points.positions[index * 4 + 3] = std::clamp(light.radius, .01f, 200.0f);
        const float intensity = std::min(light.intensity, 64.0f);
        points.radiance[index * 3] = linearChannel(std::clamp(light.color.r, 0.0f, 1.0f)) * intensity;
        points.radiance[index * 3 + 1] = linearChannel(std::clamp(light.color.g, 0.0f, 1.0f)) * intensity;
        points.radiance[index * 3 + 2] = linearChannel(std::clamp(light.color.b, 0.0f, 1.0f)) * intensity;
        if (++points.count == static_cast<int>(kMaxPointLights)) {
            break;
        }
    }
}
} // namespace engine::graphics::detail
