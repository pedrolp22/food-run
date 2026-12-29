#include "PlanarReflectionPass.h"
#include "RenderState.h"
#include "engine/graphics/RenderTarget.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <vector>

namespace engine::graphics::detail {
using namespace math;
namespace {
Vec3 mirrorPoint(Vec3 point, Vec3 normal, float planeOffset) {
    const float distance = 2 * (dot(normal, point) - planeOffset);
    return {point.x - normal.x * distance, point.y - normal.y * distance, point.z - normal.z * distance};
}
std::optional<ScreenBounds> facadeBounds(const Quad& surface, const Mat4& viewProjection) {
    const auto& m = multiply(viewProjection, surface.model).values;
    using ClipPoint = std::array<float, 4>;
    constexpr std::array<Vec2, 4> rectangle = {Vec2{-.5f, -.5f}, {.5f, -.5f}, {.5f, .5f}, {-.5f, .5f}};
    std::array<ClipPoint, rectangle.size()> corners{};
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const auto [x, y] = rectangle[i];
        corners[i] = {m[0] * x + m[4] * y + m[12], m[1] * x + m[5] * y + m[13], m[2] * x + m[6] * y + m[14],
                      m[3] * x + m[7] * y + m[15]};
    }
    // Reject the rectangle only if every corner is outside one frustum plane.
    for (int axis = 0; axis < 3; ++axis) {
        for (float sign : {-1.0f, 1.0f}) {
            if (std::all_of(corners.begin(), corners.end(),
                            [&](const auto& corner) { return corner[3] + sign * corner[axis] < 0; })) {
                return {};
            }
        }
    }
    ScreenBounds bounds;
    const auto include = [&](const ClipPoint& point) {
        if (point[3] <= 0)
            return;
        bounds.left = std::min(bounds.left, point[0] / point[3]);
        bounds.right = std::max(bounds.right, point[0] / point[3]);
        bounds.bottom = std::min(bounds.bottom, point[1] / point[3]);
        bounds.top = std::max(bounds.top, point[1] / point[3]);
    };
    // Clip before dividing by W. A pane crossing the near plane often
    // occupies only a sliver of the screen.
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const auto& a = corners[i];
        const auto& b = corners[(i + 1) % corners.size()];
        const float nearA = a[2] + a[3], nearB = b[2] + b[3];
        if (nearA >= 0)
            include(a);
        if ((nearA < 0) != (nearB < 0)) {
            ClipPoint point;
            const float t = nearA / (nearA - nearB);
            for (std::size_t axis = 0; axis < point.size(); ++axis)
                point[axis] = std::lerp(a[axis], b[axis], t);
            include(point);
        }
    }
    bounds.left = std::max(bounds.left, -1.0f);
    bounds.right = std::min(bounds.right, 1.0f);
    bounds.bottom = std::max(bounds.bottom, -1.0f);
    bounds.top = std::min(bounds.top, 1.0f);
    if (bounds.right <= bounds.left || bounds.top <= bounds.bottom) {
        return {};
    }
    return bounds;
}
float facadeDistanceSquared(const Quad& surface, Vec3 point) {
    const auto& m = surface.model.values;
    const Vec3 x = {m[0], m[1], m[2]}, y = {m[4], m[5], m[6]};
    const auto offset = point - surface.center();
    const auto project = [&](Vec3 axis) {
        const float lengthSquared = dot(axis, axis);
        return lengthSquared > 1e-12f ? std::clamp(dot(offset, axis) / lengthSquared, -.5f, .5f) : 0.f;
    };
    const float u = project(x), v = project(y);
    const Vec3 closestOffset = {offset.x - x.x * u - y.x * v, offset.y - x.y * u - y.y * v,
                                offset.z - x.z * u - y.z * v};
    return dot(closestOffset, closestOffset);
}
struct CaptureImage {
    RenderTarget* target = nullptr;
    std::size_t slot = 0;
    Vec3 anchorPosition, reflectedEye;
    Mat4 capturedProjection;
    Mat4 viewProjection;
    Vec2 textureScale = {1, 1};
    float maxLod = 0;

    void follow(Vec3 position, Vec3 eye, float parallax) {
        if (!target)
            return;
        // Intersect the current reflected ray with a plane behind the glass. Project
        // that point from the old eye, accounting for the motion of the entire lot.
        const auto pane = anchorPosition - position;
        const auto ray = reflectedEye - eye;
        const Vec3 offset{std::lerp(pane.x, ray.x, parallax), std::lerp(pane.y, ray.y, parallax),
                          std::lerp(pane.z, ray.z, parallax)};
        viewProjection = multiply(capturedProjection, translation(offset));
    }
    PlanarReflectionImage binding() const { return {target->texture(), viewProjection, textureScale, maxLod}; }
};
struct CaptureCrop {
    ScreenBounds bounds;
    Size size;
};
struct PlanarCapture {
    Vec3 normal;
    float offset = 0;
    ScreenBounds bounds;
    float score = 0;
    CaptureImage current;
    CaptureImage previous;
    float strength = 1;
    std::vector<std::uint64_t> ids;
    int history = -1;
    bool selected = false;
    bool secondary = false;
    float reflectionDepth = 0;
    std::optional<CaptureCrop> crop;
    float detail = 1;
    float distance = 0;
    float nextUpdate = 0;
    float captureTime = 0;
    float transitionDuration = 0;
    float transition = 1;
    std::uint64_t lastCaptureFrame = 0;
    std::uint64_t lastVisibleFrame = 0;
    std::uint64_t anchorGroup = 0;
    Camera capturedCamera;

    void discardImages() {
        current = {};
        previous = {};
        transition = 1;
    }
};
struct ReflectionGroup {
    Vec3 minimum = {std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity(),
                    std::numeric_limits<float>::infinity()};
    Vec3 maximum = {-std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
                    -std::numeric_limits<float>::infinity()};
    float distanceSquared = std::numeric_limits<float>::infinity();
    float strength = 0;
    float nearDepth = std::numeric_limits<float>::infinity(), farDepth = 0;
    std::vector<const Quad*> surfaces;
    std::vector<Vec2> silhouette;
    ScreenBounds bounds;
    std::optional<bool> solid;
    bool offscreen = false;
    bool occluded = false;
};
float turn(Vec2 a, Vec2 b, Vec2 c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}
void projectGroup(ReflectionGroup& group, const Mat4& projection, float nearPlane) {
    std::array<Vec2, 8> points{};
    std::size_t index = 0;
    const auto& m = projection.values;
    for (float x : {group.minimum.x, group.maximum.x}) {
        for (float y : {group.minimum.y, group.maximum.y}) {
            for (float z : {group.minimum.z, group.maximum.z}) {
                const float w = m[3] * x + m[7] * y + m[11] * z + m[15];
                if (w <= nearPlane) {
                    return; // Never occlude through a near-plane crossing.
                }
                group.nearDepth = std::min(group.nearDepth, w);
                group.farDepth = std::max(group.farDepth, w);
                points[index++] = {(m[0] * x + m[4] * y + m[8] * z + m[12]) / w,
                                   (m[1] * x + m[5] * y + m[9] * z + m[13]) / w};
            }
        }
    }
    group.bounds = {points[0].x, points[0].y, points[0].x, points[0].y};
    for (const auto [x, y] : points) {
        group.bounds.left = std::min(group.bounds.left, x);
        group.bounds.bottom = std::min(group.bounds.bottom, y);
        group.bounds.right = std::max(group.bounds.right, x);
        group.bounds.top = std::max(group.bounds.top, y);
    }
    const auto& box = group.bounds;
    group.offscreen = box.left > 1 || box.right < -1 || box.bottom > 1 || box.top < -1;
    if (group.offscreen)
        return;
    std::sort(points.begin(), points.end(), [](auto a, auto b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    // The convex silhouette is stricter than a screen rectangle: retain all
    // partially visible faces and gaps between neighboring buildings.
    for (auto point : points) {
        while (group.silhouette.size() >= 2 &&
               turn(group.silhouette[group.silhouette.size() - 2], group.silhouette.back(), point) <= 0) {
            group.silhouette.pop_back();
        }
        group.silhouette.push_back(point);
    }
    const auto lower = group.silhouette.size();
    for (auto it = std::next(points.rbegin()); it != points.rend(); ++it) {
        while (group.silhouette.size() > lower &&
               turn(group.silhouette[group.silhouette.size() - 2], group.silhouette.back(), *it) <= 0) {
            group.silhouette.pop_back();
        }
        group.silhouette.push_back(*it);
    }
    group.silhouette.pop_back();
    if (group.silhouette.size() < 3) {
        group.silhouette.clear();
    }
}
bool groupHiddenBy(const ReflectionGroup& group, const ReflectionGroup& occluder) {
    const auto& a = group.bounds;
    const auto& b = occluder.bounds;
    if (group.nearDepth <= occluder.farDepth + .02f || a.left < b.left || a.right > b.right || a.bottom < b.bottom ||
        a.top > b.top) {
        return false;
    }
    for (auto point : group.silhouette) {
        for (std::size_t i = 0; i < occluder.silhouette.size(); ++i) {
            if (turn(occluder.silhouette[i], occluder.silhouette[(i + 1) % occluder.silhouette.size()], point) <=
                .00001f) {
                return false;
            }
        }
    }
    return true;
}
struct FacadeCoverage {
    std::array<std::vector<ScreenBounds>, 5> panels;
    std::vector<float> edges;
    std::vector<std::pair<float, float>> intervals;
};
bool solidGroup(const ReflectionGroup& group, FacadeCoverage& scratch) {
    auto& [panels, edges, intervals] = scratch;
    for (auto& face : panels)
        face.clear();
    const auto extent = group.maximum - group.minimum;
    for (const auto* surface : group.surfaces) {
        if (!surface->buildingSurface || surface->opacity != 1 || surface->alphaCutoff > 0) {
            return false;
        }
        const auto normal = normalize(surface->normal);
        const auto position = surface->center();
        int face = -1;
        float offset = 0;
        if (std::abs(normal.x) > .9999f) {
            face = normal.x > 0 ? 0 : 1;
            offset = std::abs(position.x - (normal.x > 0 ? group.maximum.x : group.minimum.x));
        } else if (std::abs(normal.z) > .9999f) {
            face = normal.z > 0 ? 2 : 3;
            offset = std::abs(position.z - (normal.z > 0 ? group.maximum.z : group.minimum.z));
        } else if (normal.y > .9999f) {
            face = 4;
            offset = std::abs(position.y - group.maximum.y);
        }
        if (face < 0 || offset > .1f) {
            return false;
        }
        const auto& m = surface->model.values;
        const Vec3 x{m[0], m[1], m[2]}, y{m[4], m[5], m[6]};
        const auto axisAligned = [&](Vec3 axis) {
            const float length = std::sqrt(dot(axis, axis));
            return std::abs(axis.x) + std::abs(axis.y) + std::abs(axis.z) <= length * 1.0001f;
        };
        if (!axisAligned(x) || !axisAligned(y) || std::abs(dot(normal, x)) > .001f ||
            std::abs(dot(normal, y)) > .001f) {
            return false;
        }
        const Vec3 radius{(std::abs(x.x) + std::abs(y.x)) * .5f, (std::abs(x.y) + std::abs(y.y)) * .5f,
                          (std::abs(x.z) + std::abs(y.z)) * .5f};
        const float horizontal = face < 2 ? position.z : position.x;
        const float vertical = face == 4 ? position.z : position.y;
        const float halfWidth = face < 2 ? radius.z : radius.x;
        const float halfHeight = face == 4 ? radius.z : radius.y;
        panels[face].push_back(
            {horizontal - halfWidth, vertical - halfHeight, horizontal + halfWidth, vertical + halfHeight});
    }
    std::array<float, 5> area{};
    for (std::size_t face = 0; face < panels.size(); ++face) {
        if (panels[face].size() == 1) {
            const auto& bounds = panels[face].front();
            area[face] = (bounds.right - bounds.left) * (bounds.top - bounds.bottom);
            continue;
        }
        edges.clear();
        for (auto panel : panels[face]) {
            edges.push_back(panel.left);
            edges.push_back(panel.right);
        }
        std::sort(edges.begin(), edges.end());
        for (std::size_t i = 1; i < edges.size(); ++i) {
            const float middle = (edges[i - 1] + edges[i]) * .5f;
            intervals.clear();
            for (auto panel : panels[face]) {
                if (panel.left <= middle && panel.right >= middle)
                    intervals.emplace_back(panel.bottom, panel.top);
            }
            std::sort(intervals.begin(), intervals.end());
            float top = -std::numeric_limits<float>::infinity(), height = 0;
            for (auto [bottom, upper] : intervals) {
                height += std::max(0.0f, upper - std::max(bottom, top));
                top = std::max(top, upper);
            }
            area[face] += (edges[i] - edges[i - 1]) * height;
        }
    }
    // Union coverage avoids counting overlapping panels twice and treating
    // a wall with gaps as a closed occluder.
    return area[0] >= extent.y * extent.z - .001f && area[1] >= extent.y * extent.z - .001f &&
           area[2] >= extent.x * extent.y - .001f && area[3] >= extent.x * extent.y - .001f &&
           area[4] >= extent.x * extent.z - .001f;
}
bool sameCapture(const PlanarCapture& a, const PlanarCapture& b) {
    if (dot(a.normal, b.normal) <= .9999f) {
        return false;
    }
    if (!a.ids.empty() && !b.ids.empty()) {
        return std::any_of(a.ids.begin(), a.ids.end(),
                           [&](auto id) { return std::find(b.ids.begin(), b.ids.end(), id) != b.ids.end(); });
    }
    return std::abs(a.offset - b.offset) < .01f;
}
bool cameraMoved(const Camera& current, const Camera& captured, float fovTolerance, float positionTolerance = .5f,
                 float alignment = .999f) {
    const auto offset = current.position - captured.position;
    return dot(offset, offset) > positionTolerance * positionTolerance ||
           std::abs(current.verticalFov - captured.verticalFov) > fovTolerance ||
           current.nearPlane != captured.nearPlane || current.farPlane != captured.farPlane ||
           dot(normalize(current.target - current.position), normalize(captured.target - captured.position)) <
               alignment ||
           dot(normalize(current.up), normalize(captured.up)) < alignment;
}
CaptureCrop cropFor(const PlanarCapture& capture, const ReflectionFrame& frame, const RenderSettings& settings,
                    int budget = 0) {
    const Size raster = frame.size;
    const float resolution =
        std::lerp(float(std::min(settings.distantPlanarReflectionSize, settings.planarReflectionSize)),
                  float(settings.planarReflectionSize), capture.detail);
    const int rasterExtent = std::max(raster.width, raster.height);
    const int drawableExtent = std::max(frame.drawable.width, frame.drawable.height);
    const float density =
        std::min(resolution, float(drawableExtent > 0 ? drawableExtent : rasterExtent)) / rasterExtent;
    const float padding = capture.secondary ? 8.f : 4.f;
    const auto guard = [&](float span) { return capture.reflectionDepth > 0 ? std::min(.06f, span * .12f) : 0.f; };
    const float padX = padding / (raster.width * density) + guard(capture.bounds.right - capture.bounds.left);
    const float padY = padding / (raster.height * density) + guard(capture.bounds.top - capture.bounds.bottom);
    // The mirrored basis reverses X. Keep a guard band even at the edge of the main view.
    const ScreenBounds mirrored{-capture.bounds.right - padX, capture.bounds.bottom - padY, -capture.bounds.left + padX,
                                capture.bounds.top + padY};
    const int bucket = budget > 0 ? 8 : 32;
    const auto bucketed = [&](float pixels) { return std::max(1, int(std::ceil(pixels / bucket))) * bucket; };
    Size size{bucketed((mirrored.right - mirrored.left) * .5f * raster.width * density),
              bucketed((mirrored.top - mirrored.bottom) * .5f * raster.height * density)};
    const auto area = std::int64_t(size.width) * size.height;
    if (budget > 0 && area > budget) {
        const float scale = std::sqrt(float(budget) / area);
        size.height = std::clamp(int(size.height * scale), 1, budget);
        size.width = std::clamp(int(size.width * scale), 1, budget / size.height);
    }
    return {mirrored, size};
}
} // namespace
struct PlanarReflectionPass::Impl {
    RenderSettings settings;
    std::vector<std::unique_ptr<RenderTarget>> planarTargets;
    std::vector<PlanarCapture> planarCaptures; // Visible planes, followed by recent hidden planes.
    std::vector<PlanarCapture> planarCandidates;
    std::size_t visibleCaptureCount = 0;
    std::vector<std::size_t> distantRefreshOrder;
    std::unordered_map<std::uint64_t, ReflectionGroup> reflectionGroups;
    std::vector<ReflectionGroup*> projectedGroups;
    std::vector<ReflectionGroup*> occluders;
    FacadeCoverage coverage;
    std::vector<unsigned char> matchedCaptures;
    std::vector<unsigned char> usedTargetSlots;
    std::optional<float> previousPlanarTime;
    std::uint64_t frameNumber = 0;
    RenderMode planarMode = RenderMode::Normal;
    Size planarViewSize{};
    std::vector<PlanarReflectionView> views;
    explicit Impl(const RenderSettings& config) : settings(config) {}
    void prepareReflectionGroups(const Scene& scene, float step, bool fresh, float time, const Mat4& viewProjection) {
        // Reset geometry while retaining storage and the building's fade.
        for (auto& [id, group] : reflectionGroups) {
            ReflectionGroup empty;
            empty.strength = group.strength;
            empty.surfaces.swap(group.surfaces);
            empty.silhouette.swap(group.silhouette);
            empty.surfaces.clear();
            empty.silhouette.clear();
            group = std::move(empty);
        }
        for (const auto& object : scene.objects) {
            const auto* surface = std::get_if<Quad>(&object);
            if (!surface || !surface->reflectionGroupId || surface->opacity <= 0) {
                continue;
            }
            auto& group = reflectionGroups[surface->reflectionGroupId];
            group.surfaces.push_back(surface);
            group.distanceSquared =
                std::min(group.distanceSquared, facadeDistanceSquared(*surface, scene.camera.position));
            const auto& m = surface->model.values;
            const Vec3 radius{(std::abs(m[0]) + std::abs(m[4])) * .5f, (std::abs(m[1]) + std::abs(m[5])) * .5f,
                              (std::abs(m[2]) + std::abs(m[6])) * .5f};
            const auto position = surface->center();
            group.minimum.x = std::min(group.minimum.x, position.x - radius.x);
            group.minimum.y = std::min(group.minimum.y, position.y - radius.y);
            group.minimum.z = std::min(group.minimum.z, position.z - radius.z);
            group.maximum.x = std::max(group.maximum.x, position.x + radius.x);
            group.maximum.y = std::max(group.maximum.y, position.y + radius.y);
            group.maximum.z = std::max(group.maximum.z, position.z + radius.z);
        }
        std::erase_if(reflectionGroups, [](const auto& entry) { return entry.second.surfaces.empty(); });
        projectedGroups.clear();
        const float limitSquared = settings.planarReflectionDistance * settings.planarReflectionDistance;
        for (auto& [id, group] : reflectionGroups) {
            group.strength = group.distanceSquared > limitSquared ? 0
                             : fresh || time == 0                 ? 1
                                                                  : std::min(group.strength + step, 1.0f);
            projectGroup(group, viewProjection, scene.camera.nearPlane);
            if (!group.silhouette.empty())
                projectedGroups.push_back(&group);
        }
        std::sort(projectedGroups.begin(), projectedGroups.end(),
                  [](const auto* a, const auto* b) { return a->nearDepth < b->nearDepth; });
        occluders.clear();
        for (auto* group : projectedGroups) {
            group->occluded = std::any_of(occluders.begin(), occluders.end(), [&](auto* other) {
                if (other->solid == false || !groupHiddenBy(*group, *other))
                    return false;
                // Coverage verification is only needed if the projected box
                // can actually obscure another receiver.
                if (!other->solid)
                    other->solid = solidGroup(*other, coverage);
                return *other->solid;
            });
            if (!group->occluded && group->solid != false)
                occluders.push_back(group);
        }
    }
    bool boundedUpdates() const {
        return settings.maxPlanarUpdatesPerFrame > 0 || settings.maxPlanarPixelsPerFrame > 0;
    }
    RenderTarget& targetFor(CaptureImage& image, Size viewport, RenderState& state) {
        const auto fits = [&](const RenderTarget& target) {
            const Size size = target.size();
            return viewport.width <= size.width && viewport.height <= size.height;
        };
        if (image.target && fits(*image.target))
            return *image.target;

        const auto end = planarTargets.size();
        std::size_t available = end, best = end;
        std::int64_t bestArea = std::numeric_limits<std::int64_t>::max();
        for (std::size_t slot = 0; slot < end; ++slot) {
            if (usedTargetSlots[slot])
                continue;
            if (available == end)
                available = slot;
            const auto& target = *planarTargets[slot];
            const Size size = target.size();
            const auto area = std::int64_t(size.width) * size.height;
            if (area < bestArea && fits(target)) {
                bestArea = area;
                best = slot;
            }
        }
        // Cached images keep their storage until their next capture. Other views can take a retired buffer.
        const std::size_t previous = image.target ? image.slot : end;
        if (best == end) {
            best = image.target ? previous : available;
            const Size oldSize = best == end ? Size{64, 64} : planarTargets[best]->size();
            const Size capacity = {
                std::max(oldSize.width, int(std::bit_ceil(static_cast<unsigned int>(viewport.width)))),
                std::max(oldSize.height, int(std::bit_ceil(static_cast<unsigned int>(viewport.height))))};
            auto target = std::make_unique<RenderTarget>(capacity, RenderTarget::Kind::Reflection);
            state.forgetTextureBinding(GL_TEXTURE_2D);
            if (best == end) {
                planarTargets.push_back(std::move(target));
                usedTargetSlots.push_back(false);
            } else {
                planarTargets[best] = std::move(target);
            }
        }
        if (previous != end)
            usedTargetSlots[previous] = false;
        usedTargetSlots[best] = true;
        image.slot = best;
        image.target = planarTargets[best].get();
        return *image.target;
    }
    void preparePlanarUpdates(std::span<PlanarCapture> captures, const Scene& scene, const ReflectionFrame& frame,
                              float elapsed, float time) {
        distantRefreshOrder.clear();
        const bool bounded = boundedUpdates();
        const int pixelBudget = settings.maxPlanarPixelsPerFrame;
        for (std::size_t i = 0; i < captures.size(); ++i) {
            auto& capture = captures[i];
            const bool cameraChanged =
                capture.current.target && cameraMoved(scene.camera, capture.capturedCamera, bounded ? .6f : 0.f);
            const bool frequent = !capture.secondary && (capture.selected || !capture.anchorGroup ||
                                                         capture.distance < settings.nearPlanarReflectionDistance);
            const bool immediate = !capture.current.target || frequent || elapsed == 0 || cameraChanged ||
                                   settings.distantPlanarReflectionUpdateSeconds == 0;
            if (cameraChanged &&
                ((bounded && !pixelBudget) || cameraMoved(scene.camera, capture.capturedCamera, 4.f, 2.5f, .985f))) {
                capture.discardImages(); // A camera cut invalidates both cached projections.
                if (bounded)
                    capture.strength = 0;
            }
            if (bounded) {
                if (immediate || time >= capture.nextUpdate)
                    distantRefreshOrder.push_back(i);
            } else if (immediate) {
                capture.crop = cropFor(capture, frame, settings);
            } else if (time >= capture.nextUpdate) {
                distantRefreshOrder.push_back(i);
            }
        }
        if (bounded) {
            auto count = distantRefreshOrder.size();
            if (settings.maxPlanarUpdatesPerFrame)
                count = std::min(count, std::size_t(settings.maxPlanarUpdatesPerFrame));
            if (pixelBudget)
                count = std::min(count, std::size_t(pixelBudget));
            const auto& lead = captures.front();
            const float bestScore = std::max(lead.score, .00001f);
            const bool leadDue = pixelBudget > 0 && count > 1 && !lead.secondary &&
                                 lead.distance < settings.nearPlanarReflectionDistance &&
                                 (count >= 3 || !lead.current.target || frameNumber - lead.lastCaptureFrame >= 2);
            const auto priority = [&](std::size_t index) {
                const auto& capture = captures[index];
                // Large nearby views update more often. Even the smallest pending view gains priority as it waits.
                const float relativeScore = std::min(capture.score / bestScore, 1.f);
                const float weight = pixelBudget > 0 ? std::lerp(.045f, 1.f, relativeScore)
                                                     : std::lerp(.25f, 1.f, std::sqrt(relativeScore));
                const float age = float(frameNumber - capture.lastCaptureFrame);
                const float urgency = !capture.current.target && count > 1 ? age + 2 : age;
                return weight * (capture.secondary ? .65f : 1.f) * urgency;
            };
            const auto byPriority = [&](auto a, auto b) {
                if (leadDue && (a == 0 || b == 0))
                    return a == 0 && b != 0;
                return priority(a) > priority(b);
            };
            std::partial_sort(distantRefreshOrder.begin(), distantRefreshOrder.begin() + count,
                              distantRefreshOrder.end(), byPriority);
            int remaining = pixelBudget;
            for (std::size_t i = 0; i < count; ++i) {
                auto& capture = captures[distantRefreshOrder[i]];
                // Reserve room for each selected plane. Small crops donate their spare pixels.
                const int slots = static_cast<int>(count - i);
                const int limit =
                    i == 0 && leadDue ? std::min(remaining - slots + 1, remaining / 2) : remaining / slots;
                capture.crop = cropFor(capture, frame, settings, limit);
                if (pixelBudget)
                    remaining -= capture.crop->size.width * capture.crop->size.height;
            }
            return;
        }
        std::sort(distantRefreshOrder.begin(), distantRefreshOrder.end(), [&](auto a, auto b) {
            const auto first = captures[a].nextUpdate, second = captures[b].nextUpdate;
            return first == second ? a < b : first < second;
        });
        int updates = 0;
        for (auto index : distantRefreshOrder) {
            if (captures[index].crop) {
                continue;
            }
            const auto group = captures[index].anchorGroup;
            const int faces = static_cast<int>(std::count_if(distantRefreshOrder.begin(), distantRefreshOrder.end(),
                                                             [&](auto i) { return captures[i].anchorGroup == group; }));
            // Oldest work wins; allow an entire building even if it exceeds the
            // budget alone, so its side and end faces cannot refresh separately.
            if (updates > 0 && settings.maxDistantPlanarUpdatesPerFrame > 0 &&
                updates + faces > settings.maxDistantPlanarUpdatesPerFrame) {
                continue;
            }
            for (auto i : distantRefreshOrder) {
                if (captures[i].anchorGroup == group) {
                    captures[i].crop = cropFor(captures[i], frame, settings);
                }
            }
            updates += faces;
        }
    }
    void update(const Scene& scene, const ReflectionFrame& frame, RenderState& state) {
        ++frameNumber;
        views.clear();
        visibleCaptureCount = 0;
        const auto& viewProjection = frame.viewProjection;
        const float time = std::isfinite(scene.time) ? scene.time : 0;
        const bool fresh = !previousPlanarTime || time < *previousPlanarTime || frame.mode != planarMode ||
                           frame.size.width != planarViewSize.width || frame.size.height != planarViewSize.height;
        const float elapsed = fresh ? 0 : std::clamp(time - *previousPlanarTime, 0.0f, .1f);
        previousPlanarTime = time;
        planarMode = frame.mode;
        planarViewSize = frame.size;
        if (fresh) {
            planarCaptures.clear();
        }
        planarCandidates.clear();
        if (!settings.worldReflectionMapSize || !settings.planarReflectionSize || !settings.maxPlanarReflections) {
            planarCaptures.clear();
            reflectionGroups.clear();
            return;
        }
        const float step =
            settings.planarReflectionBlendSeconds > 0 ? elapsed / settings.planarReflectionBlendSeconds : 1;
        prepareReflectionGroups(scene, step, fresh, time, viewProjection);
        for (const auto& object : scene.objects) {
            const auto* surface = std::get_if<Quad>(&object);
            if (!surface || !reflectsWorld(*surface)) {
                continue;
            }
            const auto group = reflectionGroups.find(surface->reflectionGroupId);
            if (group != reflectionGroups.end() && (group->second.offscreen || group->second.occluded)) {
                continue;
            }
            const auto normal = normalize(surface->normal);
            const float offset = dot(normal, surface->center());
            if (dot(normal, scene.camera.position) - offset <= .05f) {
                continue; // The facade must face the viewer.
            }
            const float distanceSquared = group != reflectionGroups.end()
                                              ? group->second.distanceSquared
                                              : facadeDistanceSquared(*surface, scene.camera.position);
            if (distanceSquared > settings.planarReflectionDistance * settings.planarReflectionDistance) {
                continue;
            }
            const float distance = std::sqrt(distanceSquared);
            const auto bounds = facadeBounds(*surface, viewProjection);
            if (!bounds) {
                continue;
            }
            const float score = (bounds->right - bounds->left) * (bounds->top - bounds->bottom) *
                                (1 - std::clamp(surface->haze, 0.0f, 1.0f)) * (1 / (1 + distance * .07f));
            auto samePlane = std::find_if(planarCandidates.begin(), planarCandidates.end(), [&](const auto& plane) {
                return dot(normal, plane.normal) > .9999f && std::abs(offset - plane.offset) < .01f;
            });
            if (samePlane != planarCandidates.end()) {
                samePlane->score += score;
                samePlane->distance = std::min(samePlane->distance, distance);
                samePlane->secondary = samePlane->secondary && surface->secondaryReflection;
                samePlane->bounds.left = std::min(samePlane->bounds.left, bounds->left);
                samePlane->bounds.bottom = std::min(samePlane->bounds.bottom, bounds->bottom);
                samePlane->bounds.right = std::max(samePlane->bounds.right, bounds->right);
                samePlane->bounds.top = std::max(samePlane->bounds.top, bounds->top);
            } else {
                PlanarCapture capture;
                capture.normal = normal;
                capture.offset = offset;
                capture.bounds = *bounds;
                capture.score = score;
                capture.distance = distance;
                capture.anchorGroup = surface->reflectionGroupId;
                capture.secondary = surface->secondaryReflection;
                capture.reflectionDepth = surface->windowMaterial.reflectionDepth;
                planarCandidates.push_back(std::move(capture));
                samePlane = std::prev(planarCandidates.end());
            }
            if (surface->reflectionId) {
                samePlane->ids.push_back(surface->reflectionId);
            }
        }
        matchedCaptures.assign(planarCaptures.size(), 0);
        for (auto& candidate : planarCandidates) {
            for (std::size_t index = 0; index < planarCaptures.size(); ++index) {
                if (!matchedCaptures[index] && sameCapture(candidate, planarCaptures[index])) {
                    candidate.history = static_cast<int>(index);
                    matchedCaptures[index] = 1;
                    // Hysteresis only changes detail priority. All visible
                    // planes keep live captures, including narrow side faces.
                    if (planarCaptures[index].selected) {
                        candidate.score *= 1.2f;
                    }
                    break;
                }
            }
        }
        std::stable_sort(planarCandidates.begin(), planarCandidates.end(), [](const auto& a, const auto& b) {
            return a.secondary == b.secondary ? a.score > b.score : !a.secondary;
        });
        const auto count = std::min(planarCandidates.size(), static_cast<std::size_t>(settings.maxPlanarReflections));
        for (std::size_t index = 0; index < planarCandidates.size(); ++index) {
            auto& candidate = planarCandidates[index];
            candidate.selected = index < count && !candidate.secondary;
            candidate.lastVisibleFrame = frameNumber;
            const float detail =
                candidate.selected ? 1
                                   : 1 - smoothstep(settings.nearPlanarReflectionDistance,
                                                    settings.distantPlanarReflectionDetailDistance, candidate.distance);
            if (candidate.history >= 0) {
                const auto& cached = planarCaptures[candidate.history];
                candidate.strength = std::min(cached.strength + step, 1.0f);
                candidate.detail = cached.detail + std::clamp(detail - cached.detail, -step, step);
                candidate.current = cached.current;
                candidate.captureTime = cached.captureTime;
                if (cached.previous.target && settings.planarReflectionTransitionSeconds > 0) {
                    candidate.transitionDuration = cached.transitionDuration;
                    candidate.transition = std::min(cached.transition + elapsed / cached.transitionDuration, 1.f);
                    if (candidate.transition < 1)
                        candidate.previous = cached.previous;
                }
                candidate.nextUpdate = cached.nextUpdate;
                candidate.lastCaptureFrame = cached.lastCaptureFrame;
                if (cached.anchorGroup && reflectionGroups.contains(cached.anchorGroup)) {
                    candidate.anchorGroup = cached.anchorGroup;
                } else if (cached.anchorGroup != candidate.anchorGroup) {
                    candidate.discardImages(); // A shared plane's old anchor left the scene.
                }
                candidate.capturedCamera = cached.capturedCamera;
            } else {
                // Stateless reusable scenes remain immediately renderable. The
                // game supplies IDs and time so newly arriving facades ease in.
                candidate.strength = fresh || time == 0 ? 1 : std::min(step, 1.0f);
                candidate.detail = detail;
                candidate.lastCaptureFrame = frameNumber - 1;
            }
        }
        visibleCaptureCount = planarCandidates.size();
        if (settings.planarReflectionTransitionSeconds > 0) {
            // A brief occlusion or crop change should not evict a moving building's last good image.
            constexpr std::uint64_t retentionFrames = 24;
            for (std::size_t index = 0; index < planarCaptures.size(); ++index) {
                auto& cached = planarCaptures[index];
                if (!matchedCaptures[index] && cached.current.target && reflectionGroups.contains(cached.anchorGroup) &&
                    frameNumber - cached.lastVisibleFrame <= retentionFrames) {
                    cached.previous = {};
                    cached.transition = 1;
                    planarCandidates.push_back(std::move(cached));
                }
            }
        }
        planarCaptures.swap(planarCandidates);
        auto visible = std::span(planarCaptures).first(visibleCaptureCount);
        if (visible.empty()) {
            return;
        }
        const auto savedSize = frame.size;
        const float aspect = static_cast<float>(savedSize.width) / savedSize.height;
        views.reserve(visible.size());
        preparePlanarUpdates(visible, scene, frame, elapsed, time);
        usedTargetSlots.assign(planarTargets.size(), 0);
        for (const auto& capture : planarCaptures) {
            if (capture.current.target)
                usedTargetSlots[capture.current.slot] = true;
            if (capture.previous.target)
                usedTargetSlots[capture.previous.slot] = true;
        }
        for (std::size_t index = 0; index < visible.size(); ++index) {
            auto& capture = visible[index];
            const auto anchor = reflectionGroups.find(capture.anchorGroup);
            const Vec3 position = anchor != reflectionGroups.end()
                                      ? Vec3{(anchor->second.minimum.x + anchor->second.maximum.x) * .5f,
                                             (anchor->second.minimum.y + anchor->second.maximum.y) * .5f,
                                             (anchor->second.minimum.z + anchor->second.maximum.z) * .5f}
                                      : Vec3{capture.normal.x * capture.offset, capture.normal.y * capture.offset,
                                             capture.normal.z * capture.offset};
            const auto eye = mirrorPoint(scene.camera.position, capture.normal, capture.offset);
            const float distance = dot(scene.camera.position, capture.normal) - capture.offset;
            const float depth = capture.reflectionDepth;
            const float parallax = depth > 0 && std::isfinite(depth) ? depth / (distance + depth) : 0;
            if (!capture.crop) {
                capture.current.follow(position, eye, parallax);
                capture.previous.follow(position, eye, parallax);
                continue;
            }
            auto& image = capture.current;
            if (!image.target && boundedUpdates())
                capture.strength = elapsed == 0 ? 1 : std::min(step, 1.f);
            // Span the observed refresh gap, with a short ceiling to limit double images at speed.
            const float duration = std::min(settings.planarReflectionTransitionSeconds, time - capture.captureTime);
            if (image.target && !capture.previous.target && frameNumber - capture.lastCaptureFrame > 1 && elapsed > 0 &&
                duration > elapsed) {
                capture.previous = image;
                capture.transitionDuration = duration;
                capture.transition = elapsed / duration;
                image = {};
            }
            capture.previous.follow(position, eye, parallax);
            capture.lastCaptureFrame = frameNumber;
            capture.captureTime = time;
            image.anchorPosition = position;
            image.reflectedEye = eye;
            capture.capturedCamera = scene.camera;
            const float interval = settings.distantPlanarReflectionUpdateSeconds;
            capture.nextUpdate = time + (capture.secondary ? 2 * interval : 0);
            if (!capture.secondary && interval > 0) {
                const std::uint64_t id = capture.anchorGroup   ? capture.anchorGroup
                                         : capture.ids.empty() ? image.slot
                                                               : capture.ids.front();
                const auto hash = (id ^ (id >> 32)) * std::uint64_t{0x9e3779b97f4a7c15};
                const float phase = static_cast<float>((hash >> 32) & 65535) / 65536;
                capture.nextUpdate = (std::floor(time / interval - phase) + 1 + phase) * interval;
            }
            PlanarReflectionView view;
            view.skyBounds = capture.crop->bounds;
            view.aspect = aspect;
            view.size = capture.crop->size;
            const float width = view.skyBounds.right - view.skyBounds.left;
            const float height = view.skyBounds.top - view.skyBounds.bottom;
            const auto capacity = targetFor(image, view.size, state).size();
            image.textureScale = {static_cast<float>(view.size.width) / capacity.width,
                                  static_cast<float>(view.size.height) / capacity.height};
            // Keep blurred texel footprints inside both populated dimensions,
            // even when a thin crop reuses a previously much larger target.
            image.maxLod = std::bit_width(static_cast<unsigned int>(std::min(view.size.width, view.size.height))) - 1;
            view.camera = scene.camera;
            view.camera.position = eye;
            view.camera.target = mirrorPoint(scene.camera.target, capture.normal, capture.offset);
            view.camera.up = mirrorPoint(scene.camera.up, capture.normal, 0);
            view.camera.nearPlane = .1f;
            Mat4 crop = identity();
            crop.values[0] = 2 / width;
            crop.values[5] = 2 / height;
            crop.values[12] = -(view.skyBounds.left + view.skyBounds.right) / width;
            crop.values[13] = -(view.skyBounds.bottom + view.skyBounds.top) / height;
            // Sampling and rendering must use this same mirrored, cropped
            // projection so objects stay attached to their correct facade positions.
            view.viewProjection = multiply(crop, view.camera.viewProjection(aspect));
            image.viewProjection = view.viewProjection;
            image.capturedProjection = view.viewProjection;
            view.clipPlane = {capture.normal.x, capture.normal.y, capture.normal.z, -capture.offset - .02f};
            view.target = image.target;
            views.push_back(view);
        }
    }
    std::optional<PlanarReflectionBinding> binding(const Quad& surface, Vec3 cameraPosition) const {
        if (visibleCaptureCount == 0 || !reflectsWorld(surface)) {
            return {};
        }
        const auto group = reflectionGroups.find(surface.reflectionGroupId);
        const float distance =
            std::sqrt(group != reflectionGroups.end() ? group->second.distanceSquared
                                                      : facadeDistanceSquared(surface, cameraPosition));
        if (distance > settings.planarReflectionDistance ||
            (group != reflectionGroups.end() && group->second.occluded)) {
            return {};
        }
        const auto normal = normalize(surface.normal);
        const float offset = dot(normal, surface.center());
        for (const auto& capture : std::span(planarCaptures).first(visibleCaptureCount)) {
            if (capture.current.target && dot(normal, capture.normal) > .9999f &&
                std::abs(offset - capture.offset) < .01f) {
                float strength = group != reflectionGroups.end() ? group->second.strength : capture.strength;
                if (boundedUpdates())
                    strength = std::min(strength, capture.strength);
                if (settings.planarReflectionFadeDistance > 0) {
                    const float fadeStart =
                        std::max(0.0f, settings.planarReflectionDistance - settings.planarReflectionFadeDistance);
                    strength *= 1 - smoothstep(fadeStart, settings.planarReflectionDistance, distance);
                }
                return PlanarReflectionBinding{capture.current.binding(),
                                               capture.previous.target ? std::optional{capture.previous.binding()}
                                                                       : std::nullopt,
                                               capture.transition, strength};
            }
        }
        return {};
    }
};
PlanarReflectionPass::PlanarReflectionPass(const RenderSettings& settings) : impl_(std::make_unique<Impl>(settings)) {}
PlanarReflectionPass::~PlanarReflectionPass() = default;
void PlanarReflectionPass::setSettings(const RenderSettings& settings) {
    const auto& previous = impl_->settings;
    if (settings.planarReflectionSize != previous.planarReflectionSize ||
        settings.distantPlanarReflectionSize != previous.distantPlanarReflectionSize ||
        bool(settings.worldReflectionMapSize) != bool(previous.worldReflectionMapSize)) {
        impl_ = std::make_unique<Impl>(settings);
    } else {
        impl_->settings = settings;
    }
}
std::span<const PlanarReflectionView> PlanarReflectionPass::update(const Scene& scene, const ReflectionFrame& frame,
                                                                   RenderState& state) {
    impl_->update(scene, frame, state);
    return impl_->views;
}
std::optional<PlanarReflectionBinding> PlanarReflectionPass::binding(const Quad& surface,
                                                                     math::Vec3 cameraPosition) const {
    return impl_->binding(surface, cameraPosition);
}
} // namespace engine::graphics::detail
