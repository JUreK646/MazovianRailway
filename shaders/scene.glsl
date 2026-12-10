// Dane sceny: rysowania, instancje, materialy, swiatla (SSBO).
#ifndef SCENE_GLSL
#define SCENE_GLSL

#define DF_INSTANCED      1u
#define DF_NO_SHADOW_RECV 2u
#define DF_HIGHLIGHT      4u

struct DrawData {
    mat4 model;
    mat4 prevModel;
    vec4 highlight;
    uint material;
    uint flags;
    uint instanceOffset;
    uint objectId;
};

// Flagi tekstur materialu
#define MT_BASE  1
#define MT_NORM  2
#define MT_MR    4
#define MT_EMIS  8
#define MT_OCC   16

struct Material {
    vec4 baseColor;   // liniowy rgb, a = alfa
    vec4 emissive;    // liniowy rgb * sila, w = skala normalnych
    vec4 pbr;         // x metal, y szorstkosc, z sila okluzji, w prog alfa
    ivec4 info;       // x shading, y tryb alfa, z flagi tekstur, w dwustronny
    vec4 params[4];
};

layout(std430, binding = 3) readonly buffer MaterialsSSBO { Material materials[]; };
layout(std430, binding = 4) readonly buffer DrawsSSBO { DrawData draws[]; };
layout(std430, binding = 5) readonly buffer InstancesSSBO { mat4 instances[]; };

#endif
