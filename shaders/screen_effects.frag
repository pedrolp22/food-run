#version 330 core

layout(location = 0) out float Attenuation;
uniform sampler2D uDepth;
uniform sampler2D uSurface;
uniform vec3 uCamera; // Near plane, far plane and tangent of half the vertical FOV.
uniform mat4 uView;
uniform vec3 uOcclusion; // View-space radius, strength and bias.
uniform float uOutlineStrength;
uniform int uOutlineWidth;

const ivec2 neighbors[4] = ivec2[](ivec2(-1, 0), ivec2(1, 0), ivec2(0, -1), ivec2(0, 1));
const vec2 kernel[8] = vec2[](
    vec2(1, 0), vec2(0, 1), vec2(-1, 0), vec2(0, -1),
    vec2(.7071, .7071), vec2(-.7071, .7071), vec2(-.7071, -.7071), vec2(.7071, -.7071)
);

float viewDepth(ivec2 pixel) {
    float depth = texelFetch(uDepth, pixel, 0).r;
    return uCamera.x * uCamera.y / max(uCamera.y - depth * (uCamera.y - uCamera.x), .00001);
}

vec3 viewRay(ivec2 pixel, ivec2 size) {
    return vec3((2.0 * vec2(pixel) + 1.0 - vec2(size)) * (uCamera.z / float(size.y)), -1.0);
}

vec3 surfaceNormal(vec4 data, vec3 ray) {
    vec3 normal = normalize(mat3(uView) * (data.rgb * 2.0 - 1.0));
    return dot(normal, ray) > 0.0 ? -normal : normal;
}

bool inside(ivec2 pixel, ivec2 size) {
    return all(greaterThanEqual(pixel, ivec2(0))) && all(lessThan(pixel, size));
}

int surfaceClass(float alpha) {
    return int(round(alpha * 4.0));
}

bool neighboringCoverage(ivec2 pixel, ivec2 size, float depth, float tolerance) {
    return inside(pixel, size) && texelFetch(uSurface, pixel, 0).a > 0.0 &&
           abs(viewDepth(pixel) - depth) < tolerance;
}

float occluderWeight(ivec2 pixel, ivec2 size, float depth) {
    int coverage = surfaceClass(texelFetch(uSurface, pixel, 0).a);
    if (coverage == 0)
        return 0.0;
    if (coverage >= 3)
        return 1.0;
    float tolerance = .035 + 5.0 * depth * uCamera.z / float(size.y);
    bool across = neighboringCoverage(pixel - ivec2(1, 0), size, depth, tolerance) ||
                  neighboringCoverage(pixel + ivec2(1, 0), size, depth, tolerance);
    bool along = neighboringCoverage(pixel - ivec2(0, 1), size, depth, tolerance) ||
                 neighboringCoverage(pixel + ivec2(0, 1), size, depth, tolerance);
    return across && along ? .40 : 0.0;
}

void main() {
    Attenuation = 1.0;
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    ivec2 size = textureSize(uDepth, 0);
    vec4 surface = texelFetch(uSurface, pixel, 0);
    int coverage = surfaceClass(surface.a);
    if (coverage == 0)
        return; // Sky, sprite art and blended surfaces.

    float depth = viewDepth(pixel);
    float outlineFade = 1.0 - smoothstep(30.0, 85.0, depth);
    float aoFade = 1.0 - smoothstep(24.0, 52.0, depth);
    bool outline = uOutlineStrength > 0.0 && outlineFade > 0.0;
    bool ao = uOcclusion.y > 0.0 && aoFade > 0.0;
    if (!outline && !ao)
        return;

    vec3 ray = viewRay(pixel, size);
    vec3 position = ray * depth;
    vec3 normal = surfaceNormal(surface, ray);
    float pixelWorld = depth * 2.0 * uCamera.z / float(size.y);
    bool cutout = coverage <= 2;
    bool silhouetteOnly = (coverage & 1) != 0;
    // Keep cutout silhouettes one pixel wide so the ink doesn't consume fine detail.
    int width = cutout ? 1 : uOutlineWidth;
    float outlineFootprint = pixelWorld * float(width);
    float edge = 0.0;
    if (outline || cutout) {
        // Thin hair and whiskers need neighboring coverage on both axes to receive ink or AO.
        bvec2 supported = bvec2(!cutout);
        for (int i = 0; i < 4; ++i) {
            ivec2 adjacent = pixel + neighbors[i] * width;
            if (!inside(adjacent, size))
                continue;
            float otherDepth = viewDepth(adjacent);
            vec4 other = texelFetch(uSurface, adjacent, 0);
            vec3 otherRay = viewRay(adjacent, size);
            vec3 delta = otherRay * otherDepth - position;
            float separation = otherDepth - depth;
            float planeChange = dot(normal, delta);
            bool otherSurface = other.a > 0.0;
            float facing = otherSurface ? dot(normal, surfaceNormal(other, otherRay)) : 0.0;
            if (cutout && facing > .70 &&
                abs(separation) < .035 + 2.5 * pixelWorld && abs(planeChange) < .022 + pixelWorld)
                supported[i / 2] = true;
            if (outline) {
                if (silhouetteOnly && (surfaceClass(other.a) & 1) != 0)
                    continue;
                // Draw on the nearer surface. Use the surface plane to reject
                // smooth depth gradients on roads and other grazing surfaces.
                float silhouette = smoothstep(.025 + outlineFootprint, .12 + 2.5 * outlineFootprint, separation);
                silhouette *= smoothstep(.015 + outlineFootprint * .3, .08 + outlineFootprint, abs(planeChange));
                float crease = !silhouetteOnly && otherSurface && separation >= 0.0
                             ? .74 * (1.0 - smoothstep(.30, .76, facing)) *
                               (1.0 - smoothstep(.035 + outlineFootprint, .15 + 3.0 * outlineFootprint, separation))
                             : 0.0;
                edge = max(edge, max(silhouette, crease));
            }
        }
        if (!all(supported))
            return;
    }

    if (ao) {
        float radius = uOcclusion.x;
        float radiusPixels = clamp(radius / pixelWorld, 1.5, 20.0);
        float occlusion = 0.0;
        for (int i = 0; i < 8; ++i) {
            float ring = i < 4 ? .44 : .86;
            ivec2 samplePixel = pixel + ivec2(round(kernel[i] * (radiusPixels * ring)));
            if (!inside(samplePixel, size))
                continue;
            float sampleDepth = viewDepth(samplePixel);
            vec3 delta = viewRay(samplePixel, size) * sampleDepth - position;
            float distanceSquared = dot(delta, delta);
            // Reject flat and distant samples before fetching surface coverage.
            float height = dot(normal, delta) - uOcclusion.z;
            if (height <= 0.0 || distanceSquared >= radius * radius)
                continue;
            float elevation = height * inversesqrt(max(distanceSquared, .00001));
            float nearWeight = 1.0 - smoothstep(.12 * radius * radius, radius * radius, distanceSquared);
            occlusion += elevation * nearWeight * occluderWeight(samplePixel, size, sampleDepth);
        }
        Attenuation -= min(.26, occlusion * uOcclusion.y * .32) * aoFade * (cutout ? .65 : 1.0);
    }
    Attenuation *= 1.0 - edge * uOutlineStrength * outlineFade * (cutout ? .82 : 1.0);
}
