#pragma once

#include "engine/graphics/Model.h"
#include "engine/graphics/Types.h"
#include <array>

namespace engine::graphics {
struct Scene;
}
namespace game {
class GameAssets;
struct GameState;
} // namespace game

namespace app {
class Menu;
struct PlayFrame;

class Hud {
  public:
    explicit Hud(const game::GameAssets& assets);
    void append(engine::graphics::Scene& scene, const game::GameState& state, const PlayFrame& frame,
                engine::graphics::Size drawable, Menu& menu);

  private:
    const game::GameAssets& assets_;
    std::array<engine::graphics::Mesh, 2> brokenHeart_;
    engine::graphics::Model controlsHelp_, gameOverPanel_;
    engine::graphics::Model scoreLabel_, foodLabel_;
    std::array<engine::graphics::Model, 11> counterGlyphs_;
};
} // namespace app
