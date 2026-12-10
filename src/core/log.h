#pragma once
#include <cstdio>
#include <cstdarg>

namespace core {
enum class LogLevel { Info, Warn, Error };
void logf(LogLevel lvl, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
}

#define LOGI(...) ::core::logf(::core::LogLevel::Info, __VA_ARGS__)
#define LOGW(...) ::core::logf(::core::LogLevel::Warn, __VA_ARGS__)
#define LOGE(...) ::core::logf(::core::LogLevel::Error, __VA_ARGS__)
