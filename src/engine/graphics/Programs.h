#pragma once

#include "ShaderSources.h"
#include "Skinning.h"
#include "engine/graphics/Scene.h"
#include "engine/graphics/ShaderProgram.h"
#include <array>
#include <string>
#include <utility>

namespace engine::graphics::detail {
inline const std::string litSource =
    std::string(shaders::fog_glsl) + std::string(shaders::lighting_glsl) + std::string(shaders::surface_data_glsl);
inline const std::string litTextureSource = litSource + std::string(shaders::texture_filter_glsl);
inline const std::string materialTextureSource = litTextureSource + "#define MATERIAL_MAX_POINT_LIGHTS " +
                                                 std::to_string(kMaxPointLights) + "\n" +
                                                 std::string(shaders::brdf_glsl) + std::string(shaders::material_glsl) +
                                                 std::string(shaders::material_textures_glsl);
inline const std::string skySource = std::string(shaders::sky_panorama_glsl) + std::string(shaders::sky_clouds_glsl);
inline const std::string skinnedVertexSource =
    std::string(shaders::vertex_snap_glsl) + "#define MODEL_MAX_SKIN_JOINTS " + std::to_string(assets::kMaxSkinJoints) +
    "\n" + std::string(shaders::skinning_glsl);
struct PointLightUniforms {
    int count;
    int positions;
    int radiance;
    explicit PointLightUniforms(const ShaderProgram& shader)
        : count(shader.uniform("uPointLightCount")), positions(shader.uniform("uPointLightPositionRadius[0]")),
          radiance(shader.uniform("uPointLightRadiance[0]")) {}
};
struct MaterialMapUniforms {
    int properties;
    int normal;
    int occlusion;
    int hasProperties;
    int hasNormal;
    int hasOcclusion;
    int packedReflectivity;
    int retro;
    int maxPropertiesLod;
    int maxNormalLod;
    int maxOcclusionLod;
    int normalScale;
    int occlusionStrength;
    explicit MaterialMapUniforms(const ShaderProgram& shader)
        : properties(shader.uniform("uMaterialMap")), normal(shader.uniform("uNormalMap")),
          occlusion(shader.uniform("uOcclusionMap")), hasProperties(shader.uniform("uHasMaterialMap")),
          hasNormal(shader.uniform("uHasNormalMap")), hasOcclusion(shader.uniform("uHasOcclusionMap")),
          packedReflectivity(shader.uniform("uPackedReflectivity")), retro(shader.uniform("uMaterialRetro")),
          maxPropertiesLod(shader.uniform("uMaxMaterialLod")), maxNormalLod(shader.uniform("uMaxNormalLod")),
          maxOcclusionLod(shader.uniform("uMaxOcclusionLod")), normalScale(shader.uniform("uNormalScale")),
          occlusionStrength(shader.uniform("uOcclusionStrength")) {}
};
struct CloudSkyUniforms {
    int enabled;
    int topColor;
    int horizonColor;
    int cloudTint;
    int seed;
    int time;
    int stars;
    int twinkle;
    int moonTexture;
    int moonDirection;
    int moonSize;
    int moonLight;
    std::array<int, 3> textures;
    std::array<int, 3> layouts;
    std::array<int, 3> settings;
    std::array<int, 3> variation;
    std::array<int, 3> warp;
    std::array<int, 3> bounds;
    explicit CloudSkyUniforms(const ShaderProgram& shader)
        : enabled(shader.uniform("uHasCloudSky")), topColor(shader.uniform("uCloudSkyTop")),
          horizonColor(shader.uniform("uCloudSkyHorizon")), cloudTint(shader.uniform("uCloudTint")),
          seed(shader.uniform("uSkyLayoutSeed")), time(shader.uniform("uSkyEffectTime")),
          stars(shader.uniform("uNightStars")), twinkle(shader.uniform("uStarTwinkle")),
          moonTexture(shader.uniform("uMoonTexture")), moonDirection(shader.uniform("uMoonDirection")),
          moonSize(shader.uniform("uMoonSize")), moonLight(shader.uniform("uMoonLight")) {
        for (std::size_t index = 0; index < textures.size(); ++index) {
            const auto suffix = "[" + std::to_string(index) + "]";
            textures[index] = shader.uniform(("uCloudTextures" + suffix).c_str());
            layouts[index] = shader.uniform(("uCloudLayouts" + suffix).c_str());
            settings[index] = shader.uniform(("uCloudSettings" + suffix).c_str());
            variation[index] = shader.uniform(("uCloudVariation" + suffix).c_str());
            warp[index] = shader.uniform(("uCloudWarp" + suffix).c_str());
            bounds[index] = shader.uniform(("uCloudBounds" + suffix).c_str());
        }
    }
};

// Resolve locations when the shader links. Each derived program adds only its own uniforms.
struct LitProgram {
    explicit LitProgram(ShaderProgram program) : shader(std::move(program)) {}
    ShaderProgram shader;
    mutable std::uint64_t lastView = 0;
    int mvp = shader.uniform("uMvp");
    int model = shader.uniform("uModel");
    int reflectionClipPlane = shader.uniform("uReflectionClipPlane");
    int lightViewProj = shader.uniform("uLightViewProj");
    int snap = shader.uniform("uSnap");
    int snapStrength = shader.uniform("uSnapStrength");
    int fogRange = shader.uniform("uFogRange");
    int fogColor = shader.uniform("uFogColor");
    int shadowMap = shader.uniform("uShadowMap");
    int focusMap = shader.uniform("uFocusMap");
    int shadowFocus = shader.uniform("uShadowFocus");
    int shadowTexelDepth = shader.uniform("uShadowTexelDepth");
    int celShadingStrength = shader.uniform("uCelShadingStrength");
    int shadowDitherStrength = shader.uniform("uShadowDitherStrength");
    int ditheredShadows = shader.uniform("uDitheredShadows");
    int ditheredShadowDarkness = shader.uniform("uDitheredShadowDarkness");
    int smoothShadows = shader.uniform("uSmoothShadows");
};

struct TexturedProgram : LitProgram {
    using LitProgram::LitProgram;
    int texScale = shader.uniform("uTexScale");
    int texOffset = shader.uniform("uTexOffset");
    int texture = shader.uniform("uTexture");
    int textureRepeat = shader.uniform("uTextureRepeat");
    int maxTextureLod = shader.uniform("uMaxTextureLod");
    int psxMinification = shader.uniform("uPsxMinification");
    int psxLodBias = shader.uniform("uPsxLodBias");
    int lod = shader.uniform("uLod");
    int alpha = shader.uniform("uAlpha");
    int alphaCutoff = shader.uniform("uAlphaCutoff");
    int affine = shader.uniform("uAffine");
    int receivesShadow = shader.uniform("uReceivesShadow");
    int color = shader.uniform("uColor");
};

struct SurfaceProgram : TexturedProgram {
    using TexturedProgram::TexturedProgram;
    MaterialMapUniforms maps{shader};
    PointLightUniforms pointLights{shader};
    int faceNormal = shader.uniform("uFaceNormal");
    int surfaceRoughness = shader.uniform("uSurfaceRoughness");
    int surfaceMetallic = shader.uniform("uSurfaceMetallic");
    int surfaceReflectivity = shader.uniform("uSurfaceReflectivity");
    int surfaceReflectance = shader.uniform("uSurfaceReflectance");
    int sunDir = shader.uniform("uSunDir");
    int cameraPosition = shader.uniform("uCameraPosition");
    int skyColor = shader.uniform("uSkyRadiance");
    int horizonRadiance = shader.uniform("uHorizonRadiance");
    int sunColor = shader.uniform("uSunRadiance");
    int hazeColor = shader.uniform("uHazeColor");
    int haze = shader.uniform("uHaze");
};

struct PlainProgram : LitProgram {
    PlainProgram()
        : LitProgram(
              ShaderProgram(shaders::plain_vert, shaders::plain_frag, "plain", litSource, shaders::vertex_snap_glsl)) {}
    int color = shader.uniform("uColor");
    int alpha = shader.uniform("uAlpha");
    int light = shader.uniform("uLight");
    int ambientLight = shader.uniform("uAmbientLight");
    int receivesShadow = shader.uniform("uReceivesShadow");
};

struct SpriteProgram {
    ShaderProgram shader{shaders::sprite_vert, shaders::sprite_frag, "sprite",
                         std::string(shaders::fog_glsl) + std::string(shaders::texture_filter_glsl) +
                             std::string(shaders::surface_data_glsl),
                         shaders::vertex_snap_glsl};
    int mvp = shader.uniform("uMvp");
    int model = shader.uniform("uModel");
    int reflectionClipPlane = shader.uniform("uReflectionClipPlane");
    int extruded = shader.uniform("uExtruded");
    int outlinePixels = shader.uniform("uOutlinePixels");
    int sunDir = shader.uniform("uSunDir");
    int snap = shader.uniform("uSnap");
    int snapStrength = shader.uniform("uSnapStrength");
    int fogRange = shader.uniform("uFogRange");
    int fogColor = shader.uniform("uFogColor");
    int texture = shader.uniform("uTexture");
    int time = shader.uniform("uTime");
    int spawnTime = shader.uniform("uSpawnTime");
    int rippleColor = shader.uniform("uRippleColor");
    int aspect = shader.uniform("uAspect");
    int affine = shader.uniform("uAffine");
    int opacity = shader.uniform("uOpacity");
    int iridescence = shader.uniform("uIridescence");
};

struct RippleProgram {
    ShaderProgram shader{shaders::ripple_vert, shaders::ripple_frag, "ripple", shaders::fog_glsl,
                         shaders::vertex_snap_glsl};
    int mvp = shader.uniform("uMvp");
    int snap = shader.uniform("uSnap");
    int snapStrength = shader.uniform("uSnapStrength");
    int fogRange = shader.uniform("uFogRange");
    int distanceField = shader.uniform("uDistanceField");
    int color = shader.uniform("uColor");
    int radius = shader.uniform("uRadius");
    int phase = shader.uniform("uPhase");
    int width = shader.uniform("uWidth");
    int opacity = shader.uniform("uOpacity");
    int burst = shader.uniform("uBurst");
    int burstProgress = shader.uniform("uBurstProgress");
    int spectrum = shader.uniform("uSpectrum");
};

struct SkyProgram {
    ShaderProgram shader{shaders::sky_vert, shaders::sky_frag, "sky", skySource};
    CloudSkyUniforms clouds{shader};
    int panorama = shader.uniform("uPanorama");
    int panoramaOffset = shader.uniform("uPanoramaOffset");
    int hasPanorama = shader.uniform("uHasPanorama");
    int topColor = shader.uniform("uTopColor");
    int bottomColor = shader.uniform("uBottomColor");
    int time = shader.uniform("uTime");
    int nightBlend = shader.uniform("uNightBlend");
    int sunDir = shader.uniform("uSunDir");
    int aspect = shader.uniform("uAspect");
    int rasterSize = shader.uniform("uRasterSize");
    int viewBounds = shader.uniform("uViewBounds");
    int cloudCoverage = shader.uniform("uCloudCoverage");
    int cameraForward = shader.uniform("uCameraForward");
    int cameraRight = shader.uniform("uCameraRight");
    int cameraUp = shader.uniform("uCameraUp");
    int cameraPosition = shader.uniform("uCameraPosition");
    int tanHalfFov = shader.uniform("uTanHalfFov");
    int sunColor = shader.uniform("uSunColor");
    int sunRadii = shader.uniform("uSunRadii");
};

struct MenuProgram {
    ShaderProgram shader{shaders::menu_vert, shaders::menu_frag, "menu"};
    int mvp = shader.uniform("uMvp");
    int time = shader.uniform("uTime");
    int selection = shader.uniform("uSelection");
};

struct RoadProgram : TexturedProgram {
    RoadProgram()
        : TexturedProgram(ShaderProgram(shaders::road_vert, shaders::road_frag, "road", litTextureSource,
                                        shaders::vertex_snap_glsl)) {}
    int light = shader.uniform("uLight");
    int ambientLight = shader.uniform("uAmbientLight");
    int time = shader.uniform("uTime");
    int heat = shader.uniform("uHeat");
};

struct PlanarImageUniforms {
    int texture;
    int viewProjection;
    int textureScale;
    int maxLod;

    PlanarImageUniforms(const ShaderProgram& shader, const std::string& name)
        : texture(shader.uniform(name.c_str())), viewProjection(shader.uniform((name + "ViewProjection").c_str())),
          textureScale(shader.uniform((name + "TextureScale").c_str())),
          maxLod(shader.uniform((name + "MaxLod").c_str())) {}
};

struct SkyscraperProgram : SurfaceProgram {
    SkyscraperProgram()
        : SurfaceProgram(ShaderProgram(shaders::skyscraper_vert, shaders::skyscraper_frag, "skyscraper",
                                       materialTextureSource + skySource, shaders::vertex_snap_glsl)) {}
    CloudSkyUniforms clouds{shader};
    int facadeVerticalRange = shader.uniform("uFacadeVerticalRange");
    int ambientLight = shader.uniform("uAmbientLight");
    int windowRoughness = shader.uniform("uWindowRoughness");
    int windowReflectivity = shader.uniform("uWindowReflectivity");
    int hasWindows = shader.uniform("uHasWindows");
    int glassMap = shader.uniform("uGlassMap");
    int hasGlassMap = shader.uniform("uHasGlassMap");
    int maxGlassLod = shader.uniform("uMaxGlassLod");
    int worldReflection = shader.uniform("uWorldReflection");
    int hasWorldReflection = shader.uniform("uHasWorldReflection");
    int worldReflectionMaxLod = shader.uniform("uWorldReflectionMaxLod");
    PlanarImageUniforms planarReflection{shader, "uPlanarReflection"};
    PlanarImageUniforms previousPlanarReflection{shader, "uPreviousPlanarReflection"};
    int hasPlanarReflection = shader.uniform("uHasPlanarReflection");
    int planarReflectionStrength = shader.uniform("uPlanarReflectionStrength");
    int planarReflectionTransition = shader.uniform("uPlanarReflectionTransition");
    int windowReflectance = shader.uniform("uWindowReflectance");
    int windowBackingTint = shader.uniform("uWindowBackingTint");
    int panorama = shader.uniform("uPanorama");
    int panoramaOffset = shader.uniform("uPanoramaOffset");
    int hasSkyPanorama = shader.uniform("uHasSkyPanorama");
    int skyPanoramaNight = shader.uniform("uSkyPanoramaNight");
};

struct MaterialProgram : SurfaceProgram {
    MaterialProgram()
        : SurfaceProgram(ShaderProgram(shaders::material_vert, shaders::material_frag, "material",
                                       materialTextureSource, skinnedVertexSource)) {}
    SkinningUniforms skin{shader};
    int quad = shader.uniform("uQuad");
    int hasTexture = shader.uniform("uHasTexture");
    int colorIsLinear = shader.uniform("uColorIsLinear");
    int ambient = shader.uniform("uAmbient");
    int vertexLighting = shader.uniform("uVertexLighting");
    int baseAlpha = shader.uniform("uBaseAlpha");
    int doubleSided = shader.uniform("uDoubleSided");
    int silhouetteOutline = shader.uniform("uSilhouetteOutline");
    int time = shader.uniform("uTime");
    int heat = shader.uniform("uHeat");
    int emissiveTexture = shader.uniform("uEmissiveTexture");
    int hasEmissiveTexture = shader.uniform("uHasEmissiveTexture");
    int emissiveFactor = shader.uniform("uEmissiveFactor");
};

struct ModelProgram : LitProgram {
    ModelProgram()
        : LitProgram(ShaderProgram(shaders::model_vert, shaders::model_frag, "model", litTextureSource,
                                   skinnedVertexSource)) {}
    SkinningUniforms skin{shader};
    int texture = shader.uniform("uTexture");
    int color = shader.uniform("uColor");
    int hasTexture = shader.uniform("uHasTexture");
    int alphaCutoff = shader.uniform("uAlphaCutoff");
    int baseAlpha = shader.uniform("uBaseAlpha");
    int doubleSided = shader.uniform("uDoubleSided");
    int silhouetteOutline = shader.uniform("uSilhouetteOutline");
    int sunDir = shader.uniform("uSunDir");
    int ambient = shader.uniform("uAmbient");
    int affine = shader.uniform("uAffine");
    int vertexLighting = shader.uniform("uVertexLighting");
};

struct CubeProgram : LitProgram {
    CubeProgram()
        : LitProgram(
              ShaderProgram(shaders::cube_vert, shaders::cube_frag, "cube", litSource, shaders::vertex_snap_glsl)) {}
    int color = shader.uniform("uColor");
    int sunDir = shader.uniform("uSunDir");
    int ambient = shader.uniform("uAmbient");
    int vertexLighting = shader.uniform("uVertexLighting");
};

struct PresentationProgram {
    PresentationProgram(std::string_view fragment, const char* name)
        : shader(shaders::retro_vert, fragment, name, shaders::presentation_glsl) {}
    ShaderProgram shader;
    int scale = shader.uniform("uScale");
    int texture = shader.uniform("uTexture");
    int lensStrength = shader.uniform("uLensStrength");
    int lensAspect = shader.uniform("uLensAspect");
    int effects = shader.uniform("uEffects");
    int effectsEnabled = shader.uniform("uEffectsEnabled");
};

struct ScreenEffectsProgram {
    ShaderProgram shader{shaders::retro_vert, shaders::screen_effects_frag, "screen effects"};
    int scale = shader.uniform("uScale");
    int depth = shader.uniform("uDepth");
    int surface = shader.uniform("uSurface");
    int camera = shader.uniform("uCamera");
    int view = shader.uniform("uView");
    int occlusion = shader.uniform("uOcclusion");
    int outlineStrength = shader.uniform("uOutlineStrength");
    int outlineWidth = shader.uniform("uOutlineWidth");
};

struct RetroProgram : PresentationProgram {
    RetroProgram() : PresentationProgram(shaders::retro_frag, "retro") {}
    int ditherStrength = shader.uniform("uDitherStrength");
};

struct PresentProgram : PresentationProgram {
    PresentProgram() : PresentationProgram(shaders::present_frag, "presentation") {}
    int antiAliasing = shader.uniform("uAntiAliasing");
};

struct ShadowProgram {
    ShaderProgram shader{shaders::shadow_vert, shaders::shadow_frag, "shadow", {}, skinnedVertexSource};
    SkinningUniforms skin{shader};
    int mvp = shader.uniform("uMvp");
    int texture = shader.uniform("uTexture");
    int textured = shader.uniform("uTextured");
    int opacity = shader.uniform("uOpacity");
    int alphaCutoff = shader.uniform("uAlphaCutoff");
    int baseAlpha = shader.uniform("uBaseAlpha");
    int modelMesh = shader.uniform("uModelMesh");
    int texScale = shader.uniform("uTexScale");
    int texOffset = shader.uniform("uTexOffset");
};

struct Programs {
    PlainProgram plain;
    SpriteProgram sprite;
    RippleProgram ripple;
    SkyProgram sky;
    MenuProgram menu;
    RoadProgram road;
    SkyscraperProgram skyscraper;
    MaterialProgram material;
    ModelProgram model;
    CubeProgram cube;
    ScreenEffectsProgram screenEffects;
    PresentProgram present;
    RetroProgram retro;
    ShadowProgram shadow;
};
} // namespace engine::graphics::detail
