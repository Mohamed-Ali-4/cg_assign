#version 330 core
// cloth.frag - two-sided Blinn-Phong lighting with a procedural fabric texture.
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUV;
out vec4 fragColor;

uniform vec3 uLightDir;    // direction *towards* the light, normalised
uniform vec3 uCamPos;
uniform int  uPattern;     // 0 = striped flag, 1 = checked fabric, 2 = plain curtain
uniform int  uShadowPass;  // 1 -> output flat shadow colour
uniform int  uWire;        // 1 -> wireframe colour

vec3 fabric(vec2 uv) {
    // fine weave: tiny sinusoidal threads in both directions
    float weave = 0.92 + 0.08 * sin(uv.x * 900.0) * sin(uv.y * 900.0);
    vec3 c;
    if (uPattern == 0) {
        // made-up banner design: diagonal two-colour split with a white band
        float d = uv.x - uv.y * 0.8;
        if (abs(d - 0.1) < 0.06) c = vec3(0.96, 0.96, 0.93);
        else c = d < 0.1 ? vec3(0.05, 0.45, 0.42) : vec3(0.95, 0.55, 0.12);
    } else if (uPattern == 1) {
        vec2 g = floor(uv * 12.0);
        float chk = mod(g.x + g.y, 2.0);
        c = mix(vec3(0.75, 0.12, 0.14), vec3(0.95, 0.92, 0.85), chk);
    } else {
        float fold = 0.9 + 0.1 * sin(uv.x * 60.0);
        c = vec3(0.45, 0.28, 0.62) * fold;
    }
    return c * weave;
}

void main() {
    if (uShadowPass == 1) { fragColor = vec4(0.0, 0.0, 0.0, 0.35); return; }
    if (uWire == 1) { fragColor = vec4(0.1, 0.9, 0.4, 1.0); return; }
    vec3 n = normalize(vNormal);
    vec3 v = normalize(uCamPos - vWorld);
    if (dot(n, v) < 0.0) n = -n;               // two-sided: light the side we are looking at
    vec3 base = fabric(vUV);
    float diff = max(dot(n, uLightDir), 0.0);
    vec3 h = normalize(uLightDir + v);
    float spec = pow(max(dot(n, h), 0.0), 24.0) * 0.15;
    vec3 col = base * (0.28 + 0.8 * diff) + vec3(spec);
    fragColor = vec4(pow(col, vec3(1.0 / 1.1)), 1.0);
}
