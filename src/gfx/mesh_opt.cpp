// Optymalizacja siatek przy ladowaniu: kolejnosc trojkatow pod cache wierzcholkow (Forsyth)
// + kolejnosc wierzcholkow wg pierwszego uzycia (lokalnosc pobierania).
#include "gfx/renderer_impl.h"

#include <cmath>
#include <deque>

namespace gfx {

float simulateAcmr(const std::vector<uint32_t>& idx, size_t nv, int cacheSize) {
    if (idx.size() < 3) return 0.f;
    std::vector<int> stamp(nv, -1000000);
    int t = 0, misses = 0;
    for (uint32_t v : idx) {
        if (v >= nv) continue;
        if (t - stamp[v] >= cacheSize) {  // FIFO
            ++misses;
            stamp[v] = t++;
        }
    }
    return float(misses) / float(idx.size() / 3);
}

namespace {
constexpr int kCache = 32;
float vertexScore(int cachePos, int remaining) {
    if (remaining <= 0) return -1.f;
    float s = 0.f;
    if (cachePos >= 0) s = cachePos < 3 ? 0.75f : std::pow(1.f - float(cachePos - 3) / float(kCache - 3), 1.5f);
    return s + 2.f / std::sqrt(float(remaining));
}
}  // namespace

void optimizeMesh(std::vector<Vertex>& verts, std::vector<uint32_t>& idx) {
    size_t nv = verts.size(), nt = idx.size() / 3;
    if (nt < 64 || nv == 0) return;
    for (uint32_t v : idx)
        if (v >= nv) return;
    std::vector<uint32_t> offs(nv + 1, 0), remaining(nv, 0);
    for (uint32_t v : idx) remaining[v]++;
    for (size_t i = 0; i < nv; ++i) offs[i + 1] = offs[i] + remaining[i];
    std::vector<uint32_t> adj(idx.size()), fill(offs.begin(), offs.end() - 1);
    for (size_t t = 0; t < nt; ++t)
        for (int k = 0; k < 3; ++k) adj[fill[idx[t * 3 + k]]++] = uint32_t(t);
    std::vector<int> cachePos(nv, -1);
    std::vector<float> vs(nv), ts(nt, 0.f);
    std::vector<uint8_t> added(nt, 0);
    for (size_t i = 0; i < nv; ++i) vs[i] = vertexScore(-1, int(remaining[i]));
    for (size_t t = 0; t < nt; ++t) ts[t] = vs[idx[t * 3]] + vs[idx[t * 3 + 1]] + vs[idx[t * 3 + 2]];
    std::vector<uint32_t> out;
    out.reserve(idx.size());
    std::vector<uint32_t> cache;
    cache.reserve(kCache + 3);
    size_t scan = 0;
    int best = -1;
    float bestScore = -1.f;
    for (size_t t = 0; t < nt; ++t)
        if (ts[t] > bestScore) {
            bestScore = ts[t];
            best = int(t);
        }
    while (true) {
        if (best < 0) {
            while (scan < nt && added[scan]) ++scan;
            if (scan >= nt) break;
            best = int(scan);
        }
        uint32_t tri = uint32_t(best);
        added[tri] = 1;
        uint32_t tv[3] = {idx[tri * 3], idx[tri * 3 + 1], idx[tri * 3 + 2]};
        for (uint32_t v : tv) {
            out.push_back(v);
            // usun trojkat z listy sasiedztwa wierzcholka
            uint32_t b = offs[v], e = b + remaining[v];
            for (uint32_t k = b; k < e; ++k)
                if (adj[k] == tri) {
                    adj[k] = adj[e - 1];
                    break;
                }
            remaining[v]--;
        }
        // aktualizacja cache (LRU): nowe na poczatek
        std::vector<uint32_t> nc;
        nc.reserve(kCache + 3);
        for (uint32_t v : tv) nc.push_back(v);
        for (uint32_t v : cache)
            if (v != tv[0] && v != tv[1] && v != tv[2]) nc.push_back(v);
        for (size_t i = 0; i < nc.size(); ++i) cachePos[nc[i]] = i < size_t(kCache) ? int(i) : -1;
        for (uint32_t v : nc) vs[v] = vertexScore(cachePos[v], int(remaining[v]));
        if (nc.size() > size_t(kCache)) nc.resize(kCache);
        cache.swap(nc);
        // przelicz trojkaty z wierzcholkow w cache, wybierz najlepszy
        best = -1;
        bestScore = -1.f;
        for (uint32_t v : cache) {
            uint32_t b = offs[v], e = b + remaining[v];
            for (uint32_t k = b; k < e; ++k) {
                uint32_t t = adj[k];
                float s = vs[idx[t * 3]] + vs[idx[t * 3 + 1]] + vs[idx[t * 3 + 2]];
                ts[t] = s;
                if (s > bestScore) {
                    bestScore = s;
                    best = int(t);
                }
            }
        }
    }
    idx.swap(out);
    // kolejnosc wierzcholkow wg pierwszego uzycia
    std::vector<uint32_t> remap(nv, 0xFFFFFFFFu);
    std::vector<Vertex> nvtx;
    nvtx.reserve(nv);
    for (uint32_t& v : idx) {
        if (remap[v] == 0xFFFFFFFFu) {
            remap[v] = uint32_t(nvtx.size());
            nvtx.push_back(verts[v]);
        }
        v = remap[v];
    }
    verts.swap(nvtx);
}

}  // namespace gfx
