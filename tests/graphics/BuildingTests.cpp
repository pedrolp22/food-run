#include "WorldChecks.h"
#include "game/GameConfig.h"
#include <cmath>
#include <limits>

namespace graphics_test {
using namespace engine::graphics;

void buildingShaderChecks(const game::GameAssets& assets, game::WorldScene& world, float scroll) {
    const auto& scene = world.build({.roadScroll = scroll, .time = 2});
    const auto& skyscraper = assets.texture(game::TextureId::Skyscraper);
    const auto& roof = assets.texture(game::TextureId::BuildingTop);
    int walls = 0;
    int roofs = 0;
    std::vector<const Quad*> roofQuads;
    for (const auto& object : scene.objects) {
        if (const auto* quad = std::get_if<Quad>(&object)) {
            if (quad->texture == &skyscraper) {
                CHECK(quad->skyscraperWindows);
                CHECK(quad->buildingSurface && quad->opacity == 1);
                CHECK(quad->haze >= 0 && quad->haze <= 1);
                CHECK(!skyscraper.repeats());
                CHECK(quad->textureScale.x == 1 && quad->textureScale.y == 1);
                CHECK(quad->textureOffset.x == 0 && quad->textureOffset.y == 0);
                const auto maps = assets.materialTextures(game::TextureId::Skyscraper);
                CHECK(quad->materialTextures.properties == maps.properties && maps.properties);
                CHECK(quad->materialTextures.normal == maps.normal && maps.normal);
                CHECK(quad->materialTextures.glass == maps.glass && maps.glass);
                CHECK(quad->surfaceMaterial.roughness == 1 && quad->surfaceMaterial.metallic == 1);
                ++walls;
            } else if (quad->texture == &roof) {
                CHECK(quad->normal.y > 0.5f); // Textured top face, not a flat-color roof.
                CHECK(quad->buildingSurface && !quad->skyscraperWindows && quad->opacity == 1);
                roofQuads.push_back(quad);
                ++roofs;
            }
        }
    }
    CHECK(walls > 0 && roofs > 0);
    CHECK(walls % 4 == 0); // All four vertical sides use the complete facade.
    for (std::size_t i = 0; i < roofQuads.size(); ++i) {
        for (std::size_t j = i + 1; j < roofQuads.size(); ++j) {
            const auto& a = *roofQuads[i];
            const auto& b = *roofQuads[j];
            const float xDistance = std::abs(a.model.values[12] - b.model.values[12]);
            const float zDistance = std::abs(a.model.values[14] - b.model.values[14]);
            CHECK(xDistance >= (a.worldSize.x + b.worldSize.x) * .5f ||
                  zDistance >= (a.worldSize.y + b.worldSize.y) * .5f);
        }
    }
    int brickWindows = 0, brickWalls = 0, brickDoors = 0;
    std::vector<int> doorsPerRoof(roofQuads.size());
    std::array<std::vector<const Quad*>, 2> streetRows;
    bool nearEntrance = false, recessedEntrance = false, frontageGap = false;
    const engine::math::TrackCurve track(
        {GameConfig::kWorldCurvature, GameConfig::kRoadSway, -5, 24, GameConfig::kLaneStartZ});
    for (const auto& object : scene.objects) {
        const auto* quad = std::get_if<Quad>(&object);
        if (!quad) {
            continue;
        }
        if (quad->skyscraperWindows || quad->materialTextures.glass) {
            const float x = quad->center().x - track.offset(quad->center().z);
            CHECK(quad->secondaryReflection == (quad->normal.x * x >= 0));
        }
        if (quad->buildingSurface && !quad->skyscraperWindows && quad->normal.y == 0)
            CHECK(quad->texture == &assets.texture(game::TextureId::BrickWall) ||
                  quad->texture == &assets.texture(game::TextureId::BrickWindow) ||
                  quad->texture == &assets.texture(game::TextureId::BrickDoor));
        for (auto id : {game::TextureId::BrickWindow, game::TextureId::BrickWall, game::TextureId::BrickDoor}) {
            const auto& texture = assets.texture(id);
            if (quad->texture != &texture) {
                continue;
            }
            const auto maps = assets.materialTextures(id);
            CHECK(quad->buildingSurface && !quad->skyscraperWindows && quad->opacity == 1);
            CHECK(quad->materialTextures.properties == maps.properties && maps.properties);
            CHECK(quad->materialTextures.normal == maps.normal && maps.normal);
            CHECK(quad->facadeVerticalRange.x >= 0 && quad->facadeVerticalRange.y <= 1.0001f);
            CHECK(quad->facadeVerticalRange.y > quad->facadeVerticalRange.x);
            const float floorHeight =
                GameConfig::kBrickFacadeTileWidth / assets.texture(game::TextureId::BrickWindow).aspect();
            const float facadeHeight = quad->worldSize.y / (quad->facadeVerticalRange.y - quad->facadeVerticalRange.x);
            const float floors = (facadeHeight - GameConfig::kBrickBuildingRoofBandHeight) / floorHeight;
            CHECK(near(floors, std::round(floors), .001f)); // Whole floors with aligned window rows.
            CHECK(floors >= GameConfig::kBrickBuildingMinFloors - .001f &&
                  floors <= GameConfig::kBrickBuildingMaxFloors + .001f);
            CHECK(quad->surfaceMaterial.roughness == 1 && quad->surfaceMaterial.reflectivity == 1);
            if (id == game::TextureId::BrickWall) {
                CHECK(texture.repeats() && !maps.glass && quad->surfaceMaterial.metallic == 0);
                ++brickWalls;
                continue;
            }
            CHECK(near(quad->textureScale.x, std::round(quad->textureScale.x)));
            CHECK(near(quad->textureScale.y, std::round(quad->textureScale.y)));
            CHECK(near((quad->worldSize.x / quad->textureScale.x) / (quad->worldSize.y / quad->textureScale.y),
                       texture.aspect()));
            CHECK(quad->textureOffset.x == 0 && quad->textureOffset.y == 0);
            CHECK(quad->surfaceMaterial.metallic == 1);
            if (id == game::TextureId::BrickWindow) {
                CHECK(texture.repeats() && maps.glass && quad->windowMaterial.worldReflections);
                ++brickWindows;
                continue;
            }
            CHECK(!texture.repeats() && !maps.glass);
            CHECK(near(quad->textureScale.x, 1) && near(quad->textureScale.y, 1));
            CHECK(quad->facadeVerticalRange.x == 0); // Entrances never float above the ground floor.
            bool foundRoof = false;
            for (std::size_t i = 0; i < roofQuads.size(); ++i) {
                const auto& roof = *roofQuads[i];
                const float innerSide = roof.model.values[12] + quad->normal.x * roof.worldSize.x * .5f;
                if (!near(quad->model.values[12], innerSide, .0001f) ||
                    !near(quad->model.values[14], roof.model.values[14], .0001f)) {
                    continue;
                }
                CHECK(quad->normal.x * roof.model.values[12] < 0); // Entrance faces the street.
                CHECK(quad->worldSize.x <= roof.worldSize.y + .0001f);
                const float buildingHeight = quad->worldSize.y / quad->facadeVerticalRange.y;
                CHECK(near(quad->model.values[13] - quad->worldSize.y * .5f + buildingHeight, roof.model.values[13],
                           .0001f));
                CHECK(++doorsPerRoof[i] == 1); // One centered door on the accessible facade only.
                CHECK(near(roof.worldSize.x, GameConfig::kBrickFacadeTileWidth * GameConfig::kBrickBuildingWidthTiles));
                CHECK(near(roof.worldSize.y, GameConfig::kBrickFacadeTileWidth * GameConfig::kBrickBuildingDepthTiles));
                const float entranceX = quad->model.values[12] - track.offset(quad->model.values[14]);
                const float sidewalkEdge =
                    (GameConfig::kLanePositions.back() - GameConfig::kLanePositions.front() + 1.85f) * .5f + 1.1f;
                const float extra = std::abs(entranceX) - sidewalkEdge - GameConfig::kBrickBuildingSetback;
                CHECK(near(extra, 0, .0001f) || (extra >= GameConfig::kStreetExtraSetbackMin - .0001f &&
                                                 extra <= GameConfig::kStreetExtraSetbackMax + .0001f));
                nearEntrance = nearEntrance || near(extra, 0, .0001f);
                recessedEntrance = recessedEntrance || extra > GameConfig::kStreetExtraSetbackMin - .0001f;
                streetRows[quad->normal.x > 0 ? 0 : 1].push_back(&roof);
                foundRoof = true;
                break;
            }
            CHECK(foundRoof);
            ++brickDoors;
        }
    }
    CHECK(brickWindows > 0 && brickWalls > 0 && brickDoors > 0);
    for (auto& row : streetRows) {
        std::sort(row.begin(), row.end(),
                  [](const auto* a, const auto* b) { return a->model.values[14] < b->model.values[14]; });
        CHECK(row.size() >= 2);
        const float spacing = std::max(12.0f, GameConfig::kBrickFacadeTileWidth * GameConfig::kBrickBuildingDepthTiles +
                                                  GameConfig::kBrickBuildingGap);
        for (std::size_t i = 1; i < row.size(); ++i) {
            const float distance = row[i]->model.values[14] - row[i - 1]->model.values[14];
            CHECK(near(distance / spacing, std::round(distance / spacing), .0001f)); // Gaps retain stable lots.
            frontageGap = frontageGap || distance > spacing * 1.5f;
            CHECK(distance - (row[i]->worldSize.y + row[i - 1]->worldSize.y) * .5f >=
                  GameConfig::kBrickBuildingGap - .0001f);
        }
    }
    CHECK(nearEntrance && recessedEntrance && frontageGap); // Close buildings, forecourts and frontage gaps.
}
} // namespace graphics_test
