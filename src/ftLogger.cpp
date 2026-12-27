#include "ftLogger.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#if defined(_WIN32)
    #ifndef _WIN32_WINNT
        #define _WIN32_WINNT 0x0A00 // SetThreadDescription needs Windows 10
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
    #include <io.h>
#else
    #include <pthread.h>
    #include <unistd.h>
#endif

namespace {

using Clock = std::chrono::system_clock;

struct Entry {
    ftLogLevel level;
    std::string thread;
    std::string what;
    Clock::time_point time;
};

struct Logger {
    std::mutex lifecycle;           // serialises init and shutdown
    std::mutex mutex;               // guards the fields below
    std::condition_variable wake;   // writer waits for work
    std::condition_variable done;   // flush waits for the writer
    std::vector<Entry> queue;
    std::uint64_t pushed = 0;
    std::uint64_t written = 0;
    bool running = false;
    bool atExitRegistered = false;

    std::thread worker;
    std::mutex output;              // guards stdout
    bool colour = false;
    std::atomic<ftLogLevel> level{ftLogLevel::Debug};
};

// Never destroyed, so logging from static destructors stays safe.
Logger& logger() {
    static Logger* instance = new Logger;
    return *instance;
}

thread_local std::string t_name;

const std::string& currentThreadName() {
    static std::atomic<unsigned> next{1};
    if (t_name.empty()) t_name = "Thread-" + std::to_string(next++);
    return t_name;
}

void setOsThreadName(const std::string& name) {
#if defined(_WIN32)
    int len = MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, nullptr, 0);
    if (len > 0) {
        std::wstring wide(static_cast<size_t>(len), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, wide.data(), len);
        SetThreadDescription(GetCurrentThread(), wide.c_str());
    }
#elif defined(__APPLE__)
    pthread_setname_np(name.substr(0, 63).c_str());
#elif defined(__linux__)
    // Linux limits thread names to 15 characters + '\0'
    pthread_setname_np(pthread_self(), name.substr(0, 15).c_str());
#endif
}

bool enableColour() {
    if (std::getenv("NO_COLOR")) return false;
#if defined(_WIN32)
    if (!_isatty(_fileno(stdout))) return false;
    SetConsoleOutputCP(CP_UTF8);
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    return GetConsoleMode(out, &mode) &&
           SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
    return isatty(fileno(stdout)) != 0;
#endif
}

struct Style { const char* name; const char* colour; };

Style styleFor(ftLogLevel level) {
    switch (level) {
        case ftLogLevel::Debug:   return {"DEBUG",   "\033[36m"};      // cyan
        case ftLogLevel::Info:    return {"INFO",    "\033[37m"};      // white
        case ftLogLevel::Success: return {"SUCCESS", "\033[32m"};      // green
        case ftLogLevel::Warn:    return {"WARN",    "\033[33m"};      // yellow
        case ftLogLevel::Error:   return {"ERROR",   "\033[31m"};      // red
        case ftLogLevel::Fatal:   return {"FATAL",   "\033[1;97;41m"}; // white on red
        default:                  return {"?",       ""};
    }
}

// Caller must hold logger().output.
void writeEntry(const Entry& e, bool colour) {
    const std::time_t t = Clock::to_time_t(e.time);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char time[16];
    std::strftime(time, sizeof time, "%H:%M:%S", &tm);

    const Style s = styleFor(e.level);
    std::fprintf(stdout, "%s[%s/%s] %s [%s]%s\n",
                 colour ? s.colour : "", e.thread.c_str(), s.name,
                 e.what.c_str(), time, colour ? "\033[0m" : "");
}

void workerMain() {
    Logger& log = logger();
    t_name = "Logger";
    setOsThreadName(t_name);

    std::vector<Entry> batch;
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(log.mutex);
            log.wake.wait(lock, [&] { return !log.queue.empty() || !log.running; });
            if (log.queue.empty()) break; // stopped and fully drained
            batch.swap(log.queue);        // hold the lock as briefly as possible
        }
        {
            std::lock_guard<std::mutex> lock(log.output);
            for (const Entry& e : batch) writeEntry(e, log.colour);
            std::fflush(stdout);
        }
        {
            std::lock_guard<std::mutex> lock(log.mutex);
            log.written += batch.size();
        }
        log.done.notify_all();
        batch.clear();
    }
}

void submit(ftLogLevel level, const std::string& what) {
    Logger& log = logger();
    if (!ftLoggerShouldLog(level)) return;

    Entry e{level, currentThreadName(), what, Clock::now()};
    {
        std::lock_guard<std::mutex> lock(log.mutex);
        if (log.running) {
            log.queue.push_back(std::move(e));
            ++log.pushed;
            log.wake.notify_one();
            return;
        }
    }
    // Not initialised or already shut down: write directly.
    std::lock_guard<std::mutex> lock(log.output);
    writeEntry(e, log.colour);
    std::fflush(stdout);
}

} // namespace

void ftLoggerInit() {
    Logger& log = logger();
    std::lock_guard<std::mutex> life(log.lifecycle);
    if (log.worker.joinable()) return;

    if (t_name.empty()) ftLoggerSetCurrentThreadName("Main");
    {
        std::lock_guard<std::mutex> lock(log.output);
        log.colour = enableColour();
    }
    {
        std::lock_guard<std::mutex> lock(log.mutex);
        log.running = true;
    }
    log.worker = std::thread(workerMain);

    if (!log.atExitRegistered) {
        std::atexit(ftLoggerShutdown);
        log.atExitRegistered = true;
    }
}

void ftLoggerShutdown() {
    Logger& log = logger();
    std::lock_guard<std::mutex> life(log.lifecycle);
    if (!log.worker.joinable()) return;
    {
        std::lock_guard<std::mutex> lock(log.mutex);
        log.running = false;
    }
    log.wake.notify_one();
    log.worker.join();
}

void ftLoggerFlush() {
    Logger& log = logger();
    std::unique_lock<std::mutex> lock(log.mutex);
    const std::uint64_t target = log.pushed;
    log.done.wait(lock, [&] { return log.written >= target; });
}

void ftLoggerSetLevel(ftLogLevel level) {
    logger().level.store(level, std::memory_order_relaxed);
}

bool ftLoggerShouldLog(ftLogLevel level) {
    return level >= logger().level.load(std::memory_order_relaxed);
}

void ftLoggerSetCurrentThreadName(const std::string& name) {
    t_name = name;
    setOsThreadName(name);
}

void ftDebug(const std::string& what)   { submit(ftLogLevel::Debug, what); }
void ftInfo(const std::string& what)    { submit(ftLogLevel::Info, what); }
void ftSuccess(const std::string& what) { submit(ftLogLevel::Success, what); }
void ftWarn(const std::string& what)    { submit(ftLogLevel::Warn, what); }
void ftError(const std::string& what)   { submit(ftLogLevel::Error, what); }
void ftFatal(const std::string& what) {
    submit(ftLogLevel::Fatal, what);
    ftLoggerFlush();
}
