// Mapy cieni - tylko test alfa (glebokosc zapisuje rasteryzacja).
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

layout(binding = 0) uniform sampler2D tBase;

void main() {
#ifdef ALPHA_MASK
    Material mt = materials[draws[vi.drawId].material];
    float a = mt.baseColor.a * vi.color.a;
    if ((mt.info.z & MT_BASE) != 0) a *= texture(tBase, vi.uv0).a;
    if (a < mt.pbr.w) discard;
#endif
}
