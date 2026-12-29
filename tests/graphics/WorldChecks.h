#pragma once

#include "GraphicsTestSupport.h"
#include "game/WorldScene.h"

namespace graphics_test {
using engine::graphics::Texture;
void sceneryChecks(const game::GameAssets& assets, game::WorldScene& world, Size size);
void skyCycleChecks(const game::GameAssets& assets, game::WorldScene& world, Size size);
void streetLampChecks(const game::GameAssets& assets, game::WorldScene& world, Size size);
void collectibleChecks(const game::GameAssets& assets, game::WorldScene& world, SceneRenderer& renderer, Size size);
void spriteDitherChecks(const game::GameAssets& assets, Size size);
void collectionBurstChecks(game::WorldScene& world, SceneRenderer& renderer, Size size);
void buildingShaderChecks(const game::GameAssets& assets, game::WorldScene& world, float scroll);
void skyCloudChecks(Size size);
void skyPanoramaChecks(const Texture& skybox, Size size);
void texturedSkyChecks(const game::GameAssets& assets, game::WorldScene& world, const Texture& skybox, Size size);
void buildingMaterialChecks(const game::GameAssets& assets, Size size);
void streetMaterialChecks(const game::GameAssets& assets, game::WorldScene& world, Size size);
void surfaceDetailChecks(const game::GameAssets& assets, Size size);
void gameReflectionChecks(const game::GameAssets& assets, game::WorldScene& world, Size size);
void streetBumpChecks(const game::GameAssets& assets, Size size);
void sidewalkSamplingChecks(const game::GameAssets& assets, game::WorldScene& world, Size size);
void shadowEdgeChecks(Size size);
void ditheredShadowChecks(const game::GameAssets& assets, Size size);
void subdivisionChecks(const game::GameAssets& assets, Size size);
} // namespace graphics_test
