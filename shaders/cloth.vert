#version 330 core
// cloth.vert - positions/normals come straight from the solver's buffers (no copy).
layout(location = 0) in vec4 aPos;     // xyz + inverse mass
layout(location = 1) in vec4 aNormal;
layout(location = 2) in vec2 aUV;

uniform mat4 uViewProj;
uniform mat4 uShadowMat;   // planar shadow projection (identity when drawing normally)

out vec3 vWorld;
out vec3 vNormal;
out vec2 vUV;

void main() {
    vec4 world = uShadowMat * vec4(aPos.xyz, 1.0);
    vWorld = world.xyz / world.w;
    vNormal = aNormal.xyz;
    vUV = aUV;
    gl_Position = uViewProj * world;
}
