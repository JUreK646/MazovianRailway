#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include "assets/model.h"
#include "core/log.h"

#include <stb_image.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>

namespace assets {

namespace {

gfx::Shading shadingForMaterial(const std::string& n, gfx::MaterialDesc& d) {
    auto has = [&](const char* s) { return n.find(s) != std::string::npos; };
    if (n == "ER75_Lakier") return gfx::Shading::LiveryBody;
    if (has("Szyba") || has("szyba") || has("Szklo")) return gfx::Shading::Glass;
    if (n == "W_Fotel_Tkanina") return gfx::Shading::Fabric;
    if (n == "W_Podloga") return gfx::Shading::SpeckleFloor;
    if (has("Tluczen")) return gfx::Shading::Ballast;
    if (has("Swiatlo") || has("LED") || has("Ekran_Swiecacy")) {
        if (glm::length(d.emissive) < 0.01f) d.emissive = glm::vec3(d.baseColor);
        return gfx::Shading::Standard;  // zwykly PBR + emisja (renderer doda bloom)
    }
    return gfx::Shading::Standard;
}

// glTF przechowuje kolory liniowo; kontrakt renderera (MaterialDesc) - sRGB. Dokladna krzywa sRGB.
float linToSrgb(float c) {
    c = std::max(c, 0.f);
    return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.f / 2.4f) - 0.055f;
}

glm::vec4 readVec(const cgltf_accessor* a, size_t i, int n) {
    float v[4] = {0, 0, 0, 1};
    cgltf_accessor_read_float(a, i, v, n);
    return {v[0], v[1], v[2], v[3]};
}

struct Loader {
    gfx::Renderer& r;
    std::string baseDir;
    cgltf_data* data = nullptr;
    std::map<std::pair<const cgltf_image*, bool>, gfx::TextureId> texCache;
    std::map<const cgltf_material*, gfx::MaterialId> matCache;
    gfx::MaterialId defaultMat = gfx::kInvalid;

    gfx::TextureId texture(const cgltf_texture_view& tv, bool srgb) {
        if (!tv.texture || !tv.texture->image) return gfx::kInvalid;
        const cgltf_image* img = tv.texture->image;
        auto key = std::make_pair(img, srgb);
        if (auto it = texCache.find(key); it != texCache.end()) return it->second;
        gfx::ImageData id;
        int w = 0, h = 0, c = 0;
        unsigned char* px = nullptr;
        if (img->buffer_view) {
            const uint8_t* src = static_cast<const uint8_t*>(img->buffer_view->buffer->data) + img->buffer_view->offset;
            px = stbi_load_from_memory(src, static_cast<int>(img->buffer_view->size), &w, &h, &c, 4);
        } else if (img->uri) {
            std::string p = baseDir + img->uri;
            cgltf_decode_uri(p.data() + baseDir.size());
            p.resize(std::strlen(p.c_str()));
            px = stbi_load(p.c_str(), &w, &h, &c, 4);
        }
        gfx::TextureId t = gfx::kInvalid;
        if (px) {
            id.width = w;
            id.height = h;
            id.pixels.assign(px, px + size_t(w) * h * 4);
            id.debugName = img->name ? img->name : "";
            stbi_image_free(px);
            t = r.createTexture(id, srgb, true);
        } else {
            LOGW("Nie wczytano tekstury %s", img->name ? img->name : "(bez nazwy)");
        }
        texCache[key] = t;
        return t;
    }

    gfx::MaterialId material(const cgltf_material* m) {
        if (!m) {
            if (defaultMat == gfx::kInvalid) {
                gfx::MaterialDesc d;
                d.name = "default";
                d.baseColor = {0.8f, 0.8f, 0.8f, 1.f};
                defaultMat = r.createMaterial(d);
            }
            return defaultMat;
        }
        if (auto it = matCache.find(m); it != matCache.end()) return it->second;
        gfx::MaterialDesc d;
        d.name = m->name ? m->name : "";
        if (m->has_pbr_metallic_roughness) {
            const auto& p = m->pbr_metallic_roughness;
            d.baseColor = {p.base_color_factor[0], p.base_color_factor[1], p.base_color_factor[2], p.base_color_factor[3]};
            // glTF przechowuje kolory liniowo; kontrakt renderera: sRGB -> konwersja
            for (int i = 0; i < 3; ++i) d.baseColor[i] = linToSrgb(d.baseColor[i]);
            d.metallic = p.metallic_factor;
            d.roughness = p.roughness_factor;
            d.baseColorTex = texture(p.base_color_texture, true);
            d.metalRoughTex = texture(p.metallic_roughness_texture, false);
        }
        d.normalTex = texture(m->normal_texture, false);
        d.normalScale = m->normal_texture.scale;
        d.occlusionTex = texture(m->occlusion_texture, false);
        d.emissiveTex = texture(m->emissive_texture, true);
        d.emissive = {m->emissive_factor[0], m->emissive_factor[1], m->emissive_factor[2]};
        for (int i = 0; i < 3; ++i) d.emissive[i] = linToSrgb(d.emissive[i]);
        if (m->has_emissive_strength) d.emissiveStrength = m->emissive_strength.emissive_strength;
        d.alphaMode = m->alpha_mode == cgltf_alpha_mode_blend ? gfx::AlphaMode::Blend
                      : m->alpha_mode == cgltf_alpha_mode_mask ? gfx::AlphaMode::Mask
                                                               : gfx::AlphaMode::Opaque;
        d.alphaCutoff = m->alpha_cutoff;
        d.doubleSided = m->double_sided;
        if (m->has_transmission && m->transmission.transmission_factor > 0.f) d.shading = gfx::Shading::Glass;
        // [G1] KHR_materials_clearcoat -> Standard: params[3].x = sila lakieru, params[3].y = szorstkosc lakieru
        if (m->has_clearcoat && m->clearcoat.clearcoat_factor > 0.f) {
            d.params[3].x = m->clearcoat.clearcoat_factor;
            d.params[3].y = m->clearcoat.clearcoat_roughness_factor;
        }
        gfx::Shading s = shadingForMaterial(d.name, d);
        if (s != gfx::Shading::Standard) d.shading = s;
        gfx::MaterialId id = r.createMaterial(d);
        matCache[m] = id;
        return id;
    }

    std::vector<Primitive> mesh(const cgltf_mesh& m) {
        std::vector<Primitive> out;
        for (size_t pi = 0; pi < m.primitives_count; ++pi) {
            const cgltf_primitive& p = m.primitives[pi];
            if (p.type != cgltf_primitive_type_triangles) continue;
            gfx::MeshData md;
            md.debugName = m.name ? m.name : "";
            const cgltf_accessor *pos = nullptr, *nrm = nullptr, *tan = nullptr, *uv0 = nullptr, *uv1 = nullptr, *col = nullptr;
            for (size_t ai = 0; ai < p.attributes_count; ++ai) {
                const auto& a = p.attributes[ai];
                switch (a.type) {
                    case cgltf_attribute_type_position: pos = a.data; break;
                    case cgltf_attribute_type_normal: nrm = a.data; break;
                    case cgltf_attribute_type_tangent: tan = a.data; break;
                    case cgltf_attribute_type_texcoord: (a.index == 0 ? uv0 : (a.index == 1 ? uv1 : uv1)) = a.index <= 1 ? a.data : uv1; break;
                    case cgltf_attribute_type_color: if (a.index == 0) col = a.data; break;
                    default: break;
                }
            }
            if (!pos) continue;
            md.vertices.resize(pos->count);
            for (size_t i = 0; i < pos->count; ++i) {
                gfx::Vertex& v = md.vertices[i];
                v.pos = glm::vec3(readVec(pos, i, 3));
                if (nrm) v.normal = glm::vec3(readVec(nrm, i, 3));
                if (tan) v.tangent = readVec(tan, i, 4);
                if (uv0) v.uv0 = glm::vec2(readVec(uv0, i, 2));
                if (uv1) v.uv1 = glm::vec2(readVec(uv1, i, 2));
                if (col) {
                    int n = cgltf_num_components(col->type);
                    v.color = readVec(col, i, n);
                    if (n == 3) v.color.a = 1.f;
                }
            }
            md.computeTangents = tan == nullptr;
            bool needNormals = nrm == nullptr;
            if (p.indices) {
                md.indices.resize(p.indices->count);
                for (size_t i = 0; i < p.indices->count; ++i)
                    md.indices[i] = static_cast<uint32_t>(cgltf_accessor_read_index(p.indices, i));
            } else {
                md.indices.resize(pos->count);
                for (size_t i = 0; i < pos->count; ++i) md.indices[i] = static_cast<uint32_t>(i);
            }
            if (needNormals) {
                // [G1] brak normalnych w pliku: gladkie normalne wazone polem trojkatow
                for (auto& v : md.vertices) v.normal = glm::vec3(0.f);
                for (size_t i = 0; i + 2 < md.indices.size(); i += 3) {
                    auto& a = md.vertices[md.indices[i]];
                    auto& b = md.vertices[md.indices[i + 1]];
                    auto& c = md.vertices[md.indices[i + 2]];
                    glm::vec3 n = glm::cross(b.pos - a.pos, c.pos - a.pos);
                    a.normal += n;
                    b.normal += n;
                    c.normal += n;
                }
                for (auto& v : md.vertices) v.normal = glm::length(v.normal) > 1e-12f ? glm::normalize(v.normal) : glm::vec3(0, 1, 0);
            }
            Primitive prim;
            for (auto& v : md.vertices) prim.bounds.extend(v.pos);
            prim.mesh = r.createMesh(md);
            prim.material = material(p.material);
            out.push_back(prim);
        }
        return out;
    }
};

}  // namespace

bool loadImage(const std::string& path, gfx::ImageData& out) {
    int w = 0, h = 0, c = 0;
    unsigned char* px = stbi_load(path.c_str(), &w, &h, &c, 4);
    if (!px) return false;
    out.width = w;
    out.height = h;
    out.pixels.assign(px, px + size_t(w) * h * 4);
    out.debugName = path;
    stbi_image_free(px);
    return true;
}

std::unique_ptr<Model> loadGltf(const std::string& path, gfx::Renderer& r) {
    cgltf_options opt{};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&opt, path.c_str(), &data) != cgltf_result_success) {
        LOGE("Nie mozna sparsowac %s", path.c_str());
        return nullptr;
    }
    if (cgltf_load_buffers(&opt, data, path.c_str()) != cgltf_result_success) {
        LOGE("Nie mozna wczytac buforow %s", path.c_str());
        cgltf_free(data);
        return nullptr;
    }
    auto model = std::make_unique<Model>();
    model->path = path;
    Loader L{r};
    L.data = data;
    auto slash = path.find_last_of('/');
    L.baseDir = slash == std::string::npos ? "" : path.substr(0, slash + 1);

    for (size_t i = 0; i < data->meshes_count; ++i) model->meshes.push_back(L.mesh(data->meshes[i]));
    for (size_t i = 0; i < data->materials_count; ++i)
        if (data->materials[i].name) model->materialByName[data->materials[i].name] = L.material(&data->materials[i]);

    model->nodes.resize(data->nodes_count);
    for (size_t i = 0; i < data->nodes_count; ++i) {
        const cgltf_node& n = data->nodes[i];
        Node& o = model->nodes[i];
        o.name = n.name ? n.name : ("node_" + std::to_string(i));
        if (n.has_matrix) {
            glm::mat4 M;
            std::memcpy(&M[0][0], n.matrix, sizeof(float) * 16);
            glm::vec3 skew;
            glm::vec4 persp;
            glm::decompose(M, o.s, o.r, o.t, skew, persp);
        } else {
            if (n.has_translation) o.t = {n.translation[0], n.translation[1], n.translation[2]};
            if (n.has_rotation) o.r = glm::quat(n.rotation[3], n.rotation[0], n.rotation[1], n.rotation[2]);
            if (n.has_scale) o.s = {n.scale[0], n.scale[1], n.scale[2]};
        }
        o.mesh = n.mesh ? static_cast<int>(n.mesh - data->meshes) : -1;
        o.parent = n.parent ? static_cast<int>(n.parent - data->nodes) : -1;
        for (size_t c = 0; c < n.children_count; ++c) o.children.push_back(static_cast<int>(n.children[c] - data->nodes));
        if (n.extras.data) o.extras = n.extras.data;
        model->nodeByName[o.name] = static_cast<int>(i);
        if (o.parent < 0) model->roots.push_back(static_cast<int>(i));
    }

    for (size_t ai = 0; ai < data->animations_count; ++ai) {
        const cgltf_animation& a = data->animations[ai];
        AnimationClip clip;
        clip.name = a.name ? a.name : ("anim_" + std::to_string(ai));
        for (size_t ci = 0; ci < a.channels_count; ++ci) {
            const cgltf_animation_channel& ch = a.channels[ci];
            if (!ch.target_node || !ch.sampler) continue;
            AnimChannel c;
            c.node = static_cast<int>(ch.target_node - data->nodes);
            if (ch.target_path == cgltf_animation_path_type_translation) c.path = AnimChannel::Path::Translation;
            else if (ch.target_path == cgltf_animation_path_type_rotation) c.path = AnimChannel::Path::Rotation;
            else if (ch.target_path == cgltf_animation_path_type_scale) c.path = AnimChannel::Path::Scale;
            else continue;
            c.step = ch.sampler->interpolation == cgltf_interpolation_type_step;
            bool cubic = ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline;
            const cgltf_accessor* in = ch.sampler->input;
            const cgltf_accessor* outA = ch.sampler->output;
            int comps = c.path == AnimChannel::Path::Rotation ? 4 : 3;
            for (size_t k = 0; k < in->count; ++k) {
                float t = 0;
                cgltf_accessor_read_float(in, k, &t, 1);
                c.times.push_back(t);
                size_t idx = cubic ? k * 3 + 1 : k;
                c.values.push_back(readVec(outA, idx, comps));
                clip.duration = std::max(clip.duration, t);
            }
            clip.channels.push_back(std::move(c));
        }
        model->clips.push_back(std::move(clip));
    }
    size_t prims = 0;
    for (auto& m : model->meshes) prims += m.size();
    LOGI("Model %s: %zu wezlow, %zu siatek (%zu prymitywow), %zu materialow, %zu animacji", path.c_str(),
         model->nodes.size(), model->meshes.size(), prims, data->materials_count, model->clips.size());
    cgltf_free(data);
    return model;
}

// ---------------------------------------------------------------------------
ModelInstance::ModelInstance(const Model* m) { setModel(m); }

void ModelInstance::setModel(const Model* m) {
    m_ = m;
    size_t n = m ? m->nodes.size() : 0;
    t_.resize(n);
    r_.resize(n);
    s_.resize(n);
    world_.assign(n, glm::mat4(1.f));
    override_.assign(n, glm::mat4(1.f));
    hasOverride_.assign(n, 0);
    visibleSelf_.assign(n, 1);
    visible_.assign(n, 1);
    highlightSelf_.assign(n, glm::vec4(0.f));
    highlight_.assign(n, glm::vec4(0.f));
    objectId_.assign(n, 0);
    resetPose();
}

void ModelInstance::resetPose() {
    if (!m_) return;
    for (size_t i = 0; i < m_->nodes.size(); ++i) {
        t_[i] = m_->nodes[i].t;
        r_[i] = m_->nodes[i].r;
        s_[i] = m_->nodes[i].s;
    }
}

void ModelInstance::setLocal(int n, const glm::vec3& t, const glm::quat& r, const glm::vec3& s) {
    if (n < 0) return;
    t_[n] = t;
    r_[n] = r;
    s_[n] = s;
}
void ModelInstance::setTranslation(int n, const glm::vec3& t) { if (n >= 0) t_[n] = t; }
void ModelInstance::setRotation(int n, const glm::quat& r) { if (n >= 0) r_[n] = r; }
glm::vec3 ModelInstance::restTranslation(int n) const { return n >= 0 ? m_->nodes[n].t : glm::vec3(0.f); }
glm::quat ModelInstance::restRotation(int n) const { return n >= 0 ? m_->nodes[n].r : glm::quat(1, 0, 0, 0); }

void ModelInstance::applyClip(int ci, float t) {
    if (!m_ || ci < 0 || ci >= static_cast<int>(m_->clips.size())) return;
    for (const AnimChannel& c : m_->clips[ci].channels) {
        if (c.times.empty()) continue;
        size_t k = 0;
        while (k + 1 < c.times.size() && c.times[k + 1] <= t) ++k;
        glm::vec4 v = c.values[k];
        if (!c.step && k + 1 < c.times.size() && t > c.times[k]) {
            float a = (t - c.times[k]) / std::max(1e-6f, c.times[k + 1] - c.times[k]);
            a = glm::clamp(a, 0.f, 1.f);
            if (c.path == AnimChannel::Path::Rotation) {
                glm::quat q0(c.values[k].w, c.values[k].x, c.values[k].y, c.values[k].z);
                glm::quat q1(c.values[k + 1].w, c.values[k + 1].x, c.values[k + 1].y, c.values[k + 1].z);
                glm::quat q = glm::slerp(q0, q1, a);
                v = {q.x, q.y, q.z, q.w};
            } else {
                v = glm::mix(c.values[k], c.values[k + 1], a);
            }
        }
        switch (c.path) {
            case AnimChannel::Path::Translation: t_[c.node] = glm::vec3(v); break;
            case AnimChannel::Path::Rotation: r_[c.node] = glm::quat(v.w, v.x, v.y, v.z); break;
            case AnimChannel::Path::Scale: s_[c.node] = glm::vec3(v); break;
        }
    }
}

void ModelInstance::setWorldOverride(int n, const glm::mat4& w) {
    if (n < 0) return;
    override_[n] = w;
    hasOverride_[n] = 1;
}
void ModelInstance::clearWorldOverride(int n) { if (n >= 0) hasOverride_[n] = 0; }
void ModelInstance::setVisible(int n, bool v) { if (n >= 0) visibleSelf_[n] = v ? 1 : 0; }
void ModelInstance::setHighlight(int n, const glm::vec4& h) { if (n >= 0) highlightSelf_[n] = h; }
void ModelInstance::setObjectId(int n, uint32_t id) { if (n >= 0) objectId_[n] = id; }

void ModelInstance::updateWorld() {
    if (!m_) return;
    std::function<void(int, const glm::mat4&, bool, const glm::vec4&)> rec = [&](int n, const glm::mat4& parent, bool vis,
                                                                                   const glm::vec4& hl) {
        glm::mat4 local = glm::translate(glm::mat4(1.f), t_[n]) * glm::mat4_cast(r_[n]) * glm::scale(glm::mat4(1.f), s_[n]);
        world_[n] = hasOverride_[n] ? override_[n] : parent * local;
        visible_[n] = (vis && visibleSelf_[n]) ? 1 : 0;
        highlight_[n] = highlightSelf_[n].a > 0.f ? highlightSelf_[n] : hl;
        for (int c : m_->nodes[n].children) rec(c, world_[n], visible_[n], highlight_[n]);
    };
    for (int root : m_->roots) rec(root, root_, true, glm::vec4(0.f));
}

void ModelInstance::draw(gfx::Renderer& r, const gfx::DrawFlags& base) const {
    if (!m_) return;
    for (size_t i = 0; i < m_->nodes.size(); ++i) {
        const Node& n = m_->nodes[i];
        if (n.mesh < 0 || !visible_[i]) continue;
        gfx::DrawFlags f = base;
        if (highlight_[i].a > 0.f) f.highlight = highlight_[i];
        if (objectId_[i]) f.objectId = objectId_[i];
        for (const Primitive& p : m_->meshes[n.mesh]) r.draw(p.mesh, p.material, world_[i], f);
    }
}

int ModelInstance::pick(const glm::vec3& origin, const glm::vec3& dir, const std::string& prefix, float* distOut) const {
    if (!m_) return -1;
    int best = -1;
    float bestT = 1e30f;
    for (size_t i = 0; i < m_->nodes.size(); ++i) {
        const Node& n = m_->nodes[i];
        if (!visible_[i] || n.name.compare(0, prefix.size(), prefix) != 0) continue;
        // wezel sterujacy moze nie miec wlasnej siatki - wtedy bierzemy siatki dzieci
        std::vector<std::pair<int, gfx::AABB>> boxes;
        std::function<void(int)> collect = [&](int k) {
            const Node& nn = m_->nodes[k];
            if (nn.mesh >= 0)
                for (const Primitive& p : m_->meshes[nn.mesh]) boxes.push_back({k, p.bounds});
            for (int c : nn.children) collect(c);
        };
        collect(static_cast<int>(i));
        for (auto& [k, b] : boxes) {
            glm::mat4 inv = glm::inverse(world_[k]);
            glm::vec3 o = glm::vec3(inv * glm::vec4(origin, 1.f));
            glm::vec3 d = glm::vec3(inv * glm::vec4(dir, 0.f));
            glm::vec3 lo = b.min - glm::vec3(0.004f), hi = b.max + glm::vec3(0.004f);
            float tmin = -1e30f, tmax = 1e30f;
            bool miss = false;
            for (int a = 0; a < 3; ++a) {
                if (std::abs(d[a]) < 1e-9f) {
                    if (o[a] < lo[a] || o[a] > hi[a]) { miss = true; break; }
                    continue;
                }
                float t1 = (lo[a] - o[a]) / d[a], t2 = (hi[a] - o[a]) / d[a];
                if (t1 > t2) std::swap(t1, t2);
                tmin = std::max(tmin, t1);
                tmax = std::min(tmax, t2);
            }
            if (miss || tmax < std::max(tmin, 0.f)) continue;
            float t = std::max(tmin, 0.f);
            // odleglosc w swiecie
            glm::vec3 hit = glm::vec3(world_[k] * glm::vec4(o + d * t, 1.f));
            float wt = glm::length(hit - origin);
            if (wt < bestT) {
                bestT = wt;
                best = static_cast<int>(i);
            }
        }
    }
    if (distOut) *distOut = bestT;
    return best;
}

}  // namespace assets
