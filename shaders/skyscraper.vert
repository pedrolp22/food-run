#version 330 core
layout (location = 0) in vec3 aPosition;
layout (location = 1) in vec2 aTexCoord;

uniform mat4 uMvp;
uniform mat4 uModel;
uniform mat4 uLightViewProj;
uniform mat4 uPlanarReflectionViewProjection;
uniform mat4 uPreviousPlanarReflectionViewProjection;
uniform float uPlanarReflectionTransition;
uniform bool uHasPlanarReflection;
out vec4 vShadowPosition;
out vec3 vDitherPosition;
uniform vec2 uTexScale;
uniform vec2 uTexOffset;
uniform vec2 uFacadeVerticalRange;

out vec2 vTexCoord;
noperspective out vec2 vAffineTexCoord;
out vec2 vFacadeUv;
out vec3 vWorldPosition;
out vec3 vPlanarPosition;
out vec3 vPreviousPlanarPosition;

void main() {
    vDitherPosition = surfaceDitherPosition(aPosition, uModel);
    vec4 worldPosition = uModel * vec4(aPosition, 1.0);
    clipReflection(worldPosition);
    vWorldPosition = worldPosition.xyz;
    vPlanarPosition = uHasPlanarReflection ? (uPlanarReflectionViewProjection * worldPosition).xyw : vec3(0.0);
    vPreviousPlanarPosition = uHasPlanarReflection && uPlanarReflectionTransition < 1.0
                                 ? (uPreviousPlanarReflectionViewProjection * worldPosition).xyw : vec3(0.0);
    vFacadeUv = vec2(aTexCoord.x, mix(uFacadeVerticalRange.x, uFacadeVerticalRange.y, aTexCoord.y));
    vShadowPosition = uLightViewProj * worldPosition;
    gl_Position = snapVertex(uMvp * vec4(aPosition, 1.0));
    vTexCoord = aTexCoord * uTexScale + uTexOffset;
    vAffineTexCoord = vTexCoord;
}
