#pragma once
// ============================================================================
//  KONTRAKT MODELI (glTF 2.0 / .glb) - graf wezlow, siatki, materialy, animacje.
//  Wersja startowa koordynatora; agent G1 moze rozbudowac (tangenty, LOD, kompresja),
//  zachowujac API.
// ============================================================================
#include "gfx/renderer.h"
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace assets {

struct Primitive {
    gfx::MeshId mesh = gfx::kInvalid;
    gfx::MaterialId material = gfx::kInvalid;
    gfx::AABB bounds;  // w przestrzeni wezla
};

struct Node {
    std::string name;
    int parent = -1;
    std::vector<int> children;
    glm::vec3 t{0.f};
    glm::quat r{1.f, 0.f, 0.f, 0.f};
    glm::vec3 s{1.f};
    int mesh = -1;       // indeks do Model::meshes
    std::string extras;  // JSON "extras" z Blendera (wlasciwosci niestandardowe), jesli sa
};

struct AnimChannel {
    int node = -1;
    enum class Path : uint8_t { Translation, Rotation, Scale } path = Path::Translation;
    bool step = false;
    std::vector<float> times;
    std::vector<glm::vec4> values;  // xyz (T/S) albo quat xyzw (R)
};

struct AnimationClip {
    std::string name;
    float duration = 0.f;
    std::vector<AnimChannel> channels;
};

struct Model {
    std::string path;
    std::vector<Node> nodes;
    std::vector<std::vector<Primitive>> meshes;
    std::vector<AnimationClip> clips;
    std::vector<int> roots;
    std::unordered_map<std::string, int> nodeByName;
    std::unordered_map<std::string, gfx::MaterialId> materialByName;

    int findNode(const std::string& name) const {
        auto it = nodeByName.find(name);
        return it == nodeByName.end() ? -1 : it->second;
    }
    int findClip(const std::string& name) const {
        for (size_t i = 0; i < clips.size(); ++i)
            if (clips[i].name == name) return static_cast<int>(i);
        return -1;
    }
};

// Wczytuje .glb/.gltf, tworzy zasoby GPU w rendererze. Nazwy materialow mapowane na gfx::Shading
// (np. "ER75_Lakier" -> LiveryBody, "ER75_Szyba" -> Glass) - tabela w model.cpp.
std::unique_ptr<Model> loadGltf(const std::string& path, gfx::Renderer& r);

// Instancja modelu w swiecie: wlasne transformacje wezlow (animacja, sterowanie), podswietlenia, widocznosc.
class ModelInstance {
public:
    explicit ModelInstance(const Model* m = nullptr);
    void setModel(const Model* m);
    const Model* model() const { return m_; }

    void resetPose();  // wszystkie wezly do pozy spoczynkowej z pliku
    void setLocal(int node, const glm::vec3& t, const glm::quat& r, const glm::vec3& s);
    void setTranslation(int node, const glm::vec3& t);
    void setRotation(int node, const glm::quat& r);
    glm::vec3 restTranslation(int node) const;
    glm::quat restRotation(int node) const;
    // Probkuje klip w czasie t (sekundy) i nadpisuje transformacje wezlow, ktorych dotyczy.
    void applyClip(int clip, float t);

    // Nadpisanie macierzy swiatowej korzenia poddrzewa (np. pudlo czlonu ustawione na torze).
    // Ustawiona macierz zastepuje (rodzic * lokalna) dla tego wezla.
    void setWorldOverride(int node, const glm::mat4& world);
    void clearWorldOverride(int node);

    void setRoot(const glm::mat4& root) { root_ = root; }
    const glm::mat4& root() const { return root_; }

    void setVisible(int node, bool visible);   // dziedziczone przez dzieci
    void setHighlight(int node, const glm::vec4& rgbaStrength);  // dziedziczone przez dzieci
    void setObjectId(int node, uint32_t id);

    void updateWorld();  // przelicza macierze swiatowe (wywolaj po zmianach, przed draw/pick)
    const glm::mat4& world(int node) const { return world_[node]; }

    void draw(gfx::Renderer& r, const gfx::DrawFlags& base = {}) const;

    // Promien (swiat) -> najblizszy wezel z siatka, ktorego nazwa zaczyna sie od prefixu (np. "CTL_").
    // Zwraca -1, jesli brak trafienia. distOut = odleglosc do trafienia (test AABB w przestrzeni wezla).
    int pick(const glm::vec3& origin, const glm::vec3& dir, const std::string& prefix, float* distOut = nullptr) const;

private:
    const Model* m_ = nullptr;
    glm::mat4 root_{1.f};
    std::vector<glm::vec3> t_;
    std::vector<glm::quat> r_;
    std::vector<glm::vec3> s_;
    std::vector<glm::mat4> world_;
    std::vector<glm::mat4> override_;
    std::vector<uint8_t> hasOverride_;
    std::vector<uint8_t> visibleSelf_, visible_;
    std::vector<glm::vec4> highlightSelf_, highlight_;
    std::vector<uint32_t> objectId_;
};

// Ladowanie obrazu z pliku do ImageData (RGBA8).
bool loadImage(const std::string& path, gfx::ImageData& out);

}  // namespace assets
