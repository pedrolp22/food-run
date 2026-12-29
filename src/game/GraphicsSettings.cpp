#include "game/GraphicsSettings.h"
#include "game/GameConfig.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#ifdef _WIN32
#include <windows.h>
#endif

namespace game {
namespace {
struct Flag {
    const char* key;
    bool GraphicsSettings::* member;
};
constexpr Flag flags[] = {{"ambient_occlusion", &GraphicsSettings::ambientOcclusion},
                          {"material_detail", &GraphicsSettings::materialDetail},
                          {"foliage_particles", &GraphicsSettings::foliageParticles},
                          {"anti_aliasing", &GraphicsSettings::antiAliasing},
                          {"vsync", &GraphicsSettings::vsync},
                          {"retro_mode", &GraphicsSettings::retroMode},
                          {"dithered_shadows", &GraphicsSettings::ditheredShadows},
                          {"distance_fog", &GraphicsSettings::distanceFog}};
constexpr std::array presetNames = {"low", "medium", "high", "custom"};

std::string trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos)
        return {};
    return std::string(text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1));
}
const char* qualityName(GraphicsQuality quality) {
    constexpr std::array names = {"off", "low", "medium", "high"};
    return names[static_cast<int>(quality)];
}
GraphicsQuality parseQuality(const std::string& text, GraphicsQuality fallback) {
    for (auto quality : {GraphicsQuality::Off, GraphicsQuality::Low, GraphicsQuality::Medium, GraphicsQuality::High}) {
        if (text == qualityName(quality))
            return quality;
    }
    return fallback;
}
auto qualityValues(const GraphicsSettings& settings) {
    return std::tie(settings.renderScale, settings.shadows, settings.reflections, settings.ambientOcclusion,
                    settings.materialDetail, settings.foliageParticles, settings.antiAliasing);
}
} // namespace

engine::graphics::Size retroRasterFor(engine::graphics::Size drawable) {
    if (drawable.width <= 0 || drawable.height <= 0)
        return {};
    const float scale = std::min({1.f, float(GameConfig::kPsxMaxRasterWidth) / drawable.width,
                                  float(GameConfig::kPsxMaxRasterHeight) / drawable.height});
    return {std::max(1, int(std::lround(drawable.width * scale))),
            std::max(1, int(std::lround(drawable.height * scale)))};
}

void GraphicsSettings::applyPreset(GraphicsPreset preset) {
    if (preset == GraphicsPreset::Custom)
        return;
    const bool low = preset == GraphicsPreset::Low;
    const bool high = preset == GraphicsPreset::High;
    renderScale = low ? 50 : high ? 100 : 75;
    shadows = low ? GraphicsQuality::Off : high ? GraphicsQuality::High : GraphicsQuality::Medium;
    reflections = shadows;
    ambientOcclusion = !low;
    materialDetail = !low;
    foliageParticles = !low;
    antiAliasing = false;
}
GraphicsPreset GraphicsSettings::preset() const {
    for (const auto preset : {GraphicsPreset::Low, GraphicsPreset::Medium, GraphicsPreset::High}) {
        GraphicsSettings candidate;
        candidate.applyPreset(preset);
        if (qualityValues(*this) == qualityValues(candidate))
            return preset;
    }
    return GraphicsPreset::Custom;
}
engine::graphics::RenderSettings GraphicsSettings::renderSettings() const {
    engine::graphics::RenderSettings result;
    result.renderScale = renderScale / 100.0f;
    result.antiAliasing = antiAliasing;
    result.shadows = shadows != GraphicsQuality::Off;
    constexpr std::array shadowSizes = {1, 512, 1024, 2048};
    result.shadowMapSize = shadowSizes[static_cast<int>(shadows)];
    result.screenSpaceAmbientOcclusion = ambientOcclusion;
    result.outlineStrength = GameConfig::kGeometryOutlineStrength;
    result.outlineWidth = GameConfig::kGeometryOutlineWidth;
    result.celShadingStrength = GameConfig::kCelShadingStrength;
    result.materialDetail = materialDetail;
    result.foliageParticles = foliageParticles;
    struct ReflectionQuality {
        int cubeSize, planeSize, planes, distantSize, captureBudget, pixelBudget;
    };
    constexpr ReflectionQuality levels[] = {{0, 0, 0, 64, 1, 0},
                                            {64, 256, 1, 80, 2, 32'000},
                                            {64, 512, 1, 112, 3, 72'000},
                                            {128, 1024, 3, 160, 4, 152'000}};
    const auto level = levels[static_cast<int>(reflections)];
    result.worldReflectionMapSize = level.cubeSize;
    result.planarReflectionSize = level.planeSize;
    result.maxPlanarReflections = level.planes;
    result.distantPlanarReflectionSize = level.distantSize;
    result.maxPlanarUpdatesPerFrame = level.captureBudget;
    result.maxPlanarPixelsPerFrame = level.pixelBudget;
    result.distantPlanarReflectionUpdateSeconds = .032f;
    result.planarReflectionTransitionSeconds = .06f;
    result.retroDitherStrength = GameConfig::kPsxDitherStrength;
    result.psxDitheredShadows = ditheredShadows;
    result.psxDitheredShadowDarkness = GameConfig::kPsxDitheredShadowDarkness;
    result.psxDistanceFog = distanceFog;
    result.psxFogStart = GameConfig::kPsxFogStart;
    result.psxFogEnd = GameConfig::kPsxFogEnd;
    result.psxFogColor = {GameConfig::kPsxFogColor[0], GameConfig::kPsxFogColor[1], GameConfig::kPsxFogColor[2]};
    result.psxNightFogColor = {GameConfig::kPsxNightFogColor[0], GameConfig::kPsxNightFogColor[1],
                               GameConfig::kPsxNightFogColor[2]};
    result.psxFogFollowsSky = GameConfig::kPsxFogFollowsSky;
    return result;
}
GraphicsSettings GraphicsSettings::load(const std::filesystem::path& path) {
    GraphicsSettings result;
    std::ifstream input(path);
    std::map<std::string, std::string> values;
    for (std::string line; std::getline(input, line);) {
        const auto content = std::string_view(line).substr(0, line.find('#'));
        if (const auto equals = content.find('='); equals != std::string_view::npos)
            values[trim(content.substr(0, equals))] = trim(content.substr(equals + 1));
    }
    for (auto preset : {GraphicsPreset::Low, GraphicsPreset::Medium, GraphicsPreset::High}) {
        if (values["quality"] == presetNames[static_cast<int>(preset)])
            result.applyPreset(preset);
    }
    const auto& scale = values["render_scale"];
    if (scale == "50" || scale == "75" || scale == "100")
        result.renderScale = scale == "50" ? 50 : scale == "75" ? 75 : 100;
    result.shadows = parseQuality(values["shadows"], result.shadows);
    result.reflections = parseQuality(values["reflections"], result.reflections);
    for (const auto& [key, member] : flags) {
        const auto& text = values[key];
        if (text == "true" || text == "1" || text == "on")
            result.*member = true;
        else if (text == "false" || text == "0" || text == "off")
            result.*member = false;
    }
    if (values["display_mode"] == "borderless")
        result.displayMode = DisplayMode::Borderless;
    return result;
}
bool GraphicsSettings::save(const std::filesystem::path& path) const {
    auto temporary = path;
    temporary += ".tmp";
    std::ofstream output(temporary, std::ios::trunc);
    if (!output)
        return false;
    output << std::boolalpha << "# Food Run graphics settings\n"
           << "quality = " << presetNames[static_cast<int>(preset())] << '\n'
           << "render_scale = " << renderScale << '\n'
           << "shadows = " << qualityName(shadows) << '\n'
           << "reflections = " << qualityName(reflections) << '\n'
           << "display_mode = " << (displayMode == DisplayMode::Borderless ? "borderless" : "windowed") << '\n';
    for (const auto& [key, member] : flags)
        output << key << " = " << (this->*member) << '\n';
    output.close();
    if (output) {
#ifdef _WIN32
        if (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
#else
        std::error_code error;
        std::filesystem::rename(temporary, path, error);
        if (!error)
            return true;
#endif
    }
    std::error_code cleanup;
    std::filesystem::remove(temporary, cleanup);
    return false;
}
} // namespace game
