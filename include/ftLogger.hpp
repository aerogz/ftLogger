#pragma once
// ftLogger: small asynchronous logger. Requires C++20.
#include <format>
#include <string>
#include <utility>

enum class ftLogLevel { Debug = 0, Info, Success, Warn, Error, Fatal, Off };

// Starts the logger thread. The calling thread is named "Main" if it has no name.
void ftLoggerInit();
// Writes everything still queued and stops the logger thread (also runs at exit).
void ftLoggerShutdown();
// Blocks until everything logged before this call has been written.
void ftLoggerFlush();

// Messages below this level are discarded.
void ftLoggerSetLevel(ftLogLevel level);
// Names the calling thread, both in the log and in the debugger.
void ftLoggerSetCurrentThreadName(const std::string& name);

void ftDebug(const std::string& what);
void ftInfo(const std::string& what);
void ftSuccess(const std::string& what);
void ftWarn(const std::string& what);
void ftError(const std::string& what);
void ftFatal(const std::string& what); // flushes before returning; does not abort

// Formatted versions, e.g. ftInfo("Set: {}", thing).
// The format string must be a literal and is checked at compile time.
bool ftLoggerShouldLog(ftLogLevel level);

#define FT_DEFINE_FORMATTED(name, level)                                        \
    template <class First, class... Rest>                                       \
    void name(std::format_string<First, Rest...> fmt, First&& first,            \
              Rest&&... rest) {                                                 \
        if (!ftLoggerShouldLog(level)) return; /* skip the formatting cost */   \
        name(std::format(fmt, std::forward<First>(first),                       \
                         std::forward<Rest>(rest)...));                         \
    }

FT_DEFINE_FORMATTED(ftDebug, ftLogLevel::Debug)
FT_DEFINE_FORMATTED(ftInfo, ftLogLevel::Info)
FT_DEFINE_FORMATTED(ftSuccess, ftLogLevel::Success)
FT_DEFINE_FORMATTED(ftWarn, ftLogLevel::Warn)
FT_DEFINE_FORMATTED(ftError, ftLogLevel::Error)
FT_DEFINE_FORMATTED(ftFatal, ftLogLevel::Fatal)

#undef FT_DEFINE_FORMATTED
