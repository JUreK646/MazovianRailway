#include "core/log.h"
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace core {
static std::mutex g_logMutex;

void logf(LogLevel lvl, const char* fmt, ...) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    static const auto t0 = std::chrono::steady_clock::now();
    const char* tag = lvl == LogLevel::Info ? "INFO" : lvl == LogLevel::Warn ? "WARN" : "BLAD";
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    char line[2048];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    FILE* out = lvl == LogLevel::Info ? stdout : stderr;
    std::fprintf(out, "[%10.3f] %s: %s\n", t, tag, line);
    std::fflush(out);
#ifdef _WIN32
    static FILE* lf = std::fopen("log.txt", "w");  // gra bez okna konsoli - dziennik obok pliku .exe
    if (lf) {
        std::fprintf(lf, "[%10.3f] %s: %s\n", t, tag, line);
        std::fflush(lf);
    }
#endif
}
}  // namespace core
