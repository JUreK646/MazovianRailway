// Maska podswietlenia (poradnik): rgb = kolor, a = 1 widoczne / 0.45 zasloniete. Rozdzielczosc wyjsciowa.
#include "common.glsl"
#include "scene.glsl"

in VSOut {
    vec3 worldPos;
    vec3 normal;
    vec4 tangent;
    vec2 uv0;
    vec2 uv1;
    vec4 color;
    vec3 localPos;
    flat uint drawId;
} vi;

layout(binding = 12) uniform sampler2D tSceneDepth;
layout(location = 0) out vec4 oMask;

void main() {
    vec4 hl = draws[vi.drawId].highlight;
    vec2 uv = gl_FragCoord.xy / uJitter.zw;
    float sceneZ = linearDepth(textureLod(tSceneDepth, uv, 0.0).r);
    float myZ = -(uView * vec4(vi.worldPos, 1.0)).z;
    bool visible = myZ <= sceneZ * 1.015 + 0.02;
    oMask = vec4(hl.rgb, (visible ? 1.0 : 0.45) * saturate(hl.a));
}
