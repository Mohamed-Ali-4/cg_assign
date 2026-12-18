#version 330 core
// floor.frag - procedural tiled floor that fades into the background colour.
in vec3 vWorld;
out vec4 fragColor;
uniform vec3 uCamPos;
uniform vec3 uFogColor;
void main() {
    vec2 g = floor(vWorld.xz * 2.0);
    float chk = mod(g.x + g.y, 2.0);
    vec3 col = mix(vec3(0.55, 0.56, 0.58), vec3(0.68, 0.69, 0.71), chk);
    // thin grout lines
    vec2 f = fract(vWorld.xz * 2.0);
    float line = step(0.97, max(f.x, f.y));
    col *= 1.0 - 0.15 * line;
    float dist = length(vWorld.xz - uCamPos.xz);
    float fog = clamp((dist - 6.0) / 14.0, 0.0, 1.0);
    fragColor = vec4(mix(col, uFogColor, fog), 1.0);
}
