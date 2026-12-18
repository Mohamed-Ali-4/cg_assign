#version 330 core
// mesh.frag - Blinn-Phong shading for solid objects.
in vec3 vWorld;
in vec3 vNormal;
out vec4 fragColor;

uniform vec3 uColor;
uniform vec3 uLightDir;
uniform vec3 uCamPos;
uniform int  uShadowPass;

void main() {
    if (uShadowPass == 1) { fragColor = vec4(0.0, 0.0, 0.0, 0.35); return; }
    vec3 n = normalize(vNormal);
    vec3 v = normalize(uCamPos - vWorld);
    float diff = max(dot(n, uLightDir), 0.0);
    vec3 h = normalize(uLightDir + v);
    float spec = pow(max(dot(n, h), 0.0), 64.0) * 0.5;
    vec3 col = uColor * (0.25 + 0.8 * diff) + vec3(spec);
    fragColor = vec4(col, 1.0);
}
