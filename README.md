# ftLogger

Small asynchronous C++20 logger for game engines. Messages are written on a dedicated thread.

    [ThreadName/LEVEL] what [HH:MM:SS]

## Add to a CMake project

```cmake
include(FetchContent)
FetchContent_Declare(ftLogger
    GIT_REPOSITORY https://github.com/aerogz/ftLogger.git
    GIT_TAG main)
FetchContent_MakeAvailable(ftLogger)

target_link_libraries(your_target PRIVATE ftLogger::ftLogger)
```
## Usage

```cpp
#include <ftLogger.hpp>

int main() {
    ftLoggerInit();
    ftLoggerSetLevel(ftLogLevel::Info);
    ftLoggerSetCurrentThreadName("Main");
    ftSuccess("Renderer ready");
    ftInfo("Set: {}", 42);
    ftLoggerShutdown();
}
```

Functions: `ftDebug`, `ftInfo`, `ftSuccess`, `ftWarn`, `ftError`, `ftFatal`, `ftLoggerFlush`.

Formatting uses `std::format`, so you need GCC 13+, Clang with a standard library that has `<format>` (libc++ 17+), or Visual Studio 2019 16.10+.