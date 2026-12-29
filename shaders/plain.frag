#version 330 core

layout(location = 0) out vec4 FragColor;
uniform vec3 uColor;
uniform float uAlpha;

uniform float uLight;
uniform float uAmbientLight;
uniform bool uReceivesShadow;

void main() {
    float light = uReceivesShadow ? shadowedLight(uLight, uAmbientLight) : uLight;
    FragColor = vec4(distanceFog(uColor * light), uAlpha);
    writeQuadSurface(uAlpha, 0.0);
}
