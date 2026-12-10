// Okno diagnostyczne renderera (ImGui) - dla G3 pod F3.
#include "gfx/renderer_impl.h"

#include <imgui.h>

namespace gfx {

void Renderer::debugUi(bool* open) {
    Impl& r = *m;
    if (open && !*open) return;
    ImGui::SetNextWindowSize(ImVec2(380, 0), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Renderer (G1)", open)) {
        ImGui::End();
        return;
    }
    RenderSettings& S = r.S;
    const char* presets[] = {"Low", "Medium", "High", "Ultra"};
    int q = int(r.q);
    if (ImGui::Combo("Preset", &q, presets, 4)) setQuality(Quality(q));
    ImGui::Text("Wewn. %dx%d -> %dx%d", r.T.w, r.T.h, r.T.ow, r.T.oh);
    ImGui::Text("GPU %.2f ms  CPU %.2f ms  draw %d  tri %.2fM", r.st.gpuMs, r.st.cpuMs, r.st.drawCalls, r.st.triangles / 1e6f);
    if (ImGui::CollapsingHeader("Czasy GPU", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (int i = 0; i < r.timers.lastN; ++i) {
            if (r.timers.lastMs[i] < 0.005f) continue;
            ImGui::Text("%-12s %6.2f ms", r.timers.lastNames[i], r.timers.lastMs[i]);
        }
    }
    if (ImGui::CollapsingHeader("Ustawienia", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat("Skala renderu", &S.renderScale, 0.5f, 1.f, "%.2f");
        ImGui::Checkbox("Cienie", &S.shadows);
        ImGui::SameLine();
        ImGui::Checkbox("Kaskady (debug)", &S.debugCascades);
        ImGui::SliderInt("Kaskady", &S.shadowCascades, 1, 4);
        ImGui::SliderFloat("Zasieg cieni", &S.shadowDistance, 50.f, 800.f, "%.0f m");
        ImGui::SliderFloat("Lambda kaskad", &S.cascadeLambda, 0.f, 1.f);
        ImGui::SliderInt("PCF probki", &S.shadowPcfTaps, 1, 32);
        ImGui::SliderFloat("PCF promien", &S.shadowSoftness, 0.5f, 4.f);
        int res = S.shadowResolution;
        if (ImGui::SliderInt("Rozdz. cieni", &res, 512, 4096)) S.shadowResolution = (res / 256) * 256;
        ImGui::Checkbox("Cienie reflektorow", &S.spotShadows);
        ImGui::Checkbox("SSAO (GTAO)", &S.ssao);
        ImGui::SliderFloat("AO promien", &S.ssaoRadius, 0.2f, 3.f);
        ImGui::SliderFloat("AO sila", &S.ssaoStrength, 0.f, 1.5f);
        ImGui::Checkbox("TAA", &S.taa);
        ImGui::SameLine();
        ImGui::Checkbox("FXAA (bez TAA)", &S.fxaa);
        ImGui::SliderFloat("Wyostrzanie", &S.sharpen, 0.f, 1.f);
        ImGui::Checkbox("Bloom", &S.bloom);
        ImGui::SliderFloat("Bloom sila", &S.bloomStrength, 0.f, 0.2f);
        ImGui::Checkbox("Auto-ekspozycja", &S.autoExposure);
        ImGui::Combo("Tonemapping", &S.tonemapper, "ACES\0AgX\0");
        ImGui::SliderFloat("Kontrast", &S.contrast, 0.8f, 1.3f);
        ImGui::SliderFloat("Nasycenie", &S.saturation, 0.5f, 1.5f);
        ImGui::Checkbox("Winieta", &S.vignette);
        ImGui::SameLine();
        ImGui::Checkbox("Ziarno", &S.filmGrain);
        ImGui::Checkbox("Chmury", &S.clouds);
        ImGui::SameLine();
        ImGui::Checkbox("Cienie chmur", &S.cloudShadows);
        ImGui::SameLine();
        ImGui::Checkbox("Mgla", &S.fog);
        ImGui::Checkbox("Kolor slonca z atmosfery", &S.autoSunColor);
        ImGui::SliderFloat("Culling malych", &S.smallObjectCull, 0.f, 0.01f, "%.4f");
        ImGui::Combo("Widok debug", &S.debugView, "brak\0normalne\0AO\0ruch\0glebokosc\0klastry swiatel\0");
        if (ImGui::Button("Przeladuj shadery (F5)")) reloadShaders();
    }
    ImGui::Text("Aktualizacje nieba/IBL: %d", r.envUpdates);
    if (!r.lastShaderError.empty() && ImGui::CollapsingHeader("Ostatni blad shadera"))
        ImGui::TextWrapped("%s", r.lastShaderError.c_str());
    ImGui::End();
}

}  // namespace gfx
