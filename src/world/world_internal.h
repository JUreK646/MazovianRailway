#pragma once
// ============================================================================
//  SWIAT - wspolne struktury wewnetrzne (tylko src/world/*).
//  "Tor probny Siedlce": lasso = tor odstawczy z hali zajezdni + petla ~11.5 km.
// ============================================================================
#include "world/world.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace world::detail {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.f * kPi;

// ---------------------------------------------------------------- kolory / matematyka
inline float srgbToLin(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
// Kolor wierzcholka podawany w sRGB (0..1), zwracany liniowy (Vertex::color jest liniowy).
inline glm::vec4 lin(float r, float g, float b, float a = 1.f) { return {srgbToLin(r), srgbToLin(g), srgbToLin(b), a}; }
inline glm::vec4 lin(const glm::vec3& c) { return lin(c.r, c.g, c.b); }
inline float sat(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }
inline float sstep(float e0, float e1, float x) {
    float t = sat((x - e0) / (e1 - e0));
    return t * t * (3.f - 2.f * t);
}
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// ---------------------------------------------------------------- szum / losowosc
inline uint32_t hashU(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline uint32_t hash3(int x, int y, int seed) {
    return hashU(uint32_t(x) * 0x8da6b343U ^ hashU(uint32_t(y) * 0xd8163841U ^ hashU(uint32_t(seed) + 0x9e3779b9U)));
}
inline float hashF(int x, int y, int seed) { return float(hash3(x, y, seed) >> 8) * (1.f / 16777216.f); }
float valueNoise(float x, float y, int seed);          // [-1, 1], gladki (kwintyczna interpolacja)
float fbm(float x, float y, int octaves, int seed);    // ~[-1, 1]

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ULL + 1) {}
    uint32_t u() {
        s ^= s << 13; s ^= s >> 7; s ^= s << 17;
        return uint32_t(s >> 32);
    }
    float f() { return float(u() >> 8) * (1.f / 16777216.f); }
    float range(float a, float b) { return a + (b - a) * f(); }
    int irange(int a, int b) { return a + int(u() % uint32_t(b - a + 1)); }
};

// ---------------------------------------------------------------- budowanie siatek
class MeshBuilder {
public:
    std::vector<gfx::Vertex> v;
    std::vector<uint32_t> idx;

    uint32_t vert(const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv, const glm::vec4& c = glm::vec4(1.f)) {
        gfx::Vertex x;
        x.pos = p;
        x.normal = n;
        x.uv0 = uv;
        x.color = c;
        v.push_back(x);
        return uint32_t(v.size() - 1);
    }
    void tri(uint32_t a, uint32_t b, uint32_t c) { idx.insert(idx.end(), {a, b, c}); }
    void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { idx.insert(idx.end(), {a, b, c, a, c, d}); }
    // Plaski czworokat p0..p3 przeciwnie do ruchu wskazowek zegara (patrzac na przod).
    void quadP(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3, const glm::vec4& c,
               glm::vec2 uv0 = {0, 0}, glm::vec2 uv1 = {1, 1});
    // Prostopadloscian [mn, mx] w ukladzie lokalnym M. uvScale: metry na powtorzenie tekstury (0 = 0..1 na scianie).
    void box(const glm::mat4& M, const glm::vec3& mn, const glm::vec3& mx, const glm::vec4& c, float uvScale = 0.f,
             bool bottom = true);
    // Walec/stozek wzdluz lokalnej osi +Y (od y=0 do y=h).
    void cylinder(const glm::mat4& M, float r0, float r1, float h, int sides, const glm::vec4& c, bool caps = true);
    // Rura po lamanej (transport rownolegly ramki).
    void tube(const std::vector<glm::vec3>& pts, float r, int sides, const glm::vec4& c, bool caps = false);
    void rod(const glm::vec3& a, const glm::vec3& b, float r, int sides, const glm::vec4& c, bool caps = false) {
        tube({a, b}, r, sides, c, caps);
    }
    void append(const MeshBuilder& o, const glm::mat4& M, const glm::vec4& tint = glm::vec4(1.f));
    size_t tris() const { return idx.size() / 3; }
    bool empty() const { return idx.empty(); }
    void clear() { v.clear(); idx.clear(); }
    gfx::MeshData data(const std::string& name) const {
        gfx::MeshData d;
        d.vertices = v;
        d.indices = idx;
        d.debugName = name;
        return d;
    }
};

// Uklad lokalny: X = os x, Y = os y, Z = os z, poczatek p.
inline glm::mat4 basis(const glm::vec3& x, const glm::vec3& y, const glm::vec3& z, const glm::vec3& p) {
    glm::mat4 M(1.f);
    M[0] = glm::vec4(x, 0.f);
    M[1] = glm::vec4(y, 0.f);
    M[2] = glm::vec4(z, 0.f);
    M[3] = glm::vec4(p, 1.f);
    return M;
}

// ---------------------------------------------------------------- tekst (atlas czcionki -> quady)
struct Glyph {
    float x0, y0, x1, y1;   // offsety w pikselach wzgledem linii bazowej (y w dol)
    float u0, v0, u1, v1;
    float advance;
};
struct Font {
    std::map<uint32_t, Glyph> glyphs;
    float pixelHeight = 64.f;
    float ascent = 50.f;  // piksele
    gfx::TextureId tex = gfx::kInvalid;
    bool ok = false;
    float width(const std::string& utf8) const;  // w jednostkach "wysokosci wersalikow" = 1
};
// Emisja tekstu: origin = srodek/lewy dolny rog (align: 0 lewo, 1 srodek, 2 prawo), xdir/ydir = osie (jednostkowe),
// capH = wysokosc wersalikow w metrach. Zwraca szerokosc [m].
float emitText(MeshBuilder& mb, const Font& f, const std::string& utf8, const glm::vec3& origin, const glm::vec3& xdir,
               const glm::vec3& ydir, float capH, const glm::vec4& color, int align = 1);

// ---------------------------------------------------------------- tor
struct PathSample {
    glm::vec3 pos{0.f};
    glm::vec3 t{1, 0, 0};
    glm::vec3 up{0, 1, 0};
    glm::vec3 right{0, 0, 1};
    float k = 0.f;      // krzywizna pozioma 1/R, + w lewo
    float grade = 0.f;  // dy/ds
    float cant = 0.f;   // przechylka [m], + = szyna prawa wyzej (luk w lewo)
};

class SampledPath {
public:
    float ds = 0.5f;
    float len = 0.f;
    std::vector<PathSample> tab;
    PathSample at(float s) const;  // s obciete do [0, len]
    // Pozioma prawa strona (bez przechylki).
    glm::vec3 rightH(float s) const;
    glm::vec3 dirH(float s) const;
};

// Element trasy w planie: krzywizna liniowo k0->k1 na dlugosci len, przechylka c0->c1 [m].
struct Elem {
    float len, k0, k1, c0, c1;
};

enum SigType : int { kSigBlock = 0, kSigEntry = 1, kSigExit = 2, kSigDepot = 3 };

class TestTrack final : public Track {
public:
    SampledPath path;       // cale lasso [0, L]
    float Ls = 0.f;         // dlugosc toru odstawczego = poczatek petli (rozjazd R1)
    float Lloop = 0.f;
    std::vector<Station> st;
    std::vector<Signal> sig;
    std::vector<SpeedLimit> lim;
    std::vector<float> loopElemS;  // poczatki elementow petli (s globalne)
    // wazne punkty (s globalne)
    float sBridge0 = 0, sBridge1 = 0;    // most nad Muchawka (przyczolki)
    float sBridgeB0 = 0, sBridgeB1 = 0;  // drugi most (zachodni)
    float sCrossing1 = 0, sCrossing2 = 0;  // przejazdy kolejowo-drogowe
    float sHallEnd = 130.f;              // koniec hali zajezdni (drzwi)
    float sTrainStart = 215.f;           // czolo pociagu na starcie
    float sTurnoutZone = 70.f;           // dlugosc strefy rozjazdu przed Ls

    float length() const override { return path.len; }
    bool isLoop() const override { return true; }
    float loopStartS() const override { return Ls; }
    float wrapS(float s) const override {
        if (s < 0.f) return 0.f;
        if (s <= path.len) return s;
        return Ls + std::fmod(s - Ls, Lloop);
    }
    TrackSample sample(float s) const override;
    float speedLimitKmh(float s) const override;
    bool electrified(float) const override { return true; }
    float contactWireHeight(float) const override { return 5.6f; }
    const std::vector<Station>& stations() const override { return st; }
    const std::vector<Signal>& signals() const override { return sig; }
    const std::vector<SpeedLimit>& speedLimits() const override { return lim; }
};

// Buduje geometrie toru (plan + profil), stacje, semafory, ograniczenia. heightAt = teren naturalny (do profilu).
void buildTrackLayout(TestTrack& t, const std::function<float(float, float)>& naturalHeight);
// Tory dodatkowe (tylko wizualne): tor 2 w zajezdni.
void buildExtraPaths(const TestTrack& t, std::vector<SampledPath>& out);

// ---------------------------------------------------------------- obiekty do rysowania
struct Drawable {
    gfx::MeshId mesh = gfx::kInvalid;
    gfx::MaterialId mat = gfx::kInvalid;
    gfx::InstanceSetId set = gfx::kInvalid;
    gfx::AABB box;
    float minD = 0.f, maxD = 1e9f;
    gfx::DrawFlags flags;
    int tris = 0;
};

// Klasy powierzchni terenu (kazda ma wlasny material Terrain - shader G1 nie uzywa koloru wierzcholka).
enum SurfaceClass : int {
    kSurfVerge = 0, kSurfMeadow, kSurfWetMeadow, kSurfWheat, kSurfBarley, kSurfPlowed, kSurfMaize, kSurfPotato,
    kSurfFallow, kSurfBeet, kSurfDisked, kSurfForest, kSurfYard, kSurfCount
};

// Klasy LOD (zakres odleglosci kamery od AABB).
enum Lod : int { kLodAll = 0, kLodNear, kLodMid, kLodFar, kLodClose, kLodVeryClose, kLodRailFar, kLodCount };
struct LodRange { float minD, maxD; };
extern const LodRange kLodRanges[kLodCount];

struct Materials {
    gfx::MaterialId terrain, ballast, railHead, railBody, sleeper, fastening, pad, steel, steelDark, copper, bronze,
        insulator, concrete, concreteDark, paving, yellowLine, paint, signFace, text, lampOff, lampGlass, asphalt,
        gravel, water, wall, cladding, roofTile, roofMetal, window, windowLit, wood, tree, straw, fence, glass, rubber,
        emissiveWhite, emissiveWarm, terrainFar;
    gfx::MaterialId surf[16];  // materialy terenu (Shading::Terrain) wg klasy powierzchni (SurfaceClass)
    gfx::MaterialId lamp[5];   // zielona, pomaranczowa, czerwona, biala, pomaranczowa dolna (swiecace)
    gfx::MaterialId glow[5];   // poswiata (billboard)
    gfx::MaterialId glowWarm;  // poswiata latarni
};

struct Textures {
    gfx::TextureId grass = gfx::kInvalid, ballast = gfx::kInvalid, ballastN = gfx::kInvalid, concrete = gfx::kInvalid,
                   paving = gfx::kInvalid, cladding = gfx::kInvalid, claddingN = gfx::kInvalid, roof = gfx::kInvalid,
                   window = gfx::kInvalid, tree = gfx::kInvalid, fence = gfx::kInvalid, glow = gfx::kInvalid,
                   asphalt = gfx::kInvalid, gravel = gfx::kInvalid, water = gfx::kInvalid, plaster = gfx::kInvalid,
                   wood = gfx::kInvalid, straw = gfx::kInvalid;
};

// Lampa semafora do rysowania dynamicznego.
struct SignalVisual {
    int signal = -1;
    glm::vec3 lampPos[5];
    bool hasLamp[5] = {};
    glm::vec3 facing{0, 0, -1};
};

struct LampPost {
    glm::vec3 pos;  // zrodlo swiatla
    float intensity = 30.f, range = 22.f;
    glm::vec3 color{1.f, 0.85f, 0.62f};
};

struct LevelCrossing {
    float s = 0.f;
    bool barriers = false;
    glm::vec3 boomPivot[2];   // pivot ramienia rogatki
    glm::vec3 boomDir[2];     // kierunek ramienia (poziomo, opuszczone)
    glm::vec3 boomAxis[2];    // os obrotu
    glm::vec3 lightPos[4];    // czerwone lampy sygnalizatorow
    glm::vec3 lightFacing[4];
    float boomLen = 5.5f;
    float angle = 1.5f;       // 0 = opuszczona, ~1.5 = podniesiona
    bool active = false;
};

// Pole odleglosci od lamanych (siatka komorek z indeksem najblizszego punktu + doprecyzowanie po odcinkach).
struct DistField {
    float cell = 8.f, x0 = 0.f, z0 = 0.f;
    int nx = 0, nz = 0;
    std::vector<int32_t> idx;
    std::vector<glm::vec2> pts;
    std::vector<int> line;  // id lamanej dla punktu (odcinki tylko w obrebie tej samej)
    void build(float half, float cellSize, float radius);
    // Zwraca odleglosc (1e9 gdy dalej niz promien budowy); i/t = odcinek (i, i+1) i parametr.
    float query(float x, float z, int* iOut = nullptr, float* tOut = nullptr) const;
};

struct Polyline2 {
    std::vector<glm::vec2> p;  // (x, z)
    float width = 4.f;
};

struct Road {
    std::vector<glm::vec3> pts;  // gesto probkowana os drogi (x, y, z) - y = niweleta
    float width = 4.f;
    bool asphalt = false;
    std::string name;
};

struct WorldData {
    TestTrack track;
    std::vector<SampledPath> extra;  // tory wizualne (zajezdnia)
    Materials mat{};
    Textures tex{};
    Font font;
    std::vector<Drawable> drawables;
    // zrodla swiatla
    std::vector<LampPost> lamps;
    std::vector<SignalVisual> sigVis;
    std::vector<LevelCrossing> crossings;
    gfx::MeshId lampDisc = gfx::kInvalid, glowQuad = gfx::kInvalid, boomMesh = gfx::kInvalid;
    gfx::MaterialId boomMat = gfx::kInvalid;
    // geografia
    std::vector<glm::vec2> river;       // os rzeki (gesto)
    std::vector<float> riverLevel;      // poziom wody w punktach osi
    float riverHalfWidth = 6.f;
    std::vector<Road> roads;
    std::vector<std::array<glm::vec2, 4>> buildings2d;  // obrysy budynkow (mapa)
    glm::vec2 plantMin{0}, plantMax{0};  // prostokat zakladu w ukladzie zakladu
    glm::mat3 plantToWorld{1.f};          // (u, v, 1) -> (x, z, 1)
    glm::mat3 worldToPlant{1.f};
    glm::vec2 hallCenter{0}, hallDir{1, 0};
    float plantLevel = 0.f;               // poziom placu zakladu
    glm::vec2 villageCenter{0};
    // siatka wysokosci terenu (8 m) - uzywana przez groundHeight() poza korytarzem toru
    float hgCell = 8.f;
    int hgN = 0;
    std::vector<float> hgH;
    std::vector<glm::vec2> forestPts;     // srodki drzew (mapa)
    float terrainHalf = 3000.f;
    // pola odleglosci (przyspieszenie zapytan): tor, rzeka, drogi
    DistField trackField, riverField, roadField;
    struct TrackPt {
        float y;     // glowka szyny
        float s;
        int path;    // -1 = glowny, >=0 extra
    };
    std::vector<TrackPt> trackPts;  // co 2 m wszystkie tory (rownolegle do trackField.pts)
    std::vector<int> roadPtRoad;    // indeks drogi dla punktow roadField
    std::vector<float> roadPtY;     // niweleta drogi w punktach roadField
    // stan
    float tod = 13.5f;
    float time = 0.f;
    float trainFront = 0.f, trainRear = 0.f, trainSpeed = 0.f;
    bool trainSet = false;
    bool stopAtStations = false;
    std::vector<float> dwell;  // czas postoju na stacji
    // mapa (tekstura GL dla ImGui)
    unsigned int mapTex = 0;
    int mapTexSize = 0;
    std::vector<uint8_t> mapPixels;
    std::vector<glm::vec2> mapTrack;   // polilinia petli+odstawczego co 10 m (x,z)
    float mapStep = 10.f;
    std::vector<std::vector<glm::vec2>> mapExtra;
    // statystyki
    int totalTris = 0;
    int visibleTris = 0;
    std::map<gfx::MeshId, int> meshTris;  // trojkaty siatek wspoldzielonych (instancje)
    gfx::MeshId makeShared(gfx::Renderer& r, const MeshBuilder& mb, const std::string& name) {
        gfx::MeshId id = r.createMesh(mb.data(name));
        meshTris[id] = int(mb.tris());
        return id;
    }
};

// Zapytania terenu (terrain.cpp)
float naturalHeight(float x, float z);                  // teren "surowy" (szum)
struct NearTrack { float d; float y; float s; int path; glm::vec2 dirXZ; float side = 0.f; };  // side: + po prawej
NearTrack nearestTrack(const WorldData& W, float x, float z, float maxD = 200.f);
float groundHeightAt(const WorldData& W, float x, float z);   // teren koncowy (z nasypami, rzeka, drogami)
float flattenedGround(const WorldData& W, float x, float z, const NearTrack& nt);  // bez ograniczen nasypu
float distToRiver(const WorldData& W, float x, float z, float* level = nullptr);
float distToRoad(const WorldData& W, float x, float z, float* roadY = nullptr, int* road = nullptr);
float forestMask(const WorldData& W, float x, float z);  // >0.5 = las
bool inPlant(const WorldData& W, float x, float z, float margin = 0.f);
glm::vec2 plantPt(const WorldData& W, float u, float v);  // uklad zakladu -> (x, z)
bool inBridge(const WorldData& W, float s);
glm::vec3 groundColor(const WorldData& W, float x, float z, float h, const NearTrack& nt);
int surfaceClass(const WorldData& W, float x, float z, const NearTrack& nt);
int fieldCrop(float x, float z);
glm::vec3 surfaceColor(int cls);
void buildTrackField(WorldData& W);
void buildGeography(WorldData& W);  // rzeka, drogi, zaklad (przed terenem)

// ---------------------------------------------------------------- budowanie (kazdy modul)
// Kubelki siatek wg (komorka 200 m, material, LOD) -> po zakonczeniu tworzone siatki.
class Buckets {
public:
    explicit Buckets(float cell = 200.f) : cell_(cell) {}
    MeshBuilder& get(gfx::MaterialId mat, int lod, const glm::vec3& refPos, uint32_t extraKey = 0);
    void flush(gfx::Renderer& r, WorldData& W, const std::string& name, bool castShadow = true);
    // instancje
    void inst(gfx::MeshId mesh, gfx::MaterialId mat, int lod, const glm::mat4& M, const gfx::AABB& meshBox,
              float cell = 0.f);
    void flushInst(gfx::Renderer& r, WorldData& W, bool castShadow = true);

private:
    struct Key {
        int cx, cz;
        uint32_t mat;
        int lod;
        uint32_t extra;
        bool operator<(const Key& o) const {
            if (cx != o.cx) return cx < o.cx;
            if (cz != o.cz) return cz < o.cz;
            if (mat != o.mat) return mat < o.mat;
            if (lod != o.lod) return lod < o.lod;
            return extra < o.extra;
        }
    };
    struct IKey {
        int cx, cz;
        uint32_t mesh, mat;
        int lod;
        bool operator<(const IKey& o) const {
            if (cx != o.cx) return cx < o.cx;
            if (cz != o.cz) return cz < o.cz;
            if (mesh != o.mesh) return mesh < o.mesh;
            if (mat != o.mat) return mat < o.mat;
            return lod < o.lod;
        }
    };
    struct IVal {
        std::vector<glm::mat4> m;
        gfx::AABB box;
    };
    float cell_;
    std::map<Key, MeshBuilder> map_;
    std::map<IKey, IVal> imap_;
};

void addDrawable(WorldData& W, gfx::Renderer& r, const MeshBuilder& mb, gfx::MaterialId mat, int lod,
                 const std::string& name, bool castShadow = true);

void buildTextures(WorldData& W, gfx::Renderer& r, const std::string& assetsDir);
void buildMaterials(WorldData& W, gfx::Renderer& r);
void buildTrackMeshes(WorldData& W, gfx::Renderer& r);
void buildCatenary(WorldData& W, gfx::Renderer& r);
void buildTerrain(WorldData& W, gfx::Renderer& r);
void buildStations(WorldData& W, gfx::Renderer& r);
void buildSignals(WorldData& W, gfx::Renderer& r);
void buildScenery(WorldData& W, gfx::Renderer& r);
void buildTrees(WorldData& W, gfx::Renderer& r);
void buildMapTexture(WorldData& W);
void updateSignals(WorldData& W, float dt);
gfx::Environment computeEnvironment(float tod);
float sunElevationDeg(float tod);

}  // namespace world::detail

namespace world {
struct World::Impl : public detail::WorldData {
    float lastSunEl = 99.f;
    float prevFront = 0.f;
};
}  // namespace world
