#pragma once

#include "engine/graphics/RenderMode.h"
#include "engine/graphics/RenderSettings.h"
#include "engine/graphics/Scene.h"
#include <array>
#include <memory>
#include <optional>
#include <span>

namespace engine::graphics {
class RenderTarget;
namespace detail {
class RenderState;
inline bool reflectsWorld(const Quad& surface) {
    return surface.texture && surface.opacity > 0 && surface.windowMaterial.worldReflections &&
           (surface.skyscraperWindows || (surface.buildingSurface && surface.materialTextures.glass));
}
struct ScreenBounds {
    float left = 1, bottom = 1, right = -1, top = -1;
};
struct ReflectionFrame {
    math::Mat4 viewProjection;
    Size size;
    RenderMode mode;
    Size drawable;
};
struct PlanarReflectionView {
    Camera camera;
    math::Mat4 viewProjection;
    Size size;
    ScreenBounds skyBounds;
    float aspect = 1;
    std::array<float, 4> clipPlane{};
    RenderTarget* target = nullptr; // Owned by the pass; valid until the next update.
};
struct PlanarReflectionImage {
    unsigned int texture = 0;
    math::Mat4 viewProjection;
    math::Vec2 textureScale = {1, 1};
    float maxLod = 0;
};
struct PlanarReflectionBinding {
    PlanarReflectionImage image;
    std::optional<PlanarReflectionImage> previous;
    float transition = 1;
    float strength = 0;
};

// Owns facade grouping, visibility, refresh policy and persistent GPU targets.
// The caller draws returned views and generates their mipmaps. This component
// does not depend on SceneRenderer, programs, game layout or draw handlers.
class PlanarReflectionPass {
  public:
    explicit PlanarReflectionPass(const RenderSettings& settings);
    ~PlanarReflectionPass();
    PlanarReflectionPass(const PlanarReflectionPass&) = delete;
    PlanarReflectionPass& operator=(const PlanarReflectionPass&) = delete;
    void setSettings(const RenderSettings& settings);
    std::span<const PlanarReflectionView> update(const Scene& scene, const ReflectionFrame& frame, RenderState& state);
    std::optional<PlanarReflectionBinding> binding(const Quad& surface, math::Vec3 cameraPosition) const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace detail
} // namespace engine::graphics
