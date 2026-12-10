#pragma once
// Wewnetrzne struktury renderera G1 (wspolne dla renderer*.cpp). Nie jest czescia kontraktu.
#include "gfx/renderer.h"
#include "gfx/gl.h"
#include "gfx/gl_util.h"

#include <array>
#include <chrono>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace gfx {

constexpr float kEmissiveScale = 3.0f;
constexpr float kBaseExposure = 0.42f;
constexpr int kMaxLights = 64;
constexpr int kClusterX = 16, kClusterY = 9, kClusterZ = 24;
constexpr float kClusterNear = 0.1f, kClusterFar = 400.f;
constexpr int kMaxVolumes = 8;
constexpr int kMaxSpotShadows = 4;
constexpr uint32_t DF_INSTANCED = 1, DF_NO_SHADOW_RECV = 2, DF_HIGHLIGHT = 4;

struct GpuVertex {
    float px, py, pz;
    uint32_t n, t;
    float u0, v0, u1, v1;
    uint32_t c;
};
static_assert(sizeof(GpuVertex) == 40, "GpuVertex");

struct MeshRec {
    uint32_t baseVertex = 0, firstIndex = 0, indexCount = 0, vertexCount = 0, vtxCap = 0, idxCap = 0;
    AABB bounds;
    glm::vec3 center{0.f};
    float radius = 0.f;
};
struct TexRec {
    GLuint tex = 0;
    int w = 0, h = 0;
    bool mips = false;
};
struct TexSet {
    std::array<TextureId, 5> ids{};  // base, normal, mr, emissive, occlusion
};
struct MatRec {
    MaterialDesc desc;
    uint32_t texSet = 0;
    bool blend = false, mask = false, noCast = false;
};
struct GpuMaterial {
    glm::vec4 baseColor, emissive, pbr;
    glm::ivec4 info;
    glm::vec4 params[4];
};
static_assert(sizeof(GpuMaterial) == 128, "GpuMaterial");

struct InstChunk {
    uint32_t first = 0, count = 0;
    glm::vec3 center{0.f};
    float radius = 0.f;
};
struct InstSetRec {
    MeshId mesh = kInvalid;
    MaterialId mat = kInvalid;
    DrawFlags flags;
    uint32_t offset = 0, count = 0;
    std::vector<InstChunk> chunks;
};

struct GpuDraw {
    glm::mat4 model, prevModel;
    glm::vec4 highlight;
    uint32_t material, flags, instanceOffset, objectId;
};
static_assert(sizeof(GpuDraw) == 160, "GpuDraw");

struct DrawItem {
    MeshId mesh;
    MaterialId mat;
    uint32_t instCount;
    glm::vec3 center;
    float radius;
    float viewDepth;
    bool castShadow, highlight, visible;
};

struct IndirectCmd {
    uint32_t count, instanceCount, firstIndex;
    int32_t baseVertex;
    uint32_t baseInstance;
};

struct Batch {
    uint64_t key;
    const glu::Program* prog;
    uint32_t texSet;
    bool cull;
    uint32_t cmdOffset, cmdCount;
};

struct GpuLight {
    glm::vec4 posRange, colorType, dirShadow, spot;
};

struct FrameUBO {
    glm::mat4 view, proj, viewProj, invView, invProj, invViewProj, viewProjNJ, prevViewProjNJ;
    glm::mat4 shadowMat[4];
    glm::mat4 spotShadowMat[4];
    glm::mat4 volumes[8];
    glm::vec4 volParams[8];
    glm::vec4 cascadeSplits, cascadeTexel, shadowParams, camPos, sunDir, sunColor, fogParams, screen, jitter, misc,
        cluster, clusterZ, flags, skyParams, counts, cloudSun;
};

struct GpuTimers {
    static constexpr int kRing = 4, kMax = 24;
    GLuint q[kRing][kMax] = {};
    const char* names[kRing][kMax] = {};
    int n[kRing] = {};
    int frame = 0;
    const char* lastNames[kMax] = {};
    float lastMs[kMax] = {};
    int lastN = 0;
    float total = 0.f;
    float smoothTotal = 0.f;
};

struct Targets {
    int w = 0, h = 0, ow = 0, oh = 0;
    GLuint depth = 0, normal = 0, velocity = 0, hdr = 0;
    GLuint fboPre = 0, fboLit = 0;
    GLuint ao[2] = {}, fboAo[2] = {};
    GLuint hist[2] = {}, fboHist[2] = {};
    int histIdx = 0;
    bool histValid = false;
    std::vector<GLuint> bloom, fboBloom;
    std::vector<glm::ivec2> bloomSize;
    GLuint lum = 0, fboLum = 0;
    int lumLevels = 1;
    GLuint expo[2] = {}, fboExpo[2] = {};
    int expoIdx = 0;
    bool expoValid = false;
    GLuint mask = 0, fboMask = 0, maskBlur[2] = {}, fboMaskBlur[2] = {};
    GLuint ldr = 0, fboLdr = 0;
};

struct Renderer::Impl {
    // --- ustawienia ---
    int outW = 0, outH = 0;
    Quality q = Quality::High;
    RenderSettings S;

    // --- geometria (wspolne bufory) ---
    GLuint vao = 0, vbo = 0, ibo = 0;
    uint32_t vtxCap = 0, idxCap = 0, vtxUsed = 0, idxUsed = 0;
    std::vector<MeshRec> meshes;
    std::vector<TexRec> textures;
    std::vector<MatRec> materials;
    std::vector<GpuMaterial> gpuMaterials;
    bool materialsDirty = true;
    std::vector<TexSet> texSets;
    std::map<std::array<TextureId, 5>, uint32_t> texSetLookup;
    std::vector<InstSetRec> instSets;
    std::vector<glm::mat4> instances;
    bool instancesDirty = false;
    GLuint whiteTex = 0, flatNormalTex = 0, blackTex = 0, noiseTex = 0, detailTex = 0;

    // --- bufory GPU ---
    GLuint uboFrame = 0, ssboMaterials = 0, ssboDraws = 0, ssboInstances = 0, ssboLights = 0, ssboClusters = 0, indirectBuf = 0;
    GLuint lineVao = 0, lineVbo = 0, emptyVao = 0;
    size_t drawsCap = 0, indirectCap = 0, materialsCap = 0, instancesCap = 0;

    // --- klatka ---
    Camera cam;
    Environment env;
    float time = 0.f, dt = 0.f;
    uint32_t frameIndex = 0;
    std::vector<DrawItem> items;
    std::vector<GpuDraw> gpuDraws;
    std::vector<float> lines;
    std::vector<PointLight> pointLights;
    std::vector<SpotLight> spotLights;
    std::vector<std::pair<glm::mat4, glm::vec2>> volumes;
    // poprzednie macierze modeli (wektory ruchu): per siatka, kolejnosc wystapien
    std::vector<std::vector<glm::mat4>> prevModels, curModels;
    std::vector<MeshId> touchedPrev, touchedCur;
    std::vector<uint32_t> occ;
    glm::mat4 prevViewProjNJ{1.f};
    bool havePrev = false;
    FrameStats st;
    std::chrono::steady_clock::time_point cpuStart;
    float cpuAccum = 0.f;

    // --- programy ---
    std::map<std::string, glu::Program> programs;
    const glu::Program* prog(const std::string& vs, const std::string& fs, const std::string& defines = "");

    // --- cele renderowania ---
    Targets T;
    GLuint shadowTex = 0;
    GLuint shadowFbo[4] = {};
    int shadowRes = 0;
    GLuint spotTex = 0;
    GLuint spotFbo[kMaxSpotShadows] = {};
    int spotRes = 0;
    glm::mat4 cascadeVP[4];
    glm::mat4 cascadeLV[4];
    bool cascValid = false;
    int cascCountPrev = 0, cascResPrev = 0;
    glm::vec3 cascSunDir{0.f};
    float timerWaitMs = 0.f;
    double acmrBefore = 0.0, acmrAfter = 0.0, acmrTris = 0.0;
    glm::mat4 spotVP[kMaxSpotShadows];
    int spotCount = 0;
    FrameUBO ubo{};

    // --- otoczenie / IBL ---
    GLuint skyCube = 0, envCube = 0, irrCube = 0, prefCube = 0, brdfLut = 0, cubeFbo = 0;
    int skySize = 128, envSize = 256, irrSize = 32, prefSize = 128, prefLevels = 6;
    bool envValid = false;
    glm::vec3 envSunDir{0.f};
    float envTurb = -1.f, envCloud = -1.f, envSunI = -1.f, envSkyI = -1.f, envTime = -100.f;
    bool envClouds = true;
    glm::vec3 sunIllum{0.f}, cloudSun{0.f};
    float sunVisible = 0.f;
    int envUpdates = 0;

    GpuTimers timers;
    bool timersOk = false;
    bool debugUiOpen = true;
    std::string lastShaderError;

    // --- metody (renderer_frame.cpp / renderer_env.cpp) ---
    void ensureTargets();
    void destroyTargets();
    void ensureShadowMaps();
    void uploadMaterialsIfDirty();
    void computeSun();
    void updateEnvironment(bool force);
    void createBrdfLut();
    void timerMark(const char* name);
    void timerBeginFrame();
    void renderFrame();
    uint32_t texSetFor(const MaterialDesc& d);
    void bindTexSet(uint32_t ts);
    GpuMaterial packMaterial(const MaterialDesc& d) const;
    void uploadMesh(MeshRec& mr, const MeshData& d);
};

void applyQualityPreset(RenderSettings& s, Quality q);
uint32_t packSnorm(const glm::vec4& v);
void computeTangentsFor(std::vector<Vertex>& v, const std::vector<uint32_t>& idx);
void optimizeMesh(std::vector<Vertex>& verts, std::vector<uint32_t>& idx);
float simulateAcmr(const std::vector<uint32_t>& idx, size_t nv, int cacheSize);

}  // namespace gfx
