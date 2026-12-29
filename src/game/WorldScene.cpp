#include "game/WorldScene.h"
#include "engine/math/Noise.h"
#include "game/GameConfig.h"
#include "game/SceneryLayout.h"
#include <algorithm>
#include <cmath>

namespace game {
using namespace engine::math;
using namespace engine::graphics;
using namespace GameConfig;
using namespace scenery;
namespace {
constexpr int kRoadSubdivisions = 6;
constexpr float subLength = kLaneSegmentLength / kRoadSubdivisions;
constexpr float roadSurfaceY = -.04f;

void forRoadSections(float scroll, auto emit) {
    const float start = kLaneStartZ + std::fmod(scroll, kLaneSegmentLength);
    for (int segment = 0; segment < kLaneSegmentCount; ++segment) {
        const float segmentZ = start + segment * kLaneSegmentLength;
        for (int sub = 0; sub < kRoadSubdivisions; ++sub)
            emit(segmentZ + (sub + .5f) * subLength, segment + float(sub) / kRoadSubdivisions);
    }
}

Quad roadSurface(const GameAssets& assets, TextureId id, float width) {
    Quad strip;
    strip.model = multiply(rotateX(kPi * .5f), scale({width, subLength, 1}));
    strip.texture = &assets.texture(id);
    strip.materialTextures = assets.materialTextures(id);
    strip.pbrSurface = true;
    strip.surfaceMaterial = {1, 0, 1};
    strip.worldSize = {width, subLength};
    if (id != TextureId::Road)
        strip.psxMinificationLodBias = kPsxSidewalkLodBias;
    return strip;
}

Quad placeStrip(const TrackCurve& track, Quad strip, float x, float y, float z) {
    strip.model = multiply(translation({x + track.offset(z), y - track.drop(z), z}), strip.model);
    track.bendSegment(strip.model, z, subLength, 1);
    strip.normal = track.normal(z, subLength);
    return strip;
}

} // namespace
Camera menuCamera(float aspect) {
    aspect = std::isfinite(aspect) ? std::clamp(aspect, .3f, 3.0f) : 1.0f;
    const float distance = (kMenuCameraZ - kPlayerZ) * std::max(1.0f, .8f / aspect);
    const float halfWidth = distance * std::tan(radians(kMenuCameraFov) * .5f) * aspect;
    const float x = halfWidth * .34f;
    Camera camera;
    camera.position = {x, kMenuCameraHeight, kPlayerZ + distance};
    camera.target = {x, kMenuCameraLookHeight, kMenuCameraLookZ};
    camera.verticalFov = kMenuCameraFov;
    camera.fisheyeStrength = 0;
    return camera;
}
WorldScene::WorldScene(const GameAssets& assets)
    : assets_(assets), player_(*assets.model(ModelId::PlayerCat).animationData()),
      track_({kWorldCurvature, kRoadSway, -5, 24, kLaneStartZ}) {
    const auto skyColor = [](const std::array<float, 3>& rgb) { return Color{rgb[0], rgb[1], rgb[2]}; };
    scene_.sky.top = skyColor(kDaySkyTop);
    scene_.sky.bottom = skyColor(kDaySkyHorizon);
    scene_.sky.dusk = {skyColor(kDuskSkyTop), skyColor(kDuskSkyHorizon), skyColor(kDuskCloudTint)};
    scene_.sky.night = {skyColor(kNightSkyTop), skyColor(kNightSkyHorizon), skyColor(kNightCloudTint)};
    constexpr TextureId clouds[] = {TextureId::Cloud1, TextureId::Cloud2, TextureId::Cloud3};
    for (std::size_t index = 0; index < scene_.sky.texturedClouds.size(); ++index) {
        scene_.sky.texturedClouds[index] = {&assets_.texture(clouds[index]),
                                            kCloudWidthsDegrees[index],
                                            kCloudElevationsDegrees[index],
                                            kCloudRepeatDegrees[index],
                                            kCloudScrollSpeeds[index],
                                            kCloudOffsets[index],
                                            kCloudOpacities[index],
                                            kCloudHorizontalScatter,
                                            kCloudElevationScatterDegrees,
                                            kCloudSizeVariation,
                                            kCloudCurvature,
                                            kCloudWarpStrength,
                                            kCloudWarpSpeed};
    }
    scene_.sky.layoutSeed = kSkyLayoutSeed;
    scene_.sky.stars = {kNightStarDensity, kNightStarSizeDegrees, kNightStarBrightness, kNightStarTwinkleSpeed,
                        kNightStarTwinkleStrength};
    scene_.sky.moon = {&assets_.texture(TextureId::Moon),
                       {kNightLightDirection[0], kNightLightDirection[1], kNightLightDirection[2]},
                       kMoonSizeDegrees,
                       kMoonBrightness,
                       kMoonGlowStrength};
    scene_.objects.reserve(2000);
    scene_.effects.reserve(144);
    scene_.particles.reserve(kMaxVisibleLeaves);
    trees_.reserve(24);
    lampPosts_.reserve(kMaxPointLights);
    sidewalkAccess_.reserve(32);
    scene_.pointLights.reserve(kMaxPointLights);
}
void WorldScene::setFoliageParticles(bool enabled) {
    foliageParticles_ = enabled;
    if (!enabled) {
        liftedLeaves_.clear();
        previousLeafTime_ = -1;
    }
}
Scene& WorldScene::build(const WorldFrame& frame) {
    const float cameraBlend = smoothstep(0, 1, frame.cameraBlend);
    updateView(frame, cameraBlend);
    scene_.objects.clear();
    scene_.overlayObjects.clear();
    scene_.foregroundObjects.clear();
    scene_.foregroundBursts.clear();
    scene_.overlaySpace = OverlaySpace::GameFrame;
    scene_.effects.clear();
    scene_.particles.clear();
    trees_.clear();
    lampPosts_.clear();
    sidewalkAccess_.clear();
    scene_.pointLights.clear();
    const float travel = std::max(frame.movementRemainder, 0.f) * std::max(frame.playerSpeed, 0.f);
    const float scroll = frame.roadScroll + travel;
    addGround(scroll);
    addBuildings(scroll);
    addSidewalk(scroll);
    addParks(scroll);
    if (foliageParticles_)
        addLeaves(frame.playerX, scroll);
    addPlayer(frame, cameraBlend);
    addStreetLamps(scroll);
    addDecor();
    addEntities(frame.entities, travel);
    for (const auto& effect : frame.effects) {
        addEffect(effect, frame.effectRemainder);
    }
    return scene_;
}

void WorldScene::updateView(const WorldFrame& frame, float easedCameraT) {
    const auto blend = [easedCameraT](float from, float to) { return std::lerp(from, to, easedCameraT); };
    const auto menu = menuCamera(frame.aspect);
    scene_.camera.position = {blend(menu.position.x, 0), blend(menu.position.y, kCameraHeight),
                              blend(menu.position.z, kCameraZ)};
    scene_.camera.target = {blend(menu.target.x, 0), blend(menu.target.y, kCameraTargetHeight),
                            blend(menu.target.z, kCameraTargetZ)};
    scene_.camera.verticalFov = blend(kMenuCameraFov, kCameraVerticalFov);
    scene_.camera.fisheyeStrength = blend(0.0f, kCameraFisheyeStrength);
    scene_.time = frame.time;
    scene_.sky.nightBlend = std::isfinite(frame.nightBlend) ? std::clamp(frame.nightBlend, 0.0f, 1.0f) : 0;
    const float phase = scene_.sky.nightBlend;
    const int stage = phase < .5f ? 0 : 1;
    const float lightBlend = phase * 2 - stage;
    const auto& from = stage == 0 ? kDayLightDirection : kDuskLightDirection;
    const auto& to = stage == 0 ? kDuskLightDirection : kNightLightDirection;
    const Vec3 fromDirection = normalize({from[0], from[1], from[2]});
    const Vec3 toDirection = normalize({to[0], to[1], to[2]});
    const Vec3 gameLight = normalize({std::lerp(fromDirection.x, toDirection.x, lightBlend),
                                      std::lerp(fromDirection.y, toDirection.y, lightBlend),
                                      std::lerp(fromDirection.z, toDirection.z, lightBlend)});
    const Vec3 menuLight = normalize({kMenuLightDirection[0], kMenuLightDirection[1], kMenuLightDirection[2]});
    scene_.light.direction =
        normalize({blend(menuLight.x, gameLight.x), blend(menuLight.y, gameLight.y), blend(menuLight.z, gameLight.z)});
    scene_.light.shadow.center = {0, blend(1, 4), blend(kPlayerZ, -32)};
    scene_.light.shadow.halfWidth = blend(12, 76);
    scene_.light.shadow.halfHeight = blend(12, 88);
    scene_.light.shadow.focusCenter = {0, 1, kPlayerZ};
    scene_.light.shadow.focusHalfExtent = kShadowFocusHalfExtent;
    scene_.light.shadow.maxGroundStretch =
        std::lerp(kDuskShadowStretch, kNightShadowStretch, smoothstep(.5f, 1.f, phase));
    scene_.light.ambient = std::lerp(kSkyAmbientLight[stage], kSkyAmbientLight[stage + 1], lightBlend);
    scene_.sky.sunColor = scene_.sky.palette().cloudTint;
    if (stage == 1) {
        scene_.sky.sunColor = {std::lerp(scene_.sky.dusk.cloudTint.r, kNightLightColor[0], lightBlend),
                               std::lerp(scene_.sky.dusk.cloudTint.g, kNightLightColor[1], lightBlend),
                               std::lerp(scene_.sky.dusk.cloudTint.b, kNightLightColor[2], lightBlend)};
    }
}

void WorldScene::addPlayer(const WorldFrame& frame, float easedCameraT) {
    player_.update(frame.playerX, frame.roadScroll + std::max(frame.playerSpeed, 0.f) * frame.effectRemainder,
                   frame.time, frame.playerSpeed);
    player_.updateDeath(frame.deathReason, frame.deathProgress);
    const Vec3 ground{frame.playerX + track_.offset(kPlayerZ), -track_.drop(kPlayerZ), kPlayerZ};
    scene_.objects.emplace_back(ModelInstance{.transform = player_.transform(ground, easedCameraT),
                                              .model = &assets_.model(ModelId::PlayerCat),
                                              .pbrSurface = true,
                                              .pose = &player_.pose(),
                                              .silhouetteOutline = true,
                                              .smoothShadows = true});
}

void WorldScene::addGround(float roadScroll) {
    static_assert(kConcreteTileSize > 0);
    constexpr float depth = 11;
    auto concrete = roadSurface(assets_, TextureId::ConcreteTiles, depth);
    const float tileLength = kConcreteTileSize / concrete.texture->aspect();
    // Wrap the texture phase independently of the recycled track geometry.
    const float textureScroll = std::fmod(roadScroll, tileLength);
    concrete.textureScale = {depth / kConcreteTileSize, subLength / tileLength};
    for (float side : {-1.f, 1.f}) {
        const float x = side * (sidewalkHalfWidth + depth * .5f);
        concrete.textureOffset.x = (x - depth * .5f) / kConcreteTileSize;
        forRoadSections(roadScroll, [&](float z, float) {
            concrete.textureOffset.y = (z - subLength * .5f - textureScroll) / tileLength;
            scene_.objects.emplace_back(placeStrip(track_, concrete, x, -.06f, z));
        });
    }

    auto road = roadSurface(assets_, TextureId::Road, roadWidth);
    road.castsShadow = false;
    road.textureScale = {1, 1.f / kRoadSubdivisions};
    forRoadSections(roadScroll, [&](float z, float phase) {
        road.textureOffset.y = phase;
        road.heat = std::clamp((-31.f - z) / 50, 0.f, 1.f);
        scene_.objects.emplace_back(placeStrip(track_, road, 0, roadSurfaceY, z));
    });
}

void WorldScene::addSidewalk(float roadScroll) {
    auto paving = roadSurface(assets_, TextureId::Sidewalk, sidewalkWidth);
    const float repeatLength = sidewalkWidth / paving.texture->aspect();
    paving.textureScale = {1, subLength / repeatLength};
    forRoadSections(roadScroll, [&](float z, float) {
        const float phase = (z - subLength * .5f - roadScroll) / repeatLength;
        paving.textureOffset.y = phase - std::floor(phase);
        constexpr float center = (roadHalfEdge + sidewalkHalfWidth) * .5f;
        for (float side : {-1.f, 1.f})
            scene_.objects.emplace_back(placeStrip(track_, paving, side * center, sidewalkTopY, z));
    });

    constexpr Color curbColor = {.34f, .34f, .37f};
    constexpr float curbY = (roadSurfaceY + sidewalkTopY) * .5f;
    const auto curbSize = scale({.04f, sidewalkTopY - roadSurfaceY, subLength});
    forRoadSections(roadScroll, [&](float z, float) {
        const float x = track_.offset(z), y = curbY - track_.drop(z);
        for (float side : {-1.f, 1.f}) {
            auto curb = multiply(translation({side * roadHalfEdge + x, y, z}), curbSize);
            track_.bendSegment(curb, z, subLength, 2);
            scene_.objects.emplace_back(Cube{curb, curbColor, {.94f, 0, .7f}, true});
        }
    });
}

void WorldScene::addStreetLamps(float roadScroll) {
    static_assert(kStreetLampHeight > 0 && kStreetLampSpacing >= 20 && kStreetLampCurbInset > 0);
    static_assert(kStreetLampSpawnChance > 0 && kStreetLampSpawnChance <= 1);
    static_assert(kStreetLampOnStart >= 0 && kStreetLampOnEnd > kStreetLampOnStart && kStreetLampOnEnd <= 1);
    // Anchors in the grounded, height-one glTF model. Its centered bounds include the projecting arm.
    constexpr Vec3 poleAnchor{-.08941f, 0, 0};
    constexpr Vec3 bulbAnchor{.09235f, .95959f, -.00142f};
    constexpr float nearZ = -108, farZ = 24;
    const float brightness = smoothstep(kStreetLampOnStart, kStreetLampOnEnd, scene_.sky.nightBlend);
    for (float side : {-1.f, 1.f}) {
        const float stagger = side > 0 ? kStreetLampSpacing * .5f : 0;
        const int first = static_cast<int>(std::floor((roadScroll - farZ - stagger) / kStreetLampSpacing));
        const int last = static_cast<int>(std::ceil((roadScroll - nearZ - stagger) / kStreetLampSpacing));
        for (int index = first; index <= last; ++index) {
            const unsigned int seed = static_cast<unsigned int>(index) * 113u + (side > 0 ? 739u : 397u);
            if (hashFloat(seed, 3) >= kStreetLampSpawnChance) {
                continue;
            }
            float baseZ = -index * kStreetLampSpacing - stagger + (hashFloat(seed, 0) - .5f) * 6;
            const int lot = static_cast<int>(std::round(-baseZ / buildingSpacing));
            if (hasStreetBuilding(lot, side) && std::abs(baseZ + lot * buildingSpacing) < 1.8f) {
                baseZ = -lot * buildingSpacing + (hashFloat(seed, 4) < .5f ? -1.8f : 1.8f);
            } // Keep posts beside access paths, using world-space lots so scrolling never moves the choice.
            for (const auto& access : sidewalkAccess_) {
                if (access.park && access.side == side && std::abs(roadScroll + baseZ - access.z) < 1.2f) {
                    baseZ = access.z - roadScroll + (hashFloat(seed, 5) < .5f ? -1.2f : 1.2f);
                }
            }
            const float z = roadScroll + baseZ;
            if (z < nearZ || z > farZ) {
                continue;
            }
            const float height = kStreetLampHeight * (.96f + .08f * hashFloat(seed, 1));
            const Vec3 base{track_.offset(z) + side * (roadHalfEdge + kStreetLampCurbInset),
                            sidewalkTopY - track_.drop(z), z};
            const Mat4 pose = multiply(side > 0 ? rotateY(kPi) : identity(), scale({height, height, height}));
            const auto pole = transformPoint(pose, poleAnchor);
            ModelInstance lamp;
            lamp.transform = multiply(translation({base.x - pole.x, base.y - pole.y, base.z - pole.z}), pose);
            lamp.model = &assets_.model(ModelId::StreetLamp);
            lamp.pbrSurface = true;
            lamp.emissiveScale = brightness;
            scene_.objects.emplace_back(lamp);
            lampPosts_.push_back(base);
            if (brightness > 0) {
                scene_.pointLights.push_back(
                    {transformPoint(lamp.transform, bulbAnchor),
                     {kStreetLampLightColor[0], kStreetLampLightColor[1], kStreetLampLightColor[2]},
                     kStreetLampLightIntensity * brightness,
                     kStreetLampLightRadius});
            }
        }
    }
}

void WorldScene::addDecor() {
    static_assert(kStreetBenchLength > 0);
    const auto place = [&](ModelId id, float side, float z) {
        if (z < -86 || z > 12) {
            return;
        }
        const auto& asset = assets_.model(id);
        const bool bench = id == ModelId::Bench;
        const float size = bench ? 1.0f : 1.6f;
        const float halfDepth = bench ? kStreetBenchLength * .5f : asset.boundsHalfExtent().z * size;
        if (std::any_of(sidewalkAccess_.begin(), sidewalkAccess_.end(), [&](const auto& access) {
                return side == access.side &&
                       std::abs(z - access.z) <
                           (access.park ? kGrassTileSize * .5f : kGardenDoorPathWidth * .5f) + halfDepth + .15f;
            })) {
            return;
        }
        const Vec3 p{side * (roadHalfEdge + .6f) + track_.offset(z), sidewalkTopY - track_.drop(z), z};
        if (std::any_of(lampPosts_.begin(), lampPosts_.end(), [&](Vec3 post) {
                const float dx = post.x - p.x, dz = post.z - p.z;
                return dx * dx + dz * dz < (halfDepth + .5f) * (halfDepth + .5f);
            })) {
            return;
        }
        ModelInstance prop;
        Mat4 pose = scale({size, size, size});
        if (bench) {
            // The imported seat runs along local Z. Follow the sidewalk's tangent
            // and shorten that axis without stretching its height or seat depth.
            const Vec3 forward =
                normalize({track_.offset(z + halfDepth) - track_.offset(z - halfDepth),
                           track_.drop(z - halfDepth) - track_.drop(z + halfDepth), kStreetBenchLength});
            const Vec3 right = normalize(cross({0, 1, 0}, forward));
            const Vec3 up = cross(forward, right);
            const float facing = side > 0 ? -1.f : 1.f;
            const float lengthScale = kStreetBenchLength / (asset.boundsHalfExtent().z * 2);
            pose.values[0] = right.x * facing;
            pose.values[1] = right.y * facing;
            pose.values[2] = right.z * facing;
            pose.values[4] = up.x;
            pose.values[5] = up.y;
            pose.values[6] = up.z;
            pose.values[8] = forward.x * lengthScale * facing;
            pose.values[9] = forward.y * lengthScale * facing;
            pose.values[10] = forward.z * lengthScale * facing;
        }
        prop.transform = multiply(translation(p), pose);
        prop.model = &asset;
        prop.pbrSurface = true;
        scene_.objects.emplace_back(prop);
    };
    for (const auto& access : sidewalkAccess_) {
        const float sign = hashFloat(access.seed, 51) < .5f ? -1.f : 1.f;
        if (access.park && hashFloat(access.seed, 50) < .65f) {
            // Seating belongs beside a park gate and faces the street; bins sit farther along the path.
            const float distance = kGrassTileSize * .5f + kStreetBenchLength * .5f + .45f;
            place(ModelId::Bench, access.side, access.z + sign * distance);
            if (hashFloat(access.seed, 52) < .5f) {
                place(ModelId::TrashCan, access.side, access.z + sign * (distance + 1.8f));
            }
        } else if (!access.park && hashFloat(access.seed, 53) < .4f) {
            place(ModelId::TrashCan, access.side, access.z + sign * brickDepth * .33f);
        }
    }
}
} // namespace game
