#include "game/GameAssets.h"
#include "game/GameConfig.h"
#include "game/PlayerCharacter.h"

namespace game {
using namespace engine::graphics;
namespace {
struct TextureSpec {
    TextureId id;
    const char* file;
    bool repeat;
    bool materialDetail = false;
};
struct ModelSpec {
    ModelId id;
    const char* file;
    float height;
};
constexpr std::array textures = {
    TextureSpec{TextureId::Road, "textures/road.png", true, true},
    TextureSpec{TextureId::Skyscraper, "textures/skyscraper/skyscraper.png", false, true},
    TextureSpec{TextureId::Water, "textures/collectibles/water.png", false},
    TextureSpec{TextureId::Salad, "textures/collectibles/salad.png", false},
    TextureSpec{TextureId::Salmon, "textures/collectibles/salmon.png", false},
    TextureSpec{TextureId::Soda, "textures/collectibles/soda.png", false},
    TextureSpec{TextureId::Burger, "textures/collectibles/burger.png", false},
    TextureSpec{TextureId::Fries, "textures/collectibles/fries.png", false},
    TextureSpec{TextureId::Sidewalk, "textures/sidewalk.png", true, true},
    TextureSpec{TextureId::ConcreteTiles, "textures/concretetiles.png", true, true},
    TextureSpec{TextureId::BuildingTop, "textures/skyscraper/building_top.png", false, true},
    TextureSpec{TextureId::Cloud1, "textures/sky/cloud1.png", false},
    TextureSpec{TextureId::Cloud2, "textures/sky/cloud2.png", false},
    TextureSpec{TextureId::Cloud3, "textures/sky/cloud3.png", false},
    TextureSpec{TextureId::BrickWindow, "textures/brick_building/brick_building_window.png", true, true},
    TextureSpec{TextureId::BrickWall, "textures/brick_building/brick_building_wall.png", true, true},
    TextureSpec{TextureId::BrickDoor, "textures/brick_building/brick_building_door.png", false, true},
    TextureSpec{TextureId::Grass, "textures/grassy/grass.png", true, true},
    TextureSpec{TextureId::Fence, "textures/grassy/spikedfence_decor.png", true, true},
    TextureSpec{TextureId::Leaf, "textures/grassy/leaf.png", false, true},
    TextureSpec{TextureId::Moon, "textures/sky/moon.png", false},
    TextureSpec{TextureId::HeartRed, "textures/ui/heart-red.png", false},
    TextureSpec{TextureId::HeartLost, "textures/ui/heart-lost.png", false},
    TextureSpec{TextureId::PointsStar, "textures/ui/points-star.png", false}};
constexpr std::array models = {ModelSpec{ModelId::Cone, "traffic_cone/scene.gltf", 1.0f},
                               ModelSpec{ModelId::Barrier, "barrier/scene.gltf", 0.9f},
                               ModelSpec{ModelId::TrashCan, "trash_can/scene.gltf", 0.75f},
                               ModelSpec{ModelId::Bench, "bench/scene.gltf", 0.7f},
                               ModelSpec{ModelId::Tree, "tree/scene.gltf", 1.0f},
                               ModelSpec{ModelId::StreetLamp, "street_lamp/scene.gltf", 1.0f},
                               ModelSpec{ModelId::PlayerCat, "gato/gato.gltf", GameConfig::kPlayerModelHeight}};
static_assert(textures.size() == static_cast<std::size_t>(TextureId::Count));
static_assert(models.size() == static_cast<std::size_t>(ModelId::Count));
TextureId collectibleTexture(const Entity& entity) {
    constexpr TextureId slow[] = {TextureId::Soda, TextureId::Burger, TextureId::Fries};
    constexpr TextureId score[] = {TextureId::Water, TextureId::Salad, TextureId::Salmon};
    const auto index = static_cast<unsigned int>(entity.textureIndex) % 3;
    return entity.type == EntityType::SlowCollectible ? slow[index] : score[index];
}
} // namespace
GameAssets::GameAssets(const std::filesystem::path& root, bool mipmapped) {
    for (const auto& asset : textures) {
        auto& image = textures_.at(static_cast<std::size_t>(asset.id));
        const bool collectible = asset.id >= TextureId::Water && asset.id <= TextureId::Fries;
        const bool hudIcon =
            asset.id == TextureId::HeartRed || asset.id == TextureId::HeartLost || asset.id == TextureId::PointsStar;
        const bool skyTexture =
            asset.id == TextureId::Moon || (asset.id >= TextureId::Cloud1 && asset.id <= TextureId::Cloud3);
        const auto filter = !mipmapped || skyTexture || hudIcon || asset.id == TextureId::Leaf ? TextureFilter::Nearest
                            : asset.materialDetail ? TextureFilter::Trilinear
                                                   : TextureFilter::Mipmapped;
        image.color = Texture(root / asset.file, {filter, asset.repeat, true, collectible || hudIcon});
        if (asset.materialDetail) {
            const auto stem = std::filesystem::path(asset.file).stem().string();
            const auto map = [&](const char* suffix) {
                return Texture(root / "materials" / (stem + suffix), {TextureFilter::Trilinear, asset.repeat, true});
            };
            image.surface = map("_surface.png");
            image.normal = map("_normal.png");
            if (asset.id == TextureId::Skyscraper || asset.id == TextureId::BrickWindow)
                image.glass = map("_glass.png");
        }
        if (collectible || hudIcon)
            image.mesh = makeSpriteMesh(image.color);
        if (collectible) {
            // Stray alpha pixels in food photos should not emit separate little ripple rings.
            image.outline = SpriteOutline(image.color, GameConfig::kCollectibleRippleRadiusPixels, true);
        }
        if (asset.id == TextureId::HeartRed || asset.id == TextureId::PointsStar)
            image.outline = SpriteOutline(image.color, 5);
    }
    for (const auto& asset : models) {
        auto data = engine::assets::loadGltf(root / "models" / asset.file, asset.height);
        if (asset.id == ModelId::PlayerCat)
            preparePlayerModel(data);
        for (auto& primitive : data.primitives) {
            auto& material = primitive.material;
            if (material.baseTexture.empty())
                continue;
            const auto companion = [&](const char* suffix) {
                return material.baseTexture.parent_path() / (material.baseTexture.stem().string() + suffix);
            };
            const auto surface = companion("_surface.png");
            if (material.metallicRoughnessTexture.empty() && std::filesystem::exists(surface)) {
                material.metallicRoughnessTexture = surface;
                material.packedReflectivity = true;
                if (material.occlusionTexture.empty())
                    material.occlusionTexture = surface;
            }
            const auto normal = companion("_normal.png");
            if (material.normalTexture.empty() && std::filesystem::exists(normal)) {
                material.normalTexture = normal;
                if (asset.id == ModelId::Tree)
                    material.normalScale = GameConfig::kTreeNormalScale;
            }
        }
        models_[static_cast<std::size_t>(asset.id)] = Model(data);
    }
}
const Texture& GameAssets::texture(TextureId id) const {
    return textures_.at(static_cast<std::size_t>(id)).color;
}
const Mesh& GameAssets::spriteMesh(TextureId id) const {
    return textures_.at(static_cast<std::size_t>(id)).mesh;
}
const SpriteOutline& GameAssets::spriteOutline(TextureId id) const {
    return textures_.at(static_cast<std::size_t>(id)).outline;
}
const Model& GameAssets::model(ModelId id) const {
    return models_.at(static_cast<std::size_t>(id));
}
MaterialTextures GameAssets::materialTextures(TextureId id) const {
    const auto& image = textures_.at(static_cast<std::size_t>(id));
    const auto* properties = image.surface.id() ? &image.surface : nullptr;
    return {.properties = properties,
            .normal = image.normal.id() ? &image.normal : nullptr,
            .occlusion = properties,
            .normalScale = id == TextureId::Grass   ? GameConfig::kGrassNormalScale
                           : id == TextureId::Fence ? GameConfig::kFenceNormalScale
                           : id == TextureId::Leaf  ? GameConfig::kLeafNormalScale
                                                    : 1,
            .packedReflectivity = true,
            .glass = image.glass.id() ? &image.glass : nullptr};
}
GameAssets::Collectible GameAssets::collectible(const Entity& entity) const {
    const auto& image = textures_.at(static_cast<std::size_t>(collectibleTexture(entity)));
    return {image.color, image.mesh, image.outline};
}
} // namespace game
