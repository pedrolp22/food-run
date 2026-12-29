#include "WorldChecks.h"
#include "game/GameConfig.h"
#include <cmath>
#include <limits>

namespace graphics_test {
using namespace engine::graphics;

void buildingMaterialChecks(const game::GameAssets& assets, Size size) {
    using namespace engine::math;
    RenderSettings settings;
    settings.worldReflectionMapSize = 0; // Isolate the analytic BRDF/sun checks from reflected shadow blockers.
    settings.retroSize = size;
    settings.retroPixelStep = 0; // Isolate the material from vertex movement and letterboxing.
    SceneRenderer renderer(settings);
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {0, 0, 0};
    scene.sky.sunSize = scene.sky.cloudCoverage = 0;
    Quad facade;
    facade.model = scale({4, 5, 1}); // Cover the viewport, excluding background animation.
    facade.worldSize = {4, 5};
    facade.normal = {0, 0, 1};
    facade.texture = &assets.texture(game::TextureId::Skyscraper);
    facade.skyscraperWindows = true;
    facade.windowMaterial.reflectance = .04f; // Standard dielectric fixture; the game uses coated glass.
    facade.windowMaterial.backingTint = .5f;
    facade.castsShadow = false;
    facade.affineStrength = 0;
    // A source-texel center safely inside the second column's upper blue pane.
    const Vec3 panePoint = {(25.5f / 64 - .5f) * 4, (81.5f / 128 - .5f) * 5, 0};
    const Vec3 framePoint = {(32.5f / 64 - .5f) * 4, panePoint.y, 0};
    const Vec3 alignedSun = {panePoint.x, panePoint.y, 4};
    auto frame = [&](float time = 0) {
        scene.time = time;
        return renderFrame(renderer, scene, size);
    };
    auto sample = [&](const auto& pixels, Vec3 point) {
        const auto projection = scene.camera.viewProjection(float(size.width) / size.height);
        const auto clip = transformPoint(projection, point);
        const auto& m = projection.values;
        const float w = m[3] * point.x + m[7] * point.y + m[11] * point.z + m[15];
        const int x = int((clip.x / w * .5f + .5f) * size.width);
        const int y = int((clip.y / w * .5f + .5f) * size.height);
        CHECK(x > 0 && x < size.width - 1 && y > 0 && y < size.height - 1);
        std::array<int, 3> color{};
        // Average a small native-pixel patch to tolerate RGB555 dither coverage.
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                for (int channel = 0; channel < 3; ++channel) {
                    color[channel] += pixels[((y + dy) * size.width + x + dx) * 3 + channel];
                }
            }
        }
        for (int& channel : color) {
            channel /= 9;
        }
        return color;
    };
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        scene.camera.position = {0, 0, 4};
        scene.light = DirectionalLight{};
        scene.light.direction = alignedSun;
        scene.sky = Sky{};
        scene.sky.sunSize = scene.sky.cloudCoverage = 0;
        scene.objects = {facade};
        const auto polished = frame();
        CHECK(frame(.05f) == polished && frame(19) == polished); // No autonomous stripes or material noise.
        const auto polishedColor = sample(polished, panePoint);
        std::get<Quad>(scene.objects.front()).windowMaterial.reflectivity = 0;
        const auto pigment = frame();
        const auto pigmentColor = sample(pigment, panePoint);
        CHECK(polishedColor[0] > pigmentColor[0] + 80); // White dielectric specular over blue pigment.
        CHECK(polishedColor[1] > pigmentColor[1] + 60);
        CHECK(sample(polished, framePoint) == sample(pigment, framePoint)); // Glass controls leave masonry alone.

        scene.objects = {facade};
        auto& metalFrame = std::get<Quad>(scene.objects.front()).surfaceMaterial;
        metalFrame.roughness = .2f;
        metalFrame.metallic = 1;
        const auto metalFramed = frame();
        CHECK(sample(metalFramed, panePoint) == polishedColor); // Frame materials leave glass alone.
        CHECK(sample(metalFramed, framePoint)[0] > sample(polished, framePoint)[0] + 20);

        scene.objects = {facade};
        std::get<Quad>(scene.objects.front()).normal = {0, 0, 4};
        CHECK(frame() == polished); // CPU light and shader agree on normalized normals.
        scene.objects = {facade};
        std::get<Quad>(scene.objects.front()).windowMaterial.roughness = .12f;
        const auto smooth = frame();
        std::get<Quad>(scene.objects.front()).windowMaterial.roughness = .48f;
        const auto rough = frame();
        CHECK(sample(smooth, panePoint)[0] > sample(rough, panePoint)[0] + 40);
        auto reflectionArea = [&](const auto& pixels) {
            std::size_t area = 0;
            for (std::size_t i = 0; i < pixels.size(); i += 3) {
                area += pigment[i + 2] > pigment[i] + 40 && pixels[i] > pigment[i] + 20;
            }
            return area;
        };
        CHECK(reflectionArea(rough) > reflectionArea(smooth) + 100); // Roughness broadens and softens the lobe.

        scene.objects = {facade};
        scene.light.direction = {-alignedSun.x, alignedSun.y, alignedSun.z};
        CHECK(sample(frame(), panePoint)[0] < polishedColor[0] - 40); // The highlight follows the sun angle.
        scene.light.direction = alignedSun;
        scene.camera.position = {1.5f, 0, 4};
        CHECK(sample(frame(), panePoint)[0] < polishedColor[0] - 40); // And the viewer, rather than a UV phase.
        std::get<Quad>(scene.objects.front()).windowMaterial.reflectivity = 0;
        CHECK(std::abs(sample(frame(), panePoint)[0] - pigmentColor[0]) <= 8);
        scene.camera.position = {0, 0, 4};

        // A caster beyond the camera shadows the facade without obscuring it.
        // Shadowing removes the sun lobe but leaves the indirect environment.
        Quad blocker;
        blocker.model = multiply(translation({0, 6, 6}), scale({30, 30, 1}));
        scene.objects = {facade, blocker};
        const auto shadowed = frame();
        const auto shadowColor = sample(shadowed, panePoint);
        CHECK(shadowColor[0] < polishedColor[0] - 80 && shadowColor[2] > 30);
        CHECK(frame(19) == shadowed);
        std::get<Quad>(scene.objects.front()).receivesShadow = false;
        CHECK(frame() == polished); // Opting out of shadows retains the light's actual angle.
        scene.light.direction = {0, 1, -1};
        scene.objects = {facade};
        const auto away = frame();
        CHECK(sample(away, panePoint)[0] < polishedColor[0] - 80);
        std::get<Quad>(scene.objects.front()).receivesShadow = false;
        CHECK(frame() == away); // No unshadowed-face fullbright shortcut.

        // An ambient-only white environment isolates Fresnel from sunlight.
        scene.objects = {facade};
        scene.light.ambient = 1.1f;
        scene.sky.top = scene.sky.bottom = {1, 1, 1};
        const auto front = frame();
        const auto frontColor = sample(front, panePoint);
        scene.light.direction = alignedSun;
        CHECK(frame() == front); // Ambient-only materials cannot emit a direct sun glint.
        scene.sky.nightBlend = 1;
        CHECK(sample(frame(), panePoint)[2] < frontColor[2] - 40); // The environment follows the night sky.
        scene.sky.nightBlend = 0;
        scene.camera.position = {std::sin(radians(75)) * 4, 0, std::cos(radians(75)) * 4};
        const auto grazing = frame();
        CHECK(sample(grazing, panePoint)[0] > frontColor[0] + 40);
        std::get<Quad>(scene.objects.front()).windowMaterial.reflectivity = 0;
        const auto unreflectiveGrazing = sample(frame(), panePoint);
        scene.camera.position = {0, 0, 4};
        CHECK(std::abs(sample(frame(), panePoint)[0] - unreflectiveGrazing[0]) <= 8);

        scene.light = DirectionalLight{};
        scene.light.direction = alignedSun;
        scene.sky = Sky{};
        scene.sky.sunSize = scene.sky.cloudCoverage = 0;
        scene.objects = {facade};
        std::get<Quad>(scene.objects.front()).haze = .6f;
        const auto fogged = frame();
        Quad behind;
        behind.model = multiply(translation({0, 0, -1}), scale({12, 12, 1}));
        behind.color = {1, 0, 0};
        behind.receivesShadow = behind.castsShadow = false;
        scene.objects.emplace_back(behind);
        CHECK(frame() == fogged); // Atmospheric fade preserves opaque depth occlusion.

        // A red material makes dielectric white specular and colored metal
        // specular distinguishable without relying on facade mask boundaries.
        constexpr float red[] = {.5f};
        Texture surface = Texture::fromRedChannel({1, 1}, red);
        Quad wall = facade;
        wall.texture = &surface;
        wall.skyscraperWindows = false;
        wall.buildingSurface = true;
        wall.surfaceMaterial.roughness = .24f;
        scene.objects = {wall};
        const auto dielectric = frame();
        const auto dielectricColor = sample(dielectric, panePoint);
        std::get<Quad>(scene.objects.front()).surfaceMaterial.metallic = 1;
        const auto metalColor = sample(frame(), panePoint);
        CHECK(dielectricColor[1] > metalColor[1] + 80 && dielectricColor[2] > metalColor[2] + 80);
        scene.objects = {wall};
        scene.sky.sunColor = {1, .1f, .1f};
        const auto warm = sample(frame(), panePoint);
        CHECK(warm[0] > warm[1] + 80 && warm[1] < dielectricColor[1] - 80); // Light colors the specular lobe.
        scene.sky.sunColor = {1, 1, 1};
        scene.objects = {wall};
        auto& repeated = std::get<Quad>(scene.objects.front());
        repeated.textureScale = {3, 6};
        repeated.textureOffset = {2, .7f};
        CHECK(frame() == dielectric); // Neither material nor foundation shade resets with texture tiles.

        scene.objects = {facade};
        auto& material = std::get<Quad>(scene.objects.front()).windowMaterial;
        material.roughness = 0;
        const auto minimumRoughness = frame();
        material.roughness = -.5f;
        CHECK(frame() == minimumRoughness);
        material.roughness = 1;
        const auto maximumRoughness = frame();
        material.roughness = 2;
        CHECK(frame() == maximumRoughness);
        material.roughness = WindowMaterial{}.roughness;
        material.reflectivity = 2;
        CHECK(frame() == polished);
        material.reflectivity = -.5f;
        CHECK(frame() == pigment);
    }
}

void streetMaterialChecks(const game::GameAssets& assets, game::WorldScene& world, Size size) {
    using namespace engine::math;
    const std::vector<game::Entity> obstacles = {{game::EntityType::Obstacle, 0, -4, 0, 0},
                                                 {game::EntityType::Obstacle, 2, -8, 0, 1}};
    for (float scroll : {0.0f, 37.0f, 99.0f}) {
        const auto& scenery = world.build({.roadScroll = scroll, .time = 2, .entities = obstacles});
        int roads = 0, sidewalks = 0, props = 0;
        for (const auto& object : scenery.objects) {
            if (const auto* quad = std::get_if<Quad>(&object)) {
                if (quad->texture == &assets.texture(game::TextureId::Road)) {
                    CHECK(quad->pbrSurface && quad->surfaceMaterial.roughness >= .85f);
                    CHECK(quad->surfaceMaterial.metallic == 0 && quad->receivesShadow);
                    CHECK(!quad->psxMinificationLodBias);
                    ++roads;
                } else if (quad->texture == &assets.texture(game::TextureId::Sidewalk)) {
                    CHECK(quad->pbrSurface && quad->surfaceMaterial.roughness >= .9f);
                    CHECK(quad->surfaceMaterial.metallic == 0 && quad->receivesShadow);
                    CHECK(quad->psxMinificationLodBias == GameConfig::kPsxSidewalkLodBias);
                    ++sidewalks;
                }
            } else if (const auto* cube = std::get_if<Cube>(&object)) {
                CHECK(cube->pbrSurface); // Curbs and the player use the shared finish, too.
            } else if (const auto* model = std::get_if<ModelInstance>(&object)) {
                CHECK(model->pbrSurface && !model->materialOverride);
                ++props;
            }
        }
        CHECK(roads > 0 && sidewalks > 0 && props >= 2);
    }
    const auto& bench = assets.model(game::ModelId::Bench).primitives();
    CHECK(bench[0].material.surfaceMaterial.metallic == 0);
    CHECK(bench[1].material.surfaceMaterial.metallic == 1);
    CHECK(near(bench[1].material.surfaceMaterial.roughness, .2f));

    RenderSettings settings;
    settings.retroSize = size;
    settings.retroPixelStep = 0;
    SceneRenderer renderer(settings);
    Scene scene;
    scene.camera.position = {0, 3, 4};
    scene.camera.target = {0, 0, 0};
    scene.light.direction = {0, 3, -4}; // Mirror alignment for the horizontal receiver.
    scene.sky.sunSize = scene.sky.cloudCoverage = 0;
    constexpr float pigment[] = {.5f};
    Texture asphalt = Texture::fromRedChannel({1, 1}, pigment);
    Quad road;
    road.model = multiply(rotateX(-kPi * .5f), scale({4, 5, 1}));
    road.normal = {0, 1, 0};
    road.worldSize = {4, 5};
    road.texture = &asphalt;
    road.castsShadow = false;
    road.affineStrength = 0;
    road.pbrSurface = true;
    road.surfaceMaterial.roughness = .24f;
    auto frame = [&](float time = 0) {
        scene.time = time;
        return renderFrame(renderer, scene, size);
    };
    auto center = [&](const auto& pixels) {
        std::array<int, 3> color{};
        for (int y = size.height / 2 - 1; y <= size.height / 2 + 1; ++y) {
            for (int x = size.width / 2 - 1; x <= size.width / 2 + 1; ++x) {
                for (int channel = 0; channel < 3; ++channel) {
                    color[channel] += pixels[(y * size.width + x) * 3 + channel];
                }
            }
        }
        for (int& channel : color) {
            channel /= 9;
        }
        return color;
    };

    // A model quad isolates linear glTF factors and per-instance finish overrides.
    engine::assets::ModelData data;
    engine::assets::PrimitiveData primitive;
    primitive.vertices = {-2, -2.5f, 0, 0, 0, 1, 0, 0, 2,  -2.5f, 0, 0, 0, 1, 1, 0,
                          2,  2.5f,  0, 0, 0, 1, 1, 1, -2, 2.5f,  0, 0, 0, 1, 0, 1};
    primitive.indices = {0, 1, 2, 0, 2, 3};
    primitive.material.baseColor = {std::pow((.5f + .055f) / 1.055f, 2.4f), 0, 0, 1};
    primitive.material.metallic = 0;
    primitive.material.roughness = .24f;
    data.primitives.push_back(primitive);
    Model model(data);
    ModelInstance prop{identity(), &model};
    prop.pbrSurface = true;

    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        scene.camera.position = {0, 3, 4};
        scene.light.direction = {0, 3, -4};
        scene.objects = {road};
        const auto lit = frame();
        const auto litColor = center(lit);
        CHECK(frame(19) == lit); // Stable material response without time-dependent sheen.
        std::get<Quad>(scene.objects.front()).surfaceMaterial.roughness = .94f;
        CHECK(center(frame())[0] < litColor[0] - 60); // Concrete/asphalt spread and soften direct specular.
        scene.objects = {road};
        std::get<Quad>(scene.objects.front()).surfaceMaterial.reflectivity = 0;
        const auto matteColor = center(frame());
        CHECK(matteColor[1] == 0 && matteColor[2] == 0); // No reflected white/sky light over red pigment.
        CHECK(litColor[1] > matteColor[1] + 80);
        scene.objects = {road};
        scene.light.direction = {0, 3, 4};
        CHECK(center(frame())[0] < litColor[0] - 60); // A fixed surface does not retain a painted glint.
        scene.light.direction = {0, 3, -4};
        Quad caster;
        caster.model = multiply(translation({0, 3, -4}), multiply(rotateX(-kPi * .5f), scale({30, 30, 1})));
        scene.objects = {road, caster};
        const auto shadow = center(frame());
        CHECK(shadow[0] < litColor[0] - 60 && shadow[2] > 5); // Sun reflection is shadowed; sky remains.
        std::get<Quad>(scene.objects.front()).receivesShadow = false;
        CHECK(center(frame()) == litColor);

        scene.camera.position = {0, 0, 4};
        scene.light.direction = {0, 0, 1};
        Quad plaque;
        plaque.model = scale({4, 5, 1});
        plaque.normal = {0, 0, 1};
        plaque.color = {.5f, 0, 0};
        plaque.castsShadow = false;
        plaque.pbrSurface = true;
        plaque.surfaceMaterial.reflectivity = 0;
        scene.objects = {plaque};
        const auto redColor = center(frame());
        prop.materialOverride = plaque.surfaceMaterial;
        scene.objects = {prop};
        const auto modelColor = center(frame());
        CHECK(modelColor[0] > 60 && std::abs(modelColor[0] - redColor[0]) <= 8);
        CHECK(modelColor[1] == 0 && modelColor[2] == 0); // Linear factors must not be gamma-decoded twice.
        prop.materialOverride.reset();
        scene.objects = {prop};
        CHECK(center(frame())[1] > 120); // Imported dielectric finish restores the sun lobe.
        prop.materialOverride = SurfaceMaterial{.24f, 1, 1};
        scene.objects = {prop};
        CHECK(center(frame())[1] < 60); // Colored metallic reflection uses the same shader as buildings.
        CHECK(model.primitives()[0].material.surfaceMaterial.metallic == 0); // Overrides do not mutate the asset.
        prop.materialOverride.reset();
        Cube cube{scale({4, 5, .5f}), plaque.color};
        cube.pbrSurface = true;
        cube.surfaceMaterial = plaque.surfaceMaterial;
        scene.objects = {cube};
        CHECK(std::abs(center(frame())[0] - redColor[0]) <= 8);

        // A textured, faded surface must not leave UV/alpha/heat/sampler state on props.
        Quad textured = plaque;
        textured.texture = &assets.texture(game::TextureId::Sidewalk);
        textured.textureScale = {3, 6};
        textured.textureOffset = {.2f, .7f};
        textured.psxMinificationLodBias = GameConfig::kPsxSidewalkLodBias;
        textured.opacity = .3f;
        textured.haze = .7f;
        textured.heat = 1;
        scene.objects = {prop};
        const auto cleanProp = frame();
        scene.objects = {textured};
        frame(3);
        scene.objects = {prop};
        CHECK(frame() == cleanProp);
        scene.camera.position = {0, 3, 4};
        scene.light.direction = {0, 3, -4};
        scene.objects = {road};
        CHECK(frame() == lit);
    }
}

void surfaceDetailChecks(const game::GameAssets& assets, Size size) {
    using namespace engine::math;
    const auto texels = [](const Texture& texture) {
        std::vector<unsigned char> bytes(texture.size().width * texture.size().height * 4);
        glBindTexture(GL_TEXTURE_2D, texture.id());
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        return bytes;
    };
    const auto roadMaps = assets.materialTextures(game::TextureId::Road);
    const auto sidewalkMaps = assets.materialTextures(game::TextureId::Sidewalk);
    CHECK(roadMaps.properties && roadMaps.normal && roadMaps.occlusion == roadMaps.properties);
    CHECK(sidewalkMaps.properties && sidewalkMaps.normal && sidewalkMaps.packedReflectivity);
    CHECK(roadMaps.properties->maxMipLevel() > 0 && sidewalkMaps.normal->maxMipLevel() > 0);
    const auto roadColors = texels(assets.texture(game::TextureId::Road));
    const auto roadData = texels(*roadMaps.properties);
    CHECK(roadColors.size() == roadData.size());
    int paint = 0, tar = 0, aggregate = 0;
    for (std::size_t i = 0; i < roadColors.size(); i += 4) {
        const int r = roadColors[i], g = roadColors[i + 1], b = roadColors[i + 2];
        if ((r == 255 && g == 255 && b == 255) || (r >= 245 && g >= 140 && g <= 200 && b < 40)) {
            CHECK(roadData[i + 1] < 145 && roadData[i + 3] >= 230); // Smooth, reflective paint.
            ++paint;
        } else if (r <= 25 && g <= 25 && b <= 25) {
            CHECK(roadData[i + 1] > 220 && roadData[i + 3] < 180); // Rough, dull asphalt/tar.
            ++tar;
        } else if (r == 50 && g == 50 && b == 50) {
            CHECK(roadData[i + 1] < 215 && roadData[i + 3] > 170); // Exposed aggregate catches light.
            ++aggregate;
        }
    }
    CHECK(paint > 500 && tar > 10000 && aggregate > 100);
    const auto sidewalkColors = texels(assets.texture(game::TextureId::Sidewalk));
    const auto sidewalkData = texels(*sidewalkMaps.properties);
    CHECK(sidewalkColors.size() == sidewalkData.size());
    int stones = 0, dirt = 0;
    for (std::size_t i = 0; i < sidewalkColors.size(); i += 4) {
        const float light =
            (.2126f * sidewalkColors[i] + .7152f * sidewalkColors[i + 1] + .0722f * sidewalkColors[i + 2]) / 255;
        if (light > .74f) {
            CHECK(sidewalkData[i + 1] < 190 && sidewalkData[i + 3] > 210);
            ++stones;
        } else if (light < .28f) {
            CHECK(sidewalkData[i + 1] > 240 && sidewalkData[i + 3] < 100);
            ++dirt;
        }
    }
    CHECK(stones > 100 && dirt > 20); // Bright pavers and dark recessed joints in the current source image.
    const auto facadeMaps = assets.materialTextures(game::TextureId::Skyscraper);
    CHECK(facadeMaps.properties && facadeMaps.normal && facadeMaps.glass);
    CHECK(!facadeMaps.properties->repeats() && !facadeMaps.normal->repeats() && !facadeMaps.glass->repeats());
    CHECK(facadeMaps.glass->maxMipLevel() > 0 && facadeMaps.occlusion == facadeMaps.properties);
    const auto facadeColors = texels(assets.texture(game::TextureId::Skyscraper));
    const auto facadeData = texels(*facadeMaps.properties);
    const auto facadeMask = texels(*facadeMaps.glass);
    CHECK(facadeData.size() == facadeColors.size() && facadeMask.size() == facadeColors.size());
    std::array<bool, 256> paneRoughness{};
    int glassTexels = 0, frameTexels = 0;
    for (std::size_t i = 0; i < facadeColors.size(); i += 4) {
        CHECK(facadeData[i + 2] == 0); // Glass and masonry are dielectric; B remains editable for metal trim.
        if (facadeColors[i + 2] > 200) {
            CHECK(facadeMask[i] == 255 && facadeData[i + 1] < 100 && facadeData[i + 3] > 190);
            paneRoughness[facadeData[i + 1]] = true;
            ++glassTexels;
        } else {
            CHECK(facadeMask[i] == 0 && facadeData[i + 1] > 200 && facadeData[i + 3] < 165);
            ++frameTexels;
        }
    }
    CHECK(glassTexels > 6000 && frameTexels > 1800);
    CHECK(std::count(paneRoughness.begin(), paneRoughness.end(), true) >
          8); // Constant blue texels have distinct finishes.
    CHECK(!roadMaps.glass && !sidewalkMaps.glass);
    for (auto id : {game::TextureId::BrickWindow, game::TextureId::BrickWall, game::TextureId::BrickDoor}) {
        const auto& texture = assets.texture(id);
        const auto maps = assets.materialTextures(id);
        CHECK(maps.properties && maps.normal && maps.occlusion == maps.properties && maps.packedReflectivity);
        CHECK(maps.properties->repeats() == texture.repeats() && maps.normal->repeats() == texture.repeats());
        const auto colors = texels(texture), data = texels(*maps.properties), normals = texels(*maps.normal);
        const auto mask = maps.glass ? texels(*maps.glass) : std::vector<unsigned char>{};
        CHECK(data.size() == colors.size() && normals.size() == colors.size());
        int panes = 0, metal = 0, crevices = 0, relief = 0;
        for (std::size_t i = 0; i < colors.size(); i += 4) {
            const int r = colors[i], g = colors[i + 1], b = colors[i + 2];
            const bool blue = b - std::max(r, g) > 31;
            const bool green = g > std::max(r, b) * 1.3f && g - r > 6;
            if (blue) {
                CHECK(id == game::TextureId::BrickWindow && mask[i] == 255);
                CHECK(data[i + 1] < 100 && data[i + 2] == 0 && data[i + 3] > 190);
                ++panes;
            } else if (green) {
                CHECK(id == game::TextureId::BrickDoor && !maps.glass);
                CHECK(data[i + 1] >= 100 && data[i + 1] <= 135 && data[i + 2] > 200 && data[i + 3] < 150);
                ++metal;
            } else {
                CHECK(data[i + 1] >= 190 && data[i + 2] == 0 && data[i + 3] < 150);
                CHECK(!maps.glass || mask[i] == 0);
                crevices += data[i] < 220;
                relief += std::abs(int(normals[i]) - 128) + std::abs(int(normals[i + 1]) - 128) > 8;
            }
        }
        CHECK(crevices > 100 && relief > 100); // Recessed mortar and bumps are present in every brick companion.
        CHECK(id == game::TextureId::BrickWindow ? panes > 1000 : panes == 0);
        CHECK(id == game::TextureId::BrickDoor ? metal > 2000 : metal == 0);
    }
    const auto& bench = assets.model(game::ModelId::Bench).primitives();
    CHECK(bench[0].material.textures().normal && bench[1].material.textures().normal);
    CHECK(bench[0].material.textures().properties && bench[1].material.packedOcclusion);

    RenderSettings settings;
    settings.worldReflectionMapSize = 0; // Validate material-map effects independently of the live world capture.
    settings.retroSize = size;
    settings.shadowMapSize = 64;
    settings.retroPixelStep = 0;
    SceneRenderer renderer(settings);
    Scene scene;
    scene.camera.position = {0, 0, 4};
    scene.camera.target = {0, 0, 0};
    scene.light.direction = {0, 0, 1};
    scene.sky.top = scene.sky.bottom = {0, 0, 0};
    scene.sky.sunSize = scene.sky.cloudCoverage = 0;
    constexpr float pigment[] = {.5f};
    Texture albedo = Texture::fromRedChannel({1, 1}, pigment);
    constexpr float coat[] = {1};
    Texture glassMask = Texture::fromRedChannel({1, 1}, coat);
    const auto dataTexture = [](const std::array<unsigned char, 8>& bytes) {
        constexpr float placeholder[] = {0, 0};
        auto result = Texture::fromRedChannel({2, 1}, placeholder);
        glBindTexture(GL_TEXTURE_2D, result.id());
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        return result;
    };
    auto properties = dataTexture({255, 60, 255, 255, 255, 240, 255, 90});
    auto normals = dataTexture({191, 128, 238, 255, 64, 128, 238, 255});
    const auto update = [&](const std::array<unsigned char, 8>& bytes) {
        glBindTexture(GL_TEXTURE_2D, properties.id());
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 2, 1, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
    };
    Quad panel;
    panel.model = scale({4, 5, 1});
    panel.normal = {0, 0, 1};
    panel.texture = &albedo;
    panel.worldSize = {4, 5};
    panel.castsShadow = panel.receivesShadow = false;
    panel.affineStrength = 0;
    panel.pbrSurface = true;
    panel.surfaceMaterial = {1, 0, 1};
    panel.windowMaterial.reflectance = .04f;
    panel.windowMaterial.backingTint = .5f;
    const auto frame = [&](const Quad& surface, float time = 0) {
        scene.objects = {surface};
        scene.time = time;
        return renderFrame(renderer, scene, size);
    };
    const auto sample = [&](const auto& pixels, bool right) {
        std::array<int, 3> value{};
        const int cx = size.width * (right ? 3 : 1) / 4, cy = size.height / 2;
        for (int y = cy - 1; y <= cy + 1; ++y) {
            for (int x = cx - 1; x <= cx + 1; ++x) {
                for (int channel = 0; channel < 3; ++channel) {
                    value[channel] += pixels[(y * size.width + x) * 3 + channel];
                }
            }
        }
        for (int& channel : value) {
            channel /= 9;
        }
        return value;
    };
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        panel.buildingSurface = panel.skyscraperWindows = false;
        panel.surfaceMaterial = {1, 0, 1};
        panel.materialTextures = {.properties = &properties, .packedReflectivity = true};
        scene.light.direction = {0, 0, 1};
        update({255, 60, 255, 255, 255, 240, 255, 90});
        const auto varied = frame(panel);
        CHECK(sample(varied, false)[1] >
              sample(varied, true)[1] + 25); // Same red albedo; smoother texels reflect more white sun.
        CHECK(frame(panel, 19) == varied);
        scene.light.direction = {0, 0, -1};
        const auto backlit = frame(panel);
        CHECK(sample(backlit, false)[1] == 0 && sample(backlit, true)[1] == 0); // No painted-in sheen.
        scene.light.direction = {0, 0, 1};
        update({255, 100, 255, 255, 255, 100, 255, 0});
        const auto reflective = frame(panel);
        CHECK(sample(reflective, false)[1] > sample(reflective, true)[1] + 25);
        panel.materialTextures.packedReflectivity = false;
        const auto standard = frame(panel);
        CHECK(std::abs(sample(standard, false)[1] - sample(standard, true)[1]) <= 2); // glTF ignores map alpha.
        update({255, 60, 0, 255, 255, 60, 255, 255});
        panel.surfaceMaterial.metallic = 1;
        const auto metal = frame(panel);
        CHECK(sample(metal, false)[1] > 40 && sample(metal, true)[1] == 0); // B selects dielectric vs red metal.
        panel.surfaceMaterial = {.7f, 0, 0};
        panel.materialTextures = {.normal = &normals};
        scene.light.direction = {1, 0, 1};
        const auto litGrain = frame(panel);
        CHECK(sample(litGrain, false)[0] > sample(litGrain, true)[0] + 20);
        scene.light.direction = {-1, 0, 1};
        const auto opposite = frame(panel);
        CHECK(sample(opposite, true)[0] > sample(opposite, false)[0] + 20);
        panel.materialTextures.normalScale = 0;
        const auto flat = frame(panel);
        CHECK(std::abs(sample(flat, false)[0] - sample(flat, true)[0]) <= 2);
        Quad unmapped = panel;
        unmapped.materialTextures = {};
        const auto clean = frame(unmapped);
        panel.materialTextures = {
            .properties = &properties, .normal = &normals, .occlusion = &properties, .packedReflectivity = true};
        frame(panel);
        CHECK(frame(unmapped) == clean); // Map/normal/occlusion state does not leak into the next asset.

        // Exercise the facade path with red glass: the mask, rather than albedo
        // color or the old global window finish, selects its coat and properties.
        panel.buildingSurface = panel.skyscraperWindows = true;
        panel.surfaceMaterial = {1, 1, 1};
        panel.materialTextures = {.properties = &properties, .packedReflectivity = true, .glass = &glassMask};
        scene.light.direction = {0, 0, 1};
        update({255, 60, 0, 255, 255, 240, 0, 90});
        const auto mappedGlass = frame(panel);
        CHECK(sample(mappedGlass, false)[1] > sample(mappedGlass, true)[1] + 25);
        CHECK(frame(panel, 19) == mappedGlass);
        panel.windowMaterial = {1, 0, true, .04f, .5f};
        CHECK(frame(panel) == mappedGlass); // Generated roughness/reflection values are authoritative for panes too.
        update({255, 100, 0, 255, 255, 100, 0, 0});
        const auto paneReflection = frame(panel);
        CHECK(sample(paneReflection, false)[1] > sample(paneReflection, true)[1] + 25);
        update({255, 60, 0, 255, 255, 60, 255, 255});
        const auto mappedMetal = frame(panel);
        CHECK(sample(mappedMetal, false)[1] > 40 && sample(mappedMetal, true)[1] == 0);
        panel.surfaceMaterial = {1, 0, 0};
        update({255, 255, 0, 0, 255, 255, 0, 0});
        panel.materialTextures.normal = &normals;
        scene.light.direction = {1, 0, 1};
        const auto paneNormal = frame(panel);
        CHECK(sample(paneNormal, false)[0] > sample(paneNormal, true)[0] + 10);
        scene.light.direction = {-1, 0, 1};
        const auto reverseNormal = frame(panel);
        CHECK(sample(reverseNormal, true)[0] > sample(reverseNormal, false)[0] + 10);
        panel.materialTextures.normal = nullptr;
        scene.light.direction = {0, 0, 1};
        const auto redCoat = frame(panel);
        panel.skyscraperWindows = false;
        CHECK(frame(panel) == redCoat); // An authored glass mask works independently of the legacy blue-glass flag.
        Quad bare = panel;
        bare.materialTextures = {};
        const auto bareColor = frame(bare);
        CHECK(sample(bareColor, false)[0] > sample(redCoat, false)[0] + 10);
        frame(panel);
        CHECK(frame(bare) == bareColor); // The glass-mask binding and finish do not leak to another facade.
    }
}

void gameReflectionChecks(const game::GameAssets& assets, game::WorldScene& world, Size size) {
    using namespace engine::math;
    RenderSettings settings;
    settings.retroSize = size;
    settings.retroPixelStep = settings.retroAffineStrength = settings.retroDitherStrength = 0;
    settings.shadowMapSize = 64;
    settings.worldReflectionMapSize = 32;
    settings.planarReflectionSize = 256;
    SceneRenderer renderer(settings);
    const auto& gameScene = world.build({.roadScroll = 5, .time = 2});
    for (auto id : {game::TextureId::Skyscraper, game::TextureId::BrickWindow}) {
        const Quad* facade = nullptr;
        for (const auto& object : gameScene.objects) {
            if (const auto* surface = std::get_if<Quad>(&object);
                surface && surface->texture == &assets.texture(id) && surface->normal.z > .9f) {
                facade = surface;
                break;
            }
        }
        CHECK(facade);
        CHECK(facade->reflectionId != 0);
        CHECK(facade->reflectionGroupId != 0);
        // Use an actual mapped game facade, with the view centered on a pane. An
        // off-screen cube's image must land at its geometrically mirrored position.
        const auto& m = facade->model.values;
        const Vec2 sourcePane =
            id == game::TextureId::BrickWindow ? Vec2{21.5f / 64, 1 - 26.5f / 83} : Vec2{.375f, .125f};
        const Vec3 pane = {m[12] + m[0] * (sourcePane.x / facade->textureScale.x - .5f),
                           m[13] + m[5] * (sourcePane.y / facade->textureScale.y - .5f), m[14]};
        Scene scene;
        scene.sky = gameScene.sky;
        scene.sky.cloudCoverage = scene.sky.sunSize = 0;
        scene.light = gameScene.light;
        scene.light.ambient = 1;
        scene.camera.position = {pane.x, pane.y, pane.z + 4};
        scene.camera.target = pane;
        Quad window = *facade;
        window.haze = 0;
        window.castsShadow = false;
        window.surfaceMaterial.roughness = 0; // Isolate geometric placement from authored blur/normal variation.
        window.materialTextures.normalScale = 0;
        Cube character;
        character.color = {0, 0, 1};
        const auto frame = [&] {
            return renderFrame(renderer, scene, size);
        };
        for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
            renderer.setMode(mode);
            for (float motion : {-.3f, .3f}) {
                character.color = {0, 0, 1};
                character.model = multiply(translation({pane.x + motion, pane.y, pane.z + 7}), scale({.6f, .6f, .6f}));
                scene.objects = {window, character};
                const auto blue = frame();
                std::get<Cube>(scene.objects[1]).color = {1, 0, 0};
                const auto red = frame();
                double xSum = 0, ySum = 0;
                int count = 0;
                for (int y = 0; y < size.height; ++y) {
                    for (int x = 0; x < size.width; ++x) {
                        const auto index = (y * size.width + x) * 3;
                        if (std::abs(int(blue[index]) - int(red[index])) > 8 ||
                            std::abs(int(blue[index + 2]) - int(red[index + 2])) > 8) {
                            xSum += x + .5;
                            ySum += y + .5;
                            ++count;
                        }
                    }
                }
                CHECK(count > 20);
                const auto projection = scene.camera.viewProjection(float(size.width) / size.height);
                const Vec3 mirrored = {pane.x + motion, pane.y, pane.z - 7};
                const auto clip = transformPoint(projection, mirrored);
                const auto& p = projection.values;
                const float w = p[3] * mirrored.x + p[7] * mirrored.y + p[11] * mirrored.z + p[15];
                CHECK(std::abs(xSum / count - (clip.x / w * .5 + .5) * size.width) < 2);
                CHECK(std::abs(ySum / count - (clip.y / w * .5 + .5) * size.height) < 2);
                std::get<Quad>(scene.objects[0]).windowMaterial.worldReflections = false;
                const auto unreflectedRed = frame();
                std::get<Cube>(scene.objects[1]).color = character.color;
                CHECK(frame() ==
                      unreflectedRed); // The cube is behind the view, so only a reflection can show its color.
            }
        }
    }
}

void streetBumpChecks(const game::GameAssets& assets, Size size) {
    using namespace engine::math;
    RenderSettings settings;
    settings.retroSize = size;
    settings.retroPixelStep = 0;
    settings.shadowMapSize = 64;
    SceneRenderer renderer(settings);
    Scene scene;
    scene.camera.position = {0, 3, 4};
    scene.camera.target = {0, 0, 0};
    scene.light.direction = {2, .6f, -1};
    scene.sky.sunSize = scene.sky.cloudCoverage = 0;
    Quad ground;
    ground.model = multiply(rotateX(kPi * .5f), scale({4, 7, 1}));
    ground.worldSize = {4, 7};
    ground.normal = {0, 1, 0};
    ground.pbrSurface = true;
    ground.surfaceMaterial = {1, 0, 1};
    ground.castsShadow = false;
    ground.affineStrength = 0;
    const auto frame = [&] {
        return renderFrame(renderer, scene, size);
    };
    for (auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        renderer.setMode(mode);
        for (auto id : {game::TextureId::Road, game::TextureId::Sidewalk}) {
            ground.texture = &assets.texture(id);
            ground.materialTextures = assets.materialTextures(id);
            scene.objects = {ground};
            const auto bumped = frame();
            std::get<Quad>(scene.objects[0]).materialTextures.normalScale = 0;
            const auto flat = frame();
            int changed = 0;
            for (std::size_t i = 0; i < flat.size(); i += 3) {
                if (std::abs(int(bumped[i]) - int(flat[i])) > 3 ||
                    std::abs(int(bumped[i + 1]) - int(flat[i + 1])) > 3 ||
                    std::abs(int(bumped[i + 2]) - int(flat[i + 2])) > 3) {
                    ++changed;
                }
            }
            CHECK(changed >
                  size.width * size.height / 100); // Real tar/grain/joint relief remains visible after sampling.
            scene.objects = {ground};
            CHECK(frame() == bumped); // Bump strength is restored per command; it has no history.
        }
    }
}

void sidewalkSamplingChecks(const game::GameAssets& assets, game::WorldScene& world, Size size) {
    RenderSettings settings;
    settings.shadowMapSize = 64; // Isolate sampling rather than shadow changes.
    SceneRenderer renderer(settings);
    auto sidewalks = [&](float scroll) {
        Scene scene = world.build({.roadScroll = scroll, .time = 2});
        scene.particles.clear();
        std::erase_if(scene.objects, [&](const auto& object) {
            const auto* quad = std::get_if<Quad>(&object);
            return !quad || quad->texture != &assets.texture(game::TextureId::Sidewalk);
        });
        for (auto& object : scene.objects) {
            auto& quad = std::get<Quad>(object);
            quad.receivesShadow = quad.castsShadow = false;
        }
        scene.sky.top = scene.sky.bottom = {0, 0, 0};
        scene.sky.sunSize = scene.sky.cloudCoverage = 0;
        return scene;
    };
    auto frame = [&](const Scene& scene) {
        return renderFrame(renderer, scene, size);
    };
    renderer.setMode(RenderMode::Psx);
    std::vector<unsigned char> previousRaw, previousFiltered, previousMask;
    std::uint64_t rawChange = 0, filteredChange = 0, samples = 0;
    for (int index = 0; index < 32; ++index) {
        Scene scene = sidewalks(5 + index * GameConfig::kInitialSpeed / 60);
        const auto filtered = frame(scene);
        if (index == 0) {
            CHECK(frame(scene) == filtered); // No time-varying samples or pattern phase.
        }
        for (auto& object : scene.objects) {
            std::get<Quad>(object).psxMinificationLodBias.reset();
        }
        const auto raw = frame(scene);
        Scene maskScene = scene;
        for (auto& object : maskScene.objects) {
            auto& quad = std::get<Quad>(object);
            quad.texture = nullptr;
            quad.pbrSurface = false;
            quad.color = {1, 1, 1};
        }
        const auto mask = frame(maskScene);
        if (index > 0) {
            for (int y = 2; y < size.height - 2; ++y) {
                for (int x = 2; x < size.width - 2; ++x) {
                    bool interior = true;
                    for (int dy : {-2, 0, 2}) {
                        for (int dx : {-2, 0, 2}) {
                            const auto neighbor = static_cast<std::size_t>((y + dy) * size.width + x + dx) * 3;
                            interior = interior && mask[neighbor] > 250 && previousMask[neighbor] > 250;
                        }
                    }
                    if (!interior) {
                        continue; // Silhouette motion is not texture shimmer.
                    }
                    const auto pixel = static_cast<std::size_t>(y * size.width + x) * 3;
                    for (int channel = 0; channel < 3; ++channel) {
                        rawChange += std::abs(int(raw[pixel + channel]) - previousRaw[pixel + channel]);
                        filteredChange += std::abs(int(filtered[pixel + channel]) - previousFiltered[pixel + channel]);
                        ++samples;
                    }
                }
            }
        }
        previousRaw = raw;
        previousFiltered = filtered;
        previousMask = mask;
    }
    CHECK(samples > 10000 && rawChange > samples * 6);
    // The amount depends on the source art's spatial detail; require the mip
    // path to reduce shimmer on the current pavers as well as the older grain.
    CHECK(filteredChange < rawChange);
    for (auto mode : {RenderMode::Normal}) {
        renderer.setMode(mode);
        Scene scene = sidewalks(5);
        const auto original = frame(scene);
        for (auto& object : scene.objects) {
            std::get<Quad>(object).psxMinificationLodBias.reset();
        }
        CHECK(frame(scene) == original); // The opt-in must not alter other modes.
    }
}
} // namespace graphics_test
