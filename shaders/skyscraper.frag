#version 330 core

in vec2 vTexCoord;
noperspective in vec2 vAffineTexCoord;
in vec2 vFacadeUv;
in vec3 vWorldPosition;
in vec3 vPlanarPosition;
in vec3 vPreviousPlanarPosition;
layout(location = 0) out vec4 FragColor;

uniform sampler2D uTexture;
uniform float uLod;
uniform float uAmbientLight;
uniform float uAlpha;
uniform float uAlphaCutoff;
uniform float uAffine;
uniform bool uReceivesShadow;
uniform vec3 uColor;
uniform vec3 uFaceNormal;
uniform float uSurfaceRoughness;
uniform float uSurfaceMetallic;
uniform float uSurfaceReflectivity;
uniform float uSurfaceReflectance;
uniform float uWindowRoughness;
uniform float uWindowReflectivity;
uniform bool uHasWindows;
uniform sampler2D uGlassMap;
uniform bool uHasGlassMap;
uniform int uMaxGlassLod;
uniform float uHaze;
uniform samplerCube uWorldReflection;
uniform bool uHasWorldReflection;
uniform float uWorldReflectionMaxLod;
uniform sampler2D uPlanarReflection;
uniform bool uHasPlanarReflection;
uniform float uPlanarReflectionMaxLod;
uniform float uPlanarReflectionStrength;
uniform vec2 uPlanarReflectionTextureScale;
uniform sampler2D uPreviousPlanarReflection;
uniform float uPreviousPlanarReflectionMaxLod;
uniform vec2 uPreviousPlanarReflectionTextureScale;
uniform float uPlanarReflectionTransition;
uniform float uWindowReflectance;
uniform float uWindowBackingTint;
uniform bool uHasSkyPanorama;
uniform float uSkyPanoramaNight;

vec4 samplePlanarCapture(sampler2D image, vec3 position, vec2 textureScale, float maxLod, float roughness,
                         float glass, out float coverage) {
    // Use the capture's mirrored projection and differentiate before any per-pixel early return.
    vec2 uv = position.xy / max(position.z, 0.00001) * 0.5 + 0.5;
    vec2 uvFootprint = fwidth(uv);
    coverage = 0.0;
    if (glass <= 0.0 || position.z <= 0.0 || any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) {
        return vec4(0.0);
    }
    vec2 allocation = vec2(textureSize(image, 0));
    vec2 viewSize = allocation * textureScale;
    vec2 footprint = uvFootprint * viewSize;
    float pixelLod = log2(max(1.0, max(footprint.x, footprint.y)));
    float lod = min(max(pixelLod, (roughness * roughness) * maxLod), maxLod);
    // The pooled texture may extend past the populated viewport.
    vec2 radius = vec2(exp2(lod) * 0.5) / allocation;
    vec2 sampleUv = clamp(uv * textureScale, radius, textureScale - radius);
    vec2 edge = min(uv, 1.0 - uv) * viewSize;
    coverage = smoothstep(0.0, 1.5, min(edge.x, edge.y));
    return textureLod(image, sampleUv, lod) * coverage;
}

void main() {
    vec2 tc = mix(vTexCoord, vAffineTexCoord, uAffine);
    vec4 texel = sampleSurfaceLod(uTexture, tc, uLod, vTexCoord);
    if (texel.a < uAlphaCutoff) { discard; }
    vec3 base = texel.rgb;
    // Authored masks decouple material identity from the albedo's blue palette.
    // Unmapped callers retain the scalar window finish and color-mask fallback.
    float glass = uHasGlassMap ? sampleMaterialData(uGlassMap, tc, vTexCoord, uMaxGlassLod).r
                              : (uHasWindows ? smoothstep(0.12, 0.22, base.b - max(base.r, base.g)) : 0.0);
    vec3 albedo = linearColor(base) * linearColor(uColor);
    // An opaque, tinted backing under a dielectric glass coat; towers do not
    // have modeled interiors. The blue pigment does not tint the sun reflection.
    albedo *= mix(1.0, uWindowBackingTint, glass);
    float roughness = mix(uSurfaceRoughness, uWindowRoughness, glass);
    float metallic = uSurfaceMetallic * (1.0 - glass);
    float reflectivity = mix(uSurfaceReflectivity, uWindowReflectivity, glass);
    vec3 properties = materialProperties(tc, vTexCoord);
    bool mappedFacade = uHasGlassMap && uHasMaterialMap;
    if (mappedFacade) {
        // The packed map defines every pane and frame, using the shared factors.
        roughness = uSurfaceRoughness * properties.x;
        metallic = uSurfaceMetallic * properties.y;
        reflectivity = uSurfaceReflectivity * properties.z;
    } else {
        roughness *= mix(properties.x, 1.0, glass);
        metallic *= properties.y;
        reflectivity *= mix(properties.z, 1.0, glass);
    }
    vec3 geometricNormal = normalize(uFaceNormal);
    vec3 mappedNormal = materialNormal(tc, vTexCoord, geometricNormal, vWorldPosition);
    vec3 normal = mappedFacade ? mappedNormal : normalize(mix(mappedNormal, geometricNormal, glass));
    float noL = max(dot(normal, uSunDir), 0.0);
    float visibility = uReceivesShadow ? sunVisibility(noL) : 1.0;
    float ambient = clamp(uAmbientLight, 0.0, 1.0);
    vec2 shade = vec2(ambient, (1.0 - ambient) * noL);
    // Foundation occlusion only affects indirect light, independent of UV tiling.
    float occlusion = mix(0.82 + 0.18 * smoothstep(0.0, 0.45, vFacadeUv.y), 1.0, abs(normal.y));
    occlusion *= mappedFacade ? materialOcclusion(tc, vTexCoord)
                              : mix(materialOcclusion(tc, vTexCoord), 1.0, glass);
    vec3 toCamera = uCameraPosition - vWorldPosition;
    vec3 view = toCamera / max(length(toCamera), 0.00001);
    MaterialBrdf material = materialBrdf(albedo, normal, view, roughness, metallic, reflectivity,
                                           mix(uSurfaceReflectance, uWindowReflectance, glass));
    roughness = material.roughness;
    vec4 localCapture = vec4(0.0);
    if (uHasPlanarReflection && uPlanarReflectionStrength > 0.0) {
        float coverage;
        localCapture = samplePlanarCapture(uPlanarReflection, vPlanarPosition, uPlanarReflectionTextureScale,
                                           uPlanarReflectionMaxLod, roughness, glass, coverage);
        if (uPlanarReflectionTransition < 1.0) {
            float previousCoverage;
            vec4 previous = samplePlanarCapture(uPreviousPlanarReflection, vPreviousPlanarPosition,
                                                uPreviousPlanarReflectionTextureScale, uPreviousPlanarReflectionMaxLod,
                                                roughness, glass, previousCoverage);
            // Coverage of the crop is independent of the captured geometry's alpha. A valid capture fills gaps
            // in the other crop, while a valid sky ray still participates in the blend.
            float mixedCoverage = mix(previousCoverage, coverage, uPlanarReflectionTransition);
            localCapture = mix(previous, localCapture, uPlanarReflectionTransition) *
                           (max(previousCoverage, coverage) / max(mixedCoverage, 0.00001));
        }
        localCapture *= uPlanarReflectionStrength;
    }
    // Local capture color and coverage are premultiplied. Open rays keep sampling the live sky.
    vec3 localReflection = localCapture.rgb;
    float skyWeight = 1.0 - localCapture.a;
    vec3 environment = localReflection;
    if (glass != 1.0 || skyWeight > 0.0) {
        vec3 reflection = reflect(-view, normal);
        vec3 analytic = reflectedEnvironment(reflection, normal, clamp(roughness, 0.08, 1.0));
        vec3 worldEnvironment = analytic;
        if (glass > 0.0 && skyWeight > 0.0) {
            if (uHasWorldReflection) {
                float lod = (roughness * roughness) * uWorldReflectionMaxLod;
                worldEnvironment = textureLod(uWorldReflection, reflection, lod).rgb;
            } else if (reflection.y > -0.08 && uHasCloudSky) {
                vec3 sky = linearColor(sampleCloudSky(reflection));
                worldEnvironment = mix(analytic, sky, smoothstep(-0.08, 0.04, reflection.y));
            } else if (reflection.y > -0.08 && uHasSkyPanorama) {
                vec3 sky = linearColor(panoramaNight(samplePanorama(reflection), uSkyPanoramaNight));
                worldEnvironment = mix(analytic, sky, smoothstep(-0.08, 0.04, reflection.y));
            }
        }
        // Filtered pane edges share one mask for the finished reflection.
        environment = mix(analytic, worldEnvironment * skyWeight + localReflection, glass);
    }
    float geometricLight = max(dot(geometricNormal, uSunDir), 0.0);
    vec3 radiance = materialRadianceEnvironment(material, normal, vWorldPosition, view, shade, geometricLight,
                                               visibility, occlusion, environment);
    vec3 surface = mix(displayColor(radiance), uHazeColor, clamp(uHaze, 0.0, 1.0));
    FragColor = vec4(distanceFog(surface), uAlpha);
    writeQuadSurface(uAlpha, uAlphaCutoff);
}
