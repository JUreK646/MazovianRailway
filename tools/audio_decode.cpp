// audio_decode - dekoder plikow audio do WAV (float32) dla obrobki probek ER75 (H3).
// Obsluguje: MP3, FLAC, WAV (miniaudio) oraz OGG Vorbis (stb_vorbis).
// Budowanie (z katalogu projektu):
//   g++ -O2 -std=c++17 -Ithird_party/miniaudio -Ithird_party/stb tools/audio_decode.cpp -o build/audio_decode -ldl -lpthread -lm
// Uzycie: build/audio_decode wejscie.mp3 wyjscie.wav [czestotliwosc=48000] [kanaly=0 (jak w zrodle)]
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#define MA_NO_DEVICE_IO
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#include <cstdio>
#include <cstdlib>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "uzycie: %s wejscie wyjscie.wav [sr] [kanaly]\n", argv[0]);
        return 1;
    }
    ma_uint32 sr = argc > 3 ? ma_uint32(std::atoi(argv[3])) : 48000, ch = argc > 4 ? ma_uint32(std::atoi(argv[4])) : 0;
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, ch, sr);
    cfg.resampling.algorithm = ma_resample_algorithm_linear;
    cfg.resampling.linear.lpfOrder = 8;
    ma_decoder dec;
    if (ma_decoder_init_file(argv[1], &cfg, &dec) != MA_SUCCESS) {
        std::fprintf(stderr, "nie mozna zdekodowac %s\n", argv[1]);
        return 2;
    }
    std::vector<float> all, buf(4096 * 8);
    ma_uint32 nch = dec.outputChannels;
    for (;;) {
        ma_uint64 got = 0;
        ma_decoder_read_pcm_frames(&dec, buf.data(), 4096, &got);
        if (got == 0) break;
        all.insert(all.end(), buf.begin(), buf.begin() + long(got * nch));
    }
    ma_decoder_uninit(&dec);
    FILE* f = std::fopen(argv[2], "wb");
    if (!f) return 3;
    auto w32 = [&](ma_uint32 v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](ma_uint16 v) { std::fwrite(&v, 2, 1, f); };
    ma_uint32 bytes = ma_uint32(all.size() * 4);
    std::fwrite("RIFF", 1, 4, f); w32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    w32(16); w16(3); w16(ma_uint16(nch)); w32(sr); w32(sr * nch * 4); w16(ma_uint16(nch * 4)); w16(32);
    std::fwrite("data", 1, 4, f); w32(bytes);
    std::fwrite(all.data(), 4, all.size(), f);
    std::fclose(f);
    std::printf("%s: %u kanal(y), %u Hz, %.2f s\n", argv[2], nch, sr, double(all.size()) / nch / sr);
    return 0;
}
