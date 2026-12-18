#version 330 core
// mesh.vert - solid objects (sphere, pole, rail).
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;

uniform mat4 uModel;
uniform mat4 uViewProj;
uniform mat4 uShadowMat;

out vec3 vWorld;
out vec3 vNormal;

void main() {
    vec4 world = uShadowMat * (uModel * vec4(aPos, 1.0));
    vWorld = world.xyz / world.w;
    vNormal = mat3(transpose(inverse(uModel))) * aNormal;
    gl_Position = uViewProj * world;
}
