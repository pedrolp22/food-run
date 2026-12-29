#include "TempDirectory.h"
#include "TestSupport.h"
#include "game/GraphicsSettings.h"

void settingsTests() {
    using namespace game;
    TempDirectory folder;
    const auto path = folder.path / "game.cfg";
    const auto defaults = GraphicsSettings::load(path);
    CHECK(defaults.preset() == GraphicsPreset::High && defaults.renderScale == 100);
    CHECK(defaults.renderSettings().outlineWidth == 2);
    CHECK(defaults.renderSettings().outlineStrength > 0 && defaults.renderSettings().celShadingStrength > 0);
    const auto wide = retroRasterFor({1920, 1080});
    CHECK(wide.width == 569 && wide.height == 320);
    const auto tall = retroRasterFor({720, 1280});
    CHECK(tall.width == 180 && tall.height == 320);
    const auto ultrawide = retroRasterFor({3840, 1080});
    CHECK(ultrawide.width == 640 && ultrawide.height == 180);
    const auto small = retroRasterFor({121, 87});
    CHECK(small.width == 121 && small.height == 87);
    GraphicsSettings settings;
    settings.applyPreset(GraphicsPreset::Low);
    settings.displayMode = DisplayMode::Borderless;
    settings.vsync = false;
    settings.retroMode = true;
    settings.ditheredShadows = true;
    settings.distanceFog = false;
    CHECK(settings.save(path));
    auto restored = GraphicsSettings::load(path);
    CHECK(restored.preset() == GraphicsPreset::Low && restored.renderScale == 50);
    CHECK(restored.displayMode == DisplayMode::Borderless);
    CHECK(!restored.vsync && restored.retroMode && restored.ditheredShadows && !restored.distanceFog);
    auto low = restored.renderSettings();
    CHECK(low.outlineStrength > 0 && low.celShadingStrength > 0);
    CHECK(!low.shadows && !low.screenSpaceAmbientOcclusion && !low.materialDetail && !low.foliageParticles);
    CHECK(low.planarReflectionSize == 0 && low.worldReflectionMapSize == 0 && near(low.renderScale, .5f));
    settings.applyPreset(GraphicsPreset::Medium);
    settings.antiAliasing = true;
    CHECK(settings.preset() == GraphicsPreset::Custom);
    CHECK(settings.save(path)); // Replacing an existing cfg must work on Windows too.
    restored = GraphicsSettings::load(path);
    CHECK(restored.preset() == GraphicsPreset::Custom && restored.antiAliasing && restored.renderScale == 75);
    CHECK(!restored.vsync && restored.retroMode); // Quality presets retain display/retro preferences.
    writeText(path, "# Edited settings\r\nquality = medium\r\nrender_scale = 9000\r\n"
                    "shadows = invalid\r\nreflections = off # optional\r\n"
                    "ambient_occlusion = perhaps\r\nvsync = off\r\noutlines = off\r\nunknown = ignored\r\n");
    restored = GraphicsSettings::load(path);
    CHECK(restored.renderScale == 75 && restored.shadows == GraphicsQuality::Medium);
    CHECK(restored.reflections == GraphicsQuality::Off && restored.ambientOcclusion && !restored.vsync);
    CHECK(restored.renderSettings().outlineStrength > 0 && restored.renderSettings().celShadingStrength > 0);
    CHECK(!restored.save(folder.path / "missing" / "game.cfg"));
    const auto blocked = folder.path / "game.cfg.tmp";
    std::filesystem::create_directory(blocked);
    CHECK(!settings.save(path));
    CHECK(std::filesystem::is_directory(blocked));
    CHECK(GraphicsSettings::load(path).reflections == GraphicsQuality::Off);
    for (const auto quality : {GraphicsQuality::Low, GraphicsQuality::Medium, GraphicsQuality::High}) {
        settings.reflections = quality;
        CHECK(settings.renderSettings().maxPlanarUpdatesPerFrame <= 4);
        CHECK(settings.renderSettings().maxPlanarUpdatesPerFrame > 0);
    }
}
