#include "plugin.h"

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    DisableThreadLibraryCalls(module);
    if (reason == DLL_PROCESS_ATTACH) {
        return PluginInit(module);
    }
    if (reason == DLL_PROCESS_DETACH) {
        PluginShutdown();
    }
    return TRUE;
}
