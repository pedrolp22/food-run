#pragma once

#include "engine/graphics/Model.h"
#include "engine/graphics/SpriteOutline.h"
#include "game/Entities.h"
#include <array>
#include <filesystem>

namespace game {
enum class TextureId {
    Road,
    Skyscraper,
    Water,
    Salad,
    Salmon,
    Soda,
    Burger,
    Fries,
    Sidewalk,
    BuildingTop,
    Cloud1,
    Cloud2,
    Cloud3,
    BrickWindow,
    BrickWall,
    BrickDoor,
    Grass,
    Fence,
    Leaf,
    Moon,
    ConcreteTiles,
    HeartRed,
    HeartLost,
    PointsStar,
    Count
};
enum class ModelId { Cone, Barrier, TrashCan, Bench, Tree, StreetLamp, PlayerCat, Count };
// The game's asset catalog; the graphics library knows no asset names or game rules.
class GameAssets {
  public:
    explicit GameAssets(const std::filesystem::path& root, bool mipmapped = true);
    const engine::graphics::Texture& texture(TextureId id) const;
    const engine::graphics::Mesh& spriteMesh(TextureId id) const;
    const engine::graphics::SpriteOutline& spriteOutline(TextureId id) const;
    const engine::graphics::Model& model(ModelId id) const;
    engine::graphics::MaterialTextures materialTextures(TextureId id) const;
    struct Collectible {
        const engine::graphics::Texture& texture;
        const engine::graphics::Mesh& mesh;
        const engine::graphics::SpriteOutline& outline;
    };
    Collectible collectible(const Entity& entity) const;

  private:
    struct TextureAsset {
        engine::graphics::Texture color, surface, normal, glass;
        engine::graphics::Mesh mesh;
        engine::graphics::SpriteOutline outline;
    };
    std::array<TextureAsset, static_cast<std::size_t>(TextureId::Count)> textures_;
    std::array<engine::graphics::Model, static_cast<std::size_t>(ModelId::Count)> models_;
};
} // namespace game
