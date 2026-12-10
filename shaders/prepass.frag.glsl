// Prepass glebokosci: normalne w przestrzeni widoku (dla SSAO) + wektory ruchu (dla TAA).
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
    vec4 curClip;
    vec4 prevClip;
    flat uint drawId;
} vi;

layout(binding = 0) uniform sampler2D tBase;
layout(binding = 1) uniform sampler2D tNormal;

layout(location = 0) out vec2 oNormal;
layout(location = 1) out vec2 oVelocity;

void main() {
    Material mt = materials[draws[vi.drawId].material];
#ifdef ALPHA_MASK
    float a = mt.baseColor.a * vi.color.a;
    if ((mt.info.z & MT_BASE) != 0) a *= texture(tBase, vi.uv0).a;
    if (a < mt.pbr.w) discard;
#endif
    vec3 N = normalize(vi.normal);
    if (!gl_FrontFacing) N = -N;
    if ((mt.info.z & MT_NORM) != 0) {
        vec3 T = vi.tangent.xyz;
        T = normalize(T - N * dot(N, T));
        vec3 B = cross(N, T) * vi.tangent.w;
        vec3 tn = texture(tNormal, vi.uv0).xyz * 2.0 - 1.0;
        tn.xy *= mt.emissive.w;
        N = normalize(mat3(T, B, N) * tn);
    }
    oNormal = octEncode(normalize(mat3(uView) * N));
    vec2 a0 = vi.curClip.xy / vi.curClip.w;
    vec2 b0 = vi.prevClip.xy / vi.prevClip.w;
    oVelocity = (a0 - b0) * 0.5;
}
