#pragma once

#include "engine/graphics/Scene.h"
#include "engine/math/TrackCurve.h"
#include "game/GameAssets.h"
#include "game/PlayerCharacter.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace game {
// The menu and the first transition frame must use the same aspect-dependent camera.
engine::graphics::Camera menuCamera(float aspect);
// Views into the simulation are read only for the duration of build().
struct WorldFrame {
    float playerX = 0;
    float roadScroll = 0;
    float time = 0;
    std::span<const Entity> entities{};
    std::span<const CollectEffect> effects{};
    float effectRemainder = 0;
    float movementRemainder = 0; // Fractional simulation time used to present scenery and entity positions.
    float nightBlend = 0;
    float playerSpeed = 0;
    float cameraBlend = 1;
    float aspect = 1;
    GameOverReason deathReason = GameOverReason::None;
    float deathProgress = 0;
};

// Builds game scenery once per frame. It never issues GL calls or owns a graphics context.
class WorldScene {
  public:
    explicit WorldScene(const GameAssets& assets);
    void setFoliageParticles(bool enabled);
    // Append overlays to the returned scene before rendering. The next build reuses its storage.
    engine::graphics::Scene& build(const WorldFrame& frame = {});

  private:
    struct Building {
        float x, y, z, width, height, depth;
        bool brick;
        float fade, side;
        bool streetAccess;
        unsigned int seed;
        std::uint64_t reflectionId;
    };
    std::vector<Building> buildings_;
    struct Face {
        float x, y, z, width, height;
        engine::math::Vec3 normal;
        bool secondaryReflection = false;
    };
    void updateView(const WorldFrame& frame, float cameraBlend);
    void addPlayer(const WorldFrame& frame, float cameraBlend);
    void addGround(float scroll);
    void addBuildings(float scroll);
    void addBrickFacade(const Face& face, float fade, bool windows, bool door, std::uint64_t reflectionId);
    engine::graphics::Quad& addBuildingQuad(TextureId texture, const Face& face, float fade, std::uint64_t reflectionId,
                                            engine::math::Vec2 tiles = {1, 1});
    void addSidewalk(float scroll);
    void addParks(float scroll);
    void addBrickGarden(float side, float facadeX, float centerZ, float depth, unsigned int seed);
    struct GrassLayout {
        std::function<bool(int, int)> occupied;
        std::vector<int> entrances;
        engine::math::Vec2 textureOffset;
    };
    void addGrassPatch(float side, float innerX, float startZ, int columns, int rows, unsigned int seed, bool notched,
                       bool fenced, bool entrance, std::optional<engine::math::Vec2> buildingWall = std::nullopt,
                       const GrassLayout* layout = nullptr);
    void addLeaves(float playerX, float scroll);
    struct TreeEmitter {
        std::uint64_t id;
        engine::math::Vec3 position;
        float height;
        unsigned int seed;
    };
    struct LiftedLeaf {
        float time;
        float baseZ;
        float speed;
    };
    std::vector<TreeEmitter> trees_;
    std::unordered_map<std::uint64_t, LiftedLeaf> liftedLeaves_;
    float previousLeafTime_ = -1;
    float previousLeafScroll_ = 0;
    float previousLeafPlayerX_ = 0;
    bool foliageParticles_ = true;
    void addDecor();
    void addStreetLamps(float scroll);
    std::vector<engine::math::Vec3> lampPosts_;
    struct SidewalkAccess {
        float side, z;
        unsigned int seed;
        bool park;
    };
    std::vector<SidewalkAccess> sidewalkAccess_;
    void addEntities(std::span<const Entity> entities, float travel);
    void addEffect(const CollectEffect& effect, float effectRemainder);
    engine::graphics::Sprite makeCollectibleSprite(const Entity& entity, float animationTime) const;
    const GameAssets& assets_;
    PlayerCharacter player_;
    engine::math::TrackCurve track_;
    engine::graphics::Scene scene_;
};
} // namespace game
