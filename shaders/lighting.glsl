in vec4 vShadowPosition;
in vec3 vDitherPosition;
uniform sampler2DShadow uShadowMap;
uniform sampler2DShadow uFocusMap;
uniform vec4 uShadowFocus;     // Clip-space XY scale and offset.
uniform vec2 uShadowTexelDepth; // Normalized depth per texel in the street and focus maps.
uniform float uShadowDitherStrength = 0.0;
uniform bool uDitheredShadows;
uniform bool uSmoothShadows;
uniform float uDitheredShadowDarkness = 0.8;
uniform float uCelShadingStrength;

float celDiffuse(float direct, float ambient, float lightOnNormal) {
    if (uCelShadingStrength <= 0.0)
        return direct;
    // Soften the band transitions over the projected pixel footprint.
    float width = clamp(fwidth(lightOnNormal), .014, .10);
    const vec3 thresholds = vec3(.14, .46, .77);
    vec3 steps = smoothstep(thresholds - width, thresholds + width, vec3(lightOnNormal));
    float band = dot(steps, vec3(.22, .38, .40));
    return mix(direct, (1.0 - ambient) * band, uCelShadingStrength);
}

float shadowBlend(float visibility, vec3 position, vec3 dx, vec3 dy) {
    if (uDitheredShadows) {
        // Saturn-style mesh transparency leaves alternate native pixels fully lit.
        ivec2 pixel = ivec2(floor(gl_FragCoord.xy));
        return ((pixel.x ^ pixel.y) & 1) == 0 ? visibility : 1.0;
    }
    if (uShadowDitherStrength <= 0.0 || visibility <= 0.0 || visibility >= 1.0) {
        return visibility;
    }
    const int bayer[16] = int[16](
        0, 8, 2, 10,
        12, 4, 14, 6,
        3, 11, 1, 9,
        15, 7, 13, 5);
    // Anchor the pattern to the dominant surface plane. Favor Z, then Y, near ties.
    vec3 normal = abs(cross(dx, dy)) * vec3(0.98, 0.99, 1.0);
    vec2 uv = position.xy;
    vec2 du = dx.xy;
    vec2 dv = dy.xy;
    if (normal.x > normal.y && normal.x > normal.z) {
        uv = position.yz;
        du = dx.yz;
        dv = dy.yz;
    } else if (normal.y > normal.z) {
        uv = position.xz;
        du = dx.xz;
        dv = dy.xz;
    }
    const float density = 48.0; // Fixed cells per world unit in the scaled mesh.
    ivec2 cell = ivec2(floor(uv * density));
    float threshold = (float(bayer[(cell.y & 3) * 4 + (cell.x & 3)]) + 0.5) / 16.0;
    // Fade to continuous coverage before the pattern becomes subpixel.
    vec2 footprint = (abs(du) + abs(dv)) * density;
    float resolved = 1.0 - smoothstep(0.75, 1.5, max(footprint.x, footprint.y));
    float covered = smoothstep(threshold - 1.0 / 32.0, threshold + 1.0 / 32.0, visibility);
    return mix(visibility, covered, uShadowDitherStrength * resolved);
}

float ditheredShadowAmbient(float visibility, float diffuse) {
    // Fade extra checkerboard contrast on surfaces facing away from the sun.
    float facing = smoothstep(0.0, 0.1, diffuse);
    return uDitheredShadows && !uSmoothShadows ? 1.0 - uDitheredShadowDarkness * (1.0 - visibility) * facing : 1.0;
}

float ambientOcclusionVisibility(float visibility, float diffuse) {
    // The mesh holes already have visibility 1. Only covered pixels attenuate the sky fill.
    float facing = uDitheredShadows && !uSmoothShadows ? smoothstep(0.0, 0.1, diffuse) : 1.0;
    return 1.0 - 0.42 * facing * (1.0 - visibility);
}

// Adjacent tent weights are paired so each hardware comparison filters four texels.
vec3 shadowTaps(float f, out vec3 weights) {
    weights = vec3(4.0 - 3.0 * f, 7.0, 1.0 + 3.0 * f);
    return vec3(-2.0, 0.0, 2.0) + vec3(3.0 - 2.0 * f, 3.0 + f, f) / weights - f;
}

float filteredShadow(sampler2DShadow map, vec3 position, vec2 gradient, float texelDepth,
                     float diffuse, bool detailed) {
    vec2 size = vec2(textureSize(map, 0));
    vec2 f = fract(position.xy * size - 0.5);
    // Correct depth across the receiver plane. Bound the slope near grazing angles.
    vec2 slope = clamp(gradient / size, -4.0 * texelDepth, 4.0 * texelDepth);
    position.z -= dot(abs(slope), vec2(0.5)) + texelDepth * mix(0.20, 0.08, diffuse);
    if (!detailed) {
        // Separable [1, 2, 1] street filter in four comparisons.
        vec2 upper = 1.0 + 2.0 * f;
        vec2 a = -1.0 + (2.0 - f) / (4.0 - upper) - f;
        vec2 b = 1.0 + f / upper - f;
        vec3 dx = vec3(1.0 / size.x, 0.0, slope.x);
        vec3 dy = vec3(0.0, 1.0 / size.y, slope.y);
        float lo = mix(textureLod(map, position + a.x * dx + a.y * dy, 0.0),
                       textureLod(map, position + b.x * dx + a.y * dy, 0.0), upper.x * 0.25);
        float hi = mix(textureLod(map, position + a.x * dx + b.y * dy, 0.0),
                       textureLod(map, position + b.x * dx + b.y * dy, 0.0), upper.x * 0.25);
        return mix(lo, hi, upper.y * 0.25);
    }
    // A wider [1, 3, 4, 3, 1] filter softens the fine map without losing thin shadows.
    vec3 wx, wy;
    vec3 x = shadowTaps(f.x, wx);
    vec3 y = shadowTaps(f.y, wy);
    float blocked = 0.0;
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < 3; ++i) {
            vec2 offset = vec2(x[i], y[j]);
            vec3 tap = position + vec3(offset / size, dot(offset, slope));
            blocked += wx[i] * wy[j] * (1.0 - textureLod(map, tap, 0.0));
        }
    }
    return max(0.0, 1.0 - blocked / 144.0);
}

float sunVisibility(float diffuse) {
    if (uShadowTexelDepth.x <= 0.0)
        return 1.0;
    vec3 clip = vShadowPosition.xyz / vShadowPosition.w;
    vec3 plane = cross(dFdx(clip), dFdy(clip));
    vec2 gradient = abs(plane.z) > 1e-12 ? -plane.xy / plane.z : vec2(0.0);
    vec3 dx = dFdx(vDitherPosition), dy = dFdy(vDitherPosition);
    if (any(greaterThanEqual(abs(clip), vec3(1.0))))
        return 1.0;

    vec2 local = clip.xy * uShadowFocus.xy + uShadowFocus.zw;
    float edge = max(abs(local.x), abs(local.y));
    float focus = uShadowTexelDepth.y > 0.0 ? 1.0 - smoothstep(0.72, 0.98, edge) : 0.0;
    float visibility = 1.0;
    if (focus < 1.0)
        visibility = filteredShadow(uShadowMap, clip * 0.5 + 0.5, gradient, uShadowTexelDepth.x, diffuse, false);
    if (focus > 0.0) {
        float detail = filteredShadow(uFocusMap, vec3(local, clip.z) * 0.5 + 0.5,
                                      gradient / uShadowFocus.xy, uShadowTexelDepth.y, diffuse, true);
        visibility = mix(visibility, detail, focus);
    }
    return uSmoothShadows ? visibility : shadowBlend(visibility, vDitherPosition, dx, dy);
}

float shadowedLight(float light, float ambient) {
    float direct = max(light - ambient, 0.0);
    float diffuse = direct / max(1.0 - ambient, 0.0001);
    float visibility = sunVisibility(diffuse);
    return min(light, ambient) * ditheredShadowAmbient(visibility, diffuse) +
           celDiffuse(direct, ambient, diffuse) * visibility;
}
