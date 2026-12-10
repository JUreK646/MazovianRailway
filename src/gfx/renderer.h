#pragma once
// ============================================================================
//  KONTRAKT RENDERERA (stabilne API - inne moduly zaleza od niego)
//  Wlasciciel implementacji: agent G1 (src/gfx/*, shaders/*).
//  Zmiany sygnatur tylko w porozumieniu z koordynatorem; dodawanie nowych metod OK.
//
//  Uklad wspolrzednych swiata: prawoskretny, Y w gore, metry (jak glTF).
//  Kolory w MaterialDesc/ImageData sa w sRGB (jak glTF) - renderer liniaryzuje.
// ============================================================================
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace gfx {

using MeshId = uint32_t;
using TextureId = uint32_t;
using MaterialId = uint32_t;
using InstanceSetId = uint32_t;
constexpr uint32_t kInvalid = 0xFFFFFFFFu;

struct Vertex {
    glm::vec3 pos{0.f};
    glm::vec3 normal{0.f, 1.f, 0.f};
    glm::vec4 tangent{1.f, 0.f, 0.f, 1.f};  // xyz + znak bitangenty (glTF)
    glm::vec2 uv0{0.f};
    glm::vec2 uv1{0.f};                     // drugi kanal UV (np. wspolrzedne malowania nadwozia)
    glm::vec4 color{1.f};                   // kolor wierzcholka (liniowy), mnozony z baseColor
};

struct AABB {
    glm::vec3 min{1e30f};
    glm::vec3 max{-1e30f};
    void extend(const glm::vec3& p) { min = glm::min(min, p); max = glm::max(max, p); }
    bool valid() const { return min.x <= max.x; }
    glm::vec3 center() const { return (min + max) * 0.5f; }
    glm::vec3 extent() const { return (max - min) * 0.5f; }
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;  // trojkaty
    std::string debugName;
    bool computeTangents = true;    // renderer liczy tangenty, jesli nie podano (MikkTSpace-podobnie)
};

struct ImageData {
    int width = 0, height = 0;
    std::vector<uint8_t> pixels;  // RGBA8
    std::string debugName;
};

enum class AlphaMode : uint8_t { Opaque, Mask, Blend };

// Specjalne modele cieniowania (wybierane przez nazwe materialu przy imporcie, patrz assets/model.cpp).
enum class Shading : uint8_t {
    Standard = 0,   // PBR metal/roughness (glTF)
    Unlit,          // bez oswietlenia (wyswietlacze, ikony)
    Glass,          // szyby: przezroczystosc + odbicia (Fresnel), lekki kolor
    LiveryBody,     // malowanie KM nadwozia; uv1 = (X_blender, Z_blender) - pasy wg wysokosci + luk przy przegubach
    Fabric,         // tapicerka: kropki (proceduralnie, przestrzen obiektu), polysk "sheen"
    SpeckleFloor,   // wykladzina z drobnym nakrapianiem
    Terrain,        // teren: trawa/ziemia, mieszanie wg nachylenia i szumu (parametry w params[])
    Ballast,        // tluczen: proceduralne kamienie
    Emissive,       // tylko emisja (lampy, LED), bloom
    Count
};

struct MaterialDesc {
    std::string name;
    glm::vec4 baseColor{1.f};  // sRGB + alfa
    float metallic = 0.f;
    float roughness = 0.5f;
    glm::vec3 emissive{0.f};   // sRGB
    float emissiveStrength = 1.f;
    float normalScale = 1.f;
    float occlusionStrength = 1.f;
    TextureId baseColorTex = kInvalid;
    TextureId normalTex = kInvalid;
    TextureId metalRoughTex = kInvalid;  // G = roughness, B = metallic (glTF)
    TextureId emissiveTex = kInvalid;
    TextureId occlusionTex = kInvalid;
    AlphaMode alphaMode = AlphaMode::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
    Shading shading = Shading::Standard;
    glm::vec4 params[4] = {};  // parametry zalezne od Shading (np. kolory pasow malowania)
};

enum class Quality : uint8_t { Low = 0, Medium, High, Ultra };

struct Camera {
    glm::vec3 position{0.f};
    glm::mat4 view{1.f};
    glm::mat4 proj{1.f};
    float fovY = 1.0f;  // radiany
    float nearZ = 0.05f;
    float farZ = 6000.f;
    float aspect = 16.f / 9.f;
};

struct Environment {
    glm::vec3 sunDirection{0.3f, 0.8f, 0.2f};  // kierunek DO slonca (znormalizowany)
    glm::vec3 sunColor{1.f, 0.96f, 0.9f};
    float sunIntensity = 6.f;      // natezenie w jednostkach renderera
    float skyIntensity = 1.f;
    float turbidity = 2.5f;        // zamglenie atmosfery (2 = czyste, 6 = mgliste)
    float fogDensity = 0.00035f;   // mgla wysokosciowa/odleglosciowa
    float exposureEV = 0.f;        // korekta ekspozycji
    float timeOfDay = 13.f;        // godziny (informacyjnie / chmury)
    float cloudCover = 0.35f;      // 0..1
};

struct PointLight {
    glm::vec3 position{0.f};
    glm::vec3 color{1.f};
    float intensity = 10.f;
    float range = 8.f;
};

struct SpotLight {
    glm::vec3 position{0.f};
    glm::vec3 direction{0.f, 0.f, -1.f};
    glm::vec3 color{1.f};
    float intensity = 500.f;
    float range = 250.f;
    float innerAngle = 0.15f;  // radiany (polowa kata)
    float outerAngle = 0.30f;
    bool castShadow = false;
};

struct DrawFlags {
    bool castShadow = true;
    bool receiveShadow = true;
    glm::vec4 highlight{0.f};  // rgb = kolor podswietlenia, a = sila 0..1 (poradnik: zolta poswiata + obrys)
    uint32_t objectId = 0;     // do wybierania mysza (0 = brak)
    float lodBias = 0.f;
};

struct FrameStats {
    int drawCalls = 0;   // liczba wykonanych polecen rysowania (wszystkie przebiegi, w tym cienie)
    int triangles = 0;   // trojkaty wyslane do GPU (wszystkie przebiegi)
    float cpuMs = 0.f;   // czas CPU renderera (beginFrame..endFrame)
    float gpuMs = 0.f;   // czas GPU calej klatki (zapytania GL_TIMESTAMP, opoznione o 2-3 klatki)
};

// [G1] Ustawienia potoku. setQuality() wypelnia je wg presetu; mozna je potem zmieniac recznie
// (np. z debugUi()). Pola sa czytane na poczatku endFrame().
struct RenderSettings {
    float renderScale = 1.f;      // 0.5..1.0 - rozdzielczosc wewnetrzna (skalowanie + wyostrzanie do okna)
    bool shadows = true;
    int shadowResolution = 2048;  // rozmiar jednej kaskady
    int shadowCascades = 4;       // 1..4
    float shadowDistance = 400.f; // [m]
    float cascadeLambda = 0.86f;  // podzial kaskad: 0 = rowny, 1 = logarytmiczny
    bool shadowStagger = true;    // kaskady 3 i 4 odswiezane na zmiane (co druga klatka)
    int shadowPcfTaps = 8;        // probki PCF (dysk Vogela, obracany szumem; kazda = 2x2 sprzetowo)
    float shadowSoftness = 1.6f;  // promien PCF w tekselach
    bool spotShadows = false;     // cienie reflektorow (SpotLight::castShadow)
    int spotShadowResolution = 1024;
    bool ssao = true;
    int ssaoSlices = 2;           // GTAO: liczba kierunkow
    int ssaoSteps = 4;            // GTAO: kroki na strone
    float ssaoRadius = 0.9f;      // [m]
    float ssaoStrength = 1.0f;
    bool taa = true;              // TAA (jitter + reprojekcja); gdy false i fxaa = true -> FXAA
    bool fxaa = false;
    float sharpen = 0.2f;         // wyostrzanie po TAA / przy skalowaniu
    bool bloom = true;
    float bloomStrength = 0.045f;
    int bloomLevels = 6;
    bool ssr = false;             // ZAREZERWOWANE: odbicia ekranowe (jeszcze nie zaimplementowane)
    bool autoExposure = true;     // lagodna automatyczna ekspozycja (+/- 2 EV)
    int tonemapper = 0;           // 0 = ACES (fit), 1 = AgX
    float contrast = 1.06f;
    float saturation = 1.06f;
    bool vignette = true;
    bool filmGrain = false;
    bool clouds = true;
    bool fog = true;
    bool cloudShadows = true;
    bool autoSunColor = true;     // dodaj ekstynkcje atmosfery do koloru slonca (czerwienienie przy horyzoncie)
    float anisotropy = 8.f;
    float smallObjectCull = 0.0015f; // pomijaj obiekty o promieniu katowym ponizej (rad); 0 = wylaczone
    // --- debug ---
    bool debugCascades = false;   // zabarwienie kaskad cieni
    int debugView = 0;            // 0 brak, 1 normalne, 2 AO, 3 predkosc, 4 glebia, 5 swiatla/klastry
    bool freezeCulling = false;
};

class Renderer {
public:
    Renderer();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool init(int width, int height, Quality q);
    void shutdown();
    void resize(int width, int height);
    void setQuality(Quality q);
    Quality quality() const;

    // --- zasoby ---
    MeshId createMesh(const MeshData& data);
    void updateMesh(MeshId id, const MeshData& data);
    AABB meshBounds(MeshId id) const;
    TextureId createTexture(const ImageData& img, bool srgb, bool mipmaps = true);
    // Podmiana zawartosci istniejacej tekstury (ten sam rozmiar) - np. ekrany TFT w kabinie odswiezane kilka razy/s.
    // Jesli rozmiar sie rozni, tekstura jest tworzona na nowo pod tym samym TextureId.
    void updateTexture(TextureId id, const ImageData& img);
    MaterialId createMaterial(const MaterialDesc& desc);
    void updateMaterial(MaterialId id, const MaterialDesc& desc);
    const MaterialDesc& material(MaterialId id) const;
    // Statyczny zestaw instancji (podklady, slupy trakcji, fotele...). Rysowany jednym wywolaniem.
    InstanceSetId createInstanceSet(MeshId mesh, MaterialId mat, const std::vector<glm::mat4>& transforms,
                                    const DrawFlags& flags = {});

    // --- klatka ---
    void beginFrame(const Camera& cam, const Environment& env, float dt);
    void draw(MeshId mesh, MaterialId mat, const glm::mat4& model, const DrawFlags& flags = {});
    void drawInstanceSet(InstanceSetId set);
    void addPointLight(const PointLight& l);
    void addSpotLight(const SpotLight& l);
    void drawDebugLine(const glm::vec3& a, const glm::vec3& b, const glm::vec4& color);
    // Renderuje scene (cienie, oswietlenie, niebo, post-processing) do domyslnego framebuffera.
    // UI (ImGui) rysuje sie PO endFrame().
    void endFrame();

    // Zrzut ekranu z domyslnego framebuffera (po narysowaniu UI) do pliku PNG.
    bool saveScreenshot(const std::string& path);
    FrameStats stats() const;

    // ---- [G1] rozszerzenia API (dodane; nic z powyzszego sie nie zmienilo) ----
    RenderSettings& settings();                 // biezace ustawienia (zmiany dzialaja od nastepnej klatki)
    void setRenderScale(float s);               // skrot: settings().renderScale = clamp(s, 0.5, 1)
    // Okno ImGui renderera (przelaczniki przebiegow, kaskady, czasy GPU). Wolac miedzy ImGui::NewFrame a Render,
    // np. pod F3. Nie wola ImGui::Begin, jesli open == false.
    void debugUi(bool* open = nullptr);
    void reloadShaders();                       // przeladowanie shaders/*.glsl (tez klawisz F5)
    // Objetosc "wnetrza" na te klatke: prostopadloscian [-1,1]^3 przeksztalcony macierza boxToWorld.
    // Wewnatrz oswietlenie od nieba (IBL) jest mnozone przez skyVisibility (np. 0.25 we wnetrzu wagonu),
    // z miekkim przejsciem na brzegach (fade [m]). Max 8 na klatke. Wolac miedzy beginFrame a endFrame.
    void addAmbientVolume(const glm::mat4& boxToWorld, float skyVisibility, float fade = 0.4f);
    // Rozne czasy GPU przebiegow z ostatniej zmierzonej klatki (nazwa, ms) - do HUD/diagnostyki.
    int gpuPassTimings(const char** names, float* ms, int maxCount) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

}  // namespace gfx
