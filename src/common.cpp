#include "common.h"

#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <mutex>

namespace aiaim {

void logLine(const char* fmt, ...) {
    char buffer[2048];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);

    OutputDebugStringA(buffer);
    OutputDebugStringA("\n");

    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    std::ofstream f("PUBG-AiAim.log", std::ios::app);
    if (f) {
        const auto t = std::chrono::system_clock::now();
        const std::time_t tt = std::chrono::system_clock::to_time_t(t);
        std::tm tm{};
        localtime_s(&tm, &tt);
        char ts[32];
        std::strftime(ts, sizeof(ts), "%H:%M:%S", &tm);
        f << "[" << ts << "] " << buffer << "\n";
    }
}

}  // namespace aiaim
