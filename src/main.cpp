#include "app.h"

#include <windows.h>

#include <string>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    wchar_t* slash = wcsrchr(exePath, L'\\');
    if (slash) {
        *slash = L'\0';
        SetCurrentDirectoryW(exePath);
    }

    aiaim::logLine("PUBG-AiAim starting");

    aiaim::App app;
    if (!app.init()) {
        aiaim::logLine("PUBG-AiAim init failed");
        return 1;
    }
    const int rc = app.run();
    app.shutdown();
    return rc;
}
