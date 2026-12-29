#pragma once

#include "engine/assets/GltfLoader.h"
#include "engine/assets/SpriteGeometry.h"
#include "engine/graphics/Scene.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string_view>

namespace app {
struct MenuTextLine {
    std::string_view text;
    float pixelSize;
    float centerY;
    float centerX = 0;
};

constexpr float textHalfWidth(std::string_view text, float pixelSize) {
    return (static_cast<float>(text.size()) * 6 - 1) * pixelSize * .5f;
}

inline constexpr std::array<std::uint8_t, 3> kDeveloperMatte = {69, 40, 60};
// Places a view-aligned layer whose vertical bounds are -1 to 1.
engine::math::Mat4 foregroundTransform(const engine::graphics::Camera& camera);
engine::assets::ModelData makeMenuLettering(std::span<const MenuTextLine> lines);
engine::assets::ModelData makeMenuLettering(std::string_view label, float pixelSize);
engine::assets::ModelData makeControlsHelpText();
engine::assets::ModelData makeGameOverPanel();
engine::assets::ModelData makeDeveloperIcon(const engine::assets::SpriteGeometry& geometry,
                                            const std::filesystem::path& path);
engine::assets::ModelData makeMenuCursor();
} // namespace app
