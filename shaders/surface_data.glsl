uniform mat4 uModel;
layout(location = 1) out vec4 SurfaceData;

void writeSurface(vec3 normal, float opacity, float alphaCutoff, bool silhouetteOnly) {
    // Alpha stores a surface class in quarters: none, cutout (1–2) or opaque (3–4).
    // Odd values mark geometry that only receives ink along its silhouette.
    int coverage = opacity < 0.999 ? 0 : (alphaCutoff > 0.0 ? 2 : 4) - int(silhouetteOnly);
    SurfaceData = vec4(normal * 0.5 + 0.5, float(coverage) * .25);
}

void writeSurface(vec3 normal, float opacity, float alphaCutoff) {
    writeSurface(normal, opacity, alphaCutoff, false);
}

void writeQuadSurface(float opacity, float alphaCutoff) {
    writeSurface(normalize(cross(uModel[0].xyz, uModel[1].xyz)), opacity, alphaCutoff);
}
