#include "game/SceneryLayout.h"
#include "game/WorldScene.h"
#include <algorithm>
#include <cmath>

namespace game {
using namespace engine::math;
using namespace engine::graphics;
using namespace GameConfig;
using namespace scenery;

void WorldScene::addBuildings(float roadScroll) {
    static_assert(kBrickBuildingWidthTiles > 0 && kBrickBuildingDepthTiles > 0);
    static_assert(kBrickBuildingMinFloors >= 2 && kBrickBuildingMaxFloors >= kBrickBuildingMinFloors);
    static_assert(kBrickBuildingGap > 0 && kBrickBuildingSetback >= 0 && kBrickBuildingRoofBandHeight >= 0);
    static_assert(kStreetBuildingChance >= 0 && kStreetBuildingChance <= 1);
    static_assert(kStreetNearSidewalkChance >= 0 && kStreetNearSidewalkChance <= 1);
    static_assert(kStreetBrickChance >= 0 && kStreetBrickChance <= 1);
    static_assert(kStreetExtraSetbackMin >= 0 && kStreetExtraSetbackMax >= kStreetExtraSetbackMin);
    constexpr int kBuildingsPerSide = 4;
    constexpr float buildingSides[] = {-1.0f, 1.0f};
    const float brickFloorHeight = kBrickFacadeTileWidth / assets_.texture(TextureId::BrickWindow).aspect();
    constexpr int floorVariants = kBrickBuildingMaxFloors - kBrickBuildingMinFloors + 1;
    constexpr float nearZ = -100, farZ = 12;
    buildings_.clear();
    const int firstI = static_cast<int>(std::floor((roadScroll - farZ) / buildingSpacing));
    const int lastI = static_cast<int>(std::ceil((roadScroll - nearZ) / buildingSpacing));

    for (float side : buildingSides) {
        const unsigned int sideIndex = side < 0.0f ? 0u : 1u;

        for (int b = 0; b < kBuildingsPerSide; ++b) {
            for (int i = firstI; i <= lastI; ++i) {
                const unsigned int lotSeed = streetLotSeed(i, side);
                const bool streetBuilding = hasStreetBuilding(i, side);
                if ((b == 0 && !streetBuilding) || (b < kParkBuildingCells && hasPocketPark(i, side))) {
                    continue;
                }
                const bool nearSidewalk = streetNearSidewalk(i, side);
                // Recess the whole lot, including its background columns, to keep every footprint clear.
                const float extraSetback = streetBuilding && !nearSidewalk
                                               ? std::lerp(kStreetExtraSetbackMin, kStreetExtraSetbackMax,
                                                           std::clamp(hashFloat(streetBlockSeed(i, side), 12) +
                                                                          (hashFloat(lotSeed, 12) - .5f) * .18f,
                                                                      0.0f, 1.0f))
                                               : 0;
                const unsigned int seed = lotSeed + static_cast<unsigned int>(b) * 353u;

                const float baseWidth = 1.6f + hashFloat(seed, 0) * 0.7f;
                const float roll = hashFloat(seed, 1);
                const bool brick = streetBrick(i, side, b);
                float h;
                float wFactor;
                if (brick) {
                    const int floorIndex =
                        std::min(floorVariants - 1,
                                 static_cast<int>(hashFloat(streetBlockSeed(i, side), 30 + b) * floorVariants));
                    h = (kBrickBuildingMinFloors + floorIndex) * brickFloorHeight + kBrickBuildingRoofBandHeight;
                    wFactor = 1;
                } else {
                    const bool tall = roll >= .85f;
                    const float variation = std::clamp(
                        hashFloat(streetBlockSeed(i, side), 35 + b) + (hashFloat(seed, 5) - .5f) * .2f, 0.0f, 1.0f);
                    h = tall ? 17 + variation * 8 : 11 + variation * 4;
                    wFactor = tall ? 1.75f : 1.45f;
                }
                const float w = brick ? brickWidth : baseWidth * wFactor;
                const float depthFactor = 1.0f + (wFactor - 1.0f) * 0.8f;
                const float d = brick ? brickDepth : (2.5f + hashFloat(seed, 2) * 4.5f) * depthFactor;

                const float cellCenterX =
                    buildingCellStartX + (static_cast<float>(b) + 0.5f) * buildingCellWidth + extraSetback;
                const float xJitterMax = std::max(0.05f, (buildingCellWidth - w) * 0.5f - 0.1f);
                const float zJitterMax = std::max(0.0f, 5.5f - d * 0.5f);
                const float zJitter = brick ? 0 : (hashFloat(seed, 4) - .5f) * 2 * zJitterMax;
                const float xJitter = brick ? 0 : (hashFloat(seed, 3) - .5f) * 2 * xJitterMax;
                const float bz = roadScroll - (static_cast<float>(i) * buildingSpacing + zJitter);
                const float bx = side * (cellCenterX + xJitter) + track_.offset(bz);

                const float fade = std::clamp((bz - nearZ) / 42, 0.f, 1.f);
                if (fade <= 0)
                    continue;
                buildings_.push_back(
                    {bx, h * .5f - .08f - track_.drop(bz), bz, w, h, d, brick, fade, side, b == 0, lotSeed,
                     (static_cast<std::uint64_t>(static_cast<std::uint32_t>(i)) << 32) |
                         (static_cast<std::uint64_t>(sideIndex) << 16) | (static_cast<std::uint64_t>(b) << 8)});
            }
        }
    }

    // Emit faces in a stable order. Low ID bits distinguish the four walls within a lot.
    for (const auto& b : buildings_) {
        const float x = b.x, y = b.y, z = b.z, w = b.width, h = b.height, d = b.depth;
        if (b.brick && b.streetAccess)
            addBrickGarden(b.side, b.side * (x - track_.offset(z)) - w * .5f, z, d, b.seed);

        const auto wall = [&](Face face, unsigned index) {
            const auto id = b.reflectionId | index;
            const bool facesStreet = face.normal.x == -b.side;
            face.secondaryReflection = !facesStreet;
            if (b.brick) {
                addBrickFacade(face, b.fade, facesStreet || face.normal.z > 0, facesStreet && b.streetAccess, id);
            } else {
                addBuildingQuad(TextureId::Skyscraper, face, b.fade, id);
            }
        };
        wall({x, y, z + d * .5f, w, h, {0, 0, 1}}, 1);
        wall({x, y, z - d * .5f, w, h, {0, 0, -1}}, 2);
        wall({x + w * .5f, y, z, d, h, {1, 0, 0}}, 3);
        wall({x - w * .5f, y, z, d, h, {-1, 0, 0}}, 4);
    }
    for (const auto& b : buildings_) {
        const float top = b.height - .08f - track_.drop(b.z);
        addBuildingQuad(TextureId::BuildingTop, {b.x, top, b.z, b.width, b.depth, {0, 1, 0}}, b.fade, b.reflectionId);
    }
}

Quad& WorldScene::addBuildingQuad(TextureId id, const Face& face, float fade, std::uint64_t reflectionId, Vec2 tiles) {
    const auto rotation = face.normal.x != 0   ? rotateY(kPi * .5f)
                          : face.normal.y != 0 ? rotateX(kPi * .5f)
                                               : identity();
    Quad quad;
    quad.model =
        multiply(translation({face.x, face.y, face.z}), multiply(rotation, scale({face.width, face.height, 1})));
    quad.texture = &assets_.texture(id);
    quad.materialTextures = assets_.materialTextures(id);
    quad.surfaceMaterial = {1, quad.materialTextures.glass || id == TextureId::BrickDoor ? 1.f : 0.f, 1};
    quad.normal = face.normal;
    quad.textureScale = tiles;
    quad.worldSize = {face.width, face.height};
    quad.haze = 1 - fade;
    quad.buildingSurface = true;
    quad.oneSided = true;
    quad.skyscraperWindows = id == TextureId::Skyscraper;
    quad.reflectionId = id == TextureId::BuildingTop ? 0 : reflectionId;
    quad.reflectionGroupId = (reflectionId & ~std::uint64_t{255}) | 128;
    quad.secondaryReflection = face.secondaryReflection;
    // Street windows mostly see the opposite sidewalk. End walls look into the next lot.
    quad.windowMaterial.reflectionDepth = face.secondaryReflection ? buildingSpacing * .5f : 2 * sidewalkHalfWidth;
    return std::get<Quad>(scene_.objects.emplace_back(quad));
}

void WorldScene::addBrickFacade(const Face& face, float fade, bool windows, bool door, std::uint64_t reflectionId) {
    static_assert(kBrickFacadeTileWidth > 0);
    const float aspect = assets_.texture(TextureId::BrickWindow).aspect();
    // Fit at least one complete source tile even on the smallest single-story building.
    const float tileWidth = std::min({kBrickFacadeTileWidth, face.width, face.height * aspect});
    const float tileHeight = tileWidth / aspect;
    const int columns = std::max(1, static_cast<int>(std::floor(face.width / tileWidth + .0001f)));
    const int rows = std::max(1, static_cast<int>(std::floor(face.height / tileHeight + .0001f)));
    const float panelWidth = std::min(face.width, columns * tileWidth);
    const float baseY = face.y - face.height * .5f;
    const auto patch = [&](TextureId id, float left, float bottom, float width, float height) {
        if (width <= .0001f || height <= .0001f) {
            return;
        }
        Face part = face;
        const float horizontal = left + width * .5f;
        if (face.normal.x != 0) {
            part.z -= horizontal; // rotateY(+90) maps local +X to world -Z.
        } else {
            part.x += horizontal;
        }
        part.y = baseY + bottom + height * .5f;
        part.width = width;
        part.height = height;
        auto& quad = addBuildingQuad(id, part, fade, reflectionId, {width / tileWidth, height / tileHeight});
        if (id == TextureId::BrickWall) {
            quad.textureOffset = {(left + panelWidth * .5f) / tileWidth, bottom / tileHeight};
        }
        quad.facadeVerticalRange = {bottom / face.height, (bottom + height) / face.height};
    };
    const float halfWidth = face.width * .5f;
    if (!windows) {
        patch(TextureId::BrickWall, -halfWidth, 0, face.width, face.height);
        return;
    }
    const float firstWindowY = door ? tileHeight : 0;
    patch(TextureId::BrickWindow, -panelWidth * .5f, firstWindowY, panelWidth, rows * tileHeight - firstWindowY);
    if (door) {
        sidewalkAccess_.push_back(
            {-face.normal.x, face.z,
             hashSeed(static_cast<unsigned int>(reflectionId >> 32) ^ static_cast<unsigned int>(reflectionId)), false});
        // Only an accessible street-facing facade gets an entrance, never a repeating door row.
        patch(TextureId::BrickDoor, -tileWidth * .5f, 0, tileWidth, tileHeight);
        const float flankWidth = (face.width - tileWidth) * .5f;
        patch(TextureId::BrickWall, -halfWidth, 0, flankWidth, tileHeight);
        patch(TextureId::BrickWall, tileWidth * .5f, 0, flankWidth, tileHeight);
    }
    const float margin = (face.width - panelWidth) * .5f;
    patch(TextureId::BrickWall, -halfWidth, firstWindowY, margin, face.height - firstWindowY);
    patch(TextureId::BrickWall, panelWidth * .5f, firstWindowY, margin, face.height - firstWindowY);
    patch(TextureId::BrickWall, -panelWidth * .5f, rows * tileHeight, panelWidth, face.height - rows * tileHeight);
}

} // namespace game
