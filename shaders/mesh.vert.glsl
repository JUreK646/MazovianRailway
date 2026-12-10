// Wspolny shader wierzcholkow siatek (prepass, cienie, oswietlenie, maska podswietlenia).
// Indeks rysowania przychodzi w gl_BaseInstance (polecenia MultiDrawIndirect).
#include "common.glsl"
#include "scene.glsl"

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aNormal;
layout(location = 2) in vec4 aTangent;
layout(location = 3) in vec2 aUV0;
layout(location = 4) in vec2 aUV1;
layout(location = 5) in vec4 aColor;

out VSOut {
    vec3 worldPos;
    vec3 normal;
    vec4 tangent;
    vec2 uv0;
    vec2 uv1;
    vec4 color;
    vec3 localPos;
#ifdef PREPASS
    vec4 curClip;
    vec4 prevClip;
#endif
    flat uint drawId;
} vo;

#ifdef SHADOW
uniform mat4 uLightViewProj;
#endif
#ifdef MASK
uniform mat4 uMaskViewProj;
#endif

invariant gl_Position;

void main() {
    uint id = uint(gl_BaseInstance);
    mat4 M, PM;
    uint flags = draws[id].flags;
    if ((flags & DF_INSTANCED) != 0u) {
        M = instances[draws[id].instanceOffset + uint(gl_InstanceID)];
        PM = M;
    } else {
        M = draws[id].model;
        PM = draws[id].prevModel;
    }
    vec4 wp = M * vec4(aPos, 1.0);
    vo.drawId = id;
    vo.worldPos = wp.xyz;
    vo.localPos = aPos;
    vo.uv0 = aUV0;
    vo.uv1 = aUV1;
    vo.color = aColor;
#if !defined(SHADOW) || defined(ALPHA_MASK)
    mat3 m3 = mat3(M);
    mat3 nm = mat3(cross(m3[1], m3[2]), cross(m3[2], m3[0]), cross(m3[0], m3[1]));
    float det = dot(m3[0], nm[0]);
    vo.normal = nm * aNormal.xyz * (det < 0.0 ? -1.0 : 1.0);
    vo.tangent = vec4(m3 * aTangent.xyz, aTangent.w < 0.0 ? -1.0 : 1.0);
#else
    vo.normal = vec3(0, 1, 0);
    vo.tangent = vec4(1, 0, 0, 1);
#endif

#if defined(SHADOW)
    gl_Position = uLightViewProj * wp;
#elif defined(MASK)
    gl_Position = uMaskViewProj * wp;
#else
    gl_Position = uViewProj * wp;
#endif
#ifdef PREPASS
    vo.curClip = uViewProjNJ * wp;
    vo.prevClip = uPrevViewProjNJ * (PM * vec4(aPos, 1.0));
#endif
}
