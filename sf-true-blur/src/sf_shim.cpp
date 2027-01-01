// sf_shim.cpp — слой шимов SAMPFUNCS API для сборки под MinGW GCC.
//
// Проект компилируется с -DSAMPFUNCS_API= (см. build_gcc.bat), поэтому
// обращения к API идут напрямую к символам Itanium-mangling (__ZN9SAMPFUNCS...).
// Реальные экспорты SAMPFUNCS.asi используют mangling MSVC
// (`?getSAMP@SAMPFUNCS@@...`), поэтому каждый шим находит реальную функцию
// через GetProcAddress и вызывает её с тем же соглашением, что MSVC.
//
// Соглашения вызова (проверены в NexaOilBot-SF):
//  * обычные методы — thiscall: this в %ecx, аргументы на стеке, callee-pop;
//  * вариадик-методы (Log, AddChatMessage) — this кладётся на стек первым
//    аргументом (cdecl), как в реальных экспортах;
//  * registerChatCommand — std::string MSVC передаётся копией 24 байта
//    на стеке, GCC передаёт std::string указателем (Itanium), поэтому
//    строка конвертируется в MSVC-layout через трамплины.

#ifdef __GNUC__

#include <SAMPFUNCS_API.h>
#include "plugin.h"

#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <tlhelp32.h>

namespace {

HMODULE hostModule() {
    static HMODULE module = []() -> HMODULE {
        HMODULE m = GetModuleHandleA("SAMPFUNCS.asi");
        if (!m) {
            m = GetModuleHandleA("SAMPFUNCS.dll");
        }
        if (m) {
            return m;
        }
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
        if (snapshot == INVALID_HANDLE_VALUE) {
            return nullptr;
        }
        MODULEENTRY32W entry;
        memset(&entry, 0, sizeof(entry));
        entry.dwSize = sizeof(entry);
        HMODULE found = nullptr;
        if (Module32FirstW(snapshot, &entry)) {
            do {
                if (GetProcAddress(entry.hModule, "?getSAMP@SAMPFUNCS@@QAEPAVSFSAMP@@XZ")) {
                    found = entry.hModule;
                    break;
                }
            } while (Module32NextW(snapshot, &entry));
        }
        CloseHandle(snapshot);
        return found;
    }();
    return module;
}

FARPROC proc(const char* name) {
    HMODULE module = hostModule();
    return module ? GetProcAddress(module, name) : nullptr;
}

template <typename Fn>
Fn resolve(const char* name) {
    return reinterpret_cast<Fn>(proc(name));
}

bool isReadableRange(const void* pointer, size_t bytes) {
    if (!pointer || bytes == 0u) {
        return false;
    }
    const auto* cursor = static_cast<const unsigned char*>(pointer);
    const auto* stop = cursor + bytes;
    while (cursor < stop) {
        MEMORY_BASIC_INFORMATION info;
        memset(&info, 0, sizeof(info));
        if (VirtualQuery(cursor, &info, sizeof(info)) == 0) {
            return false;
        }
        if (info.State != MEM_COMMIT || (info.Protect & PAGE_GUARD) != 0) {
            return false;
        }
        const DWORD protection = info.Protect & 0xFF;
        const bool readable =
            protection == PAGE_READONLY || protection == PAGE_READWRITE ||
            protection == PAGE_EXECUTE_READ || protection == PAGE_EXECUTE_READWRITE ||
            protection == PAGE_WRITECOPY || protection == PAGE_EXECUTE_WRITECOPY;
        if (!readable) {
            return false;
        }
        const auto* regionEnd =
            static_cast<const unsigned char*>(info.BaseAddress) + info.RegionSize;
        if (regionEnd <= cursor) {
            return false;
        }
        cursor = regionEnd;
    }
    return true;
}

// Layout строки MSVC (32-bit): буфер/указатель 16, размер 4, вместимость 4.
struct MsvcString {
    union {
        char* ptr;
        char buf[16];
    };
    unsigned size;
    unsigned capacity;
};

static_assert(sizeof(MsvcString) == 24, "MSVC std::string must be 24 bytes");
static_assert(offsetof(MsvcString, size) == 16, "MSVC std::string size offset");
static_assert(offsetof(MsvcString, capacity) == 20, "MSVC std::string capacity offset");

constexpr int kMaxChatCommands = 8;

CommandProc g_chatCallbacks[kMaxChatCommands] = {};

std::string fromMsvc(const MsvcString& value) {
    constexpr unsigned kMaxChatLength = 4096u;
    unsigned length = value.size;
    if (value.capacity < 16u) {
        if (length > 15u) {
            length = 15u;
        }
        return std::string(value.buf, length);
    }
    if (!value.ptr || length == 0u) {
        return std::string();
    }
    if (!isReadableRange(value.ptr, 1u)) {
        return std::string();
    }
    if (length > kMaxChatLength) {
        length = kMaxChatLength;
    }
    MEMORY_BASIC_INFORMATION info;
    memset(&info, 0, sizeof(info));
    if (VirtualQuery(value.ptr, &info, sizeof(info)) != 0) {
        const auto* start = reinterpret_cast<const unsigned char*>(value.ptr);
        const auto* regionEnd =
            static_cast<const unsigned char*>(info.BaseAddress) + info.RegionSize;
        if (regionEnd > start + 1u) {
            const size_t available = static_cast<size_t>(regionEnd - start - 1u);
            const unsigned maxByRegion = available < kMaxChatLength
                ? static_cast<unsigned>(available)
                : kMaxChatLength;
            if (length > maxByRegion) {
                length = maxByRegion;
            }
        } else {
            return std::string();
        }
    }
    return std::string(value.ptr, length);
}

void dispatchChatCommand(int slot, const MsvcString& params) {
    if (slot < 0 || slot >= kMaxChatCommands || !g_chatCallbacks[slot]) {
        return;
    }
    try {
        g_chatCallbacks[slot](fromMsvc(params));
    } catch (const std::exception& e) {
        if (SF) {
            SF->Log("[SFBlur] chat dispatch exception: %s", e.what());
        }
    } catch (...) {
        if (SF) {
            SF->Log("[SFBlur] chat dispatch unknown exception");
        }
    }
}

#define SFBLUR_CHAT_TRAMPOLINE(N)                                          \
    void __stdcall chatCommandTrampoline##N(MsvcString params) {           \
        try {                                                              \
            dispatchChatCommand(N, params);                                \
        } catch (const std::exception& e) {                                \
            if (SF) {                                                      \
                SF->Log("[SFBlur] chat trampoline exception: %s",         \
                        e.what());                                         \
            }                                                              \
        } catch (...) {                                                    \
            if (SF) {                                                      \
                SF->Log("[SFBlur] chat trampoline unknown exception");    \
            }                                                              \
        }                                                                  \
    }

SFBLUR_CHAT_TRAMPOLINE(0)
SFBLUR_CHAT_TRAMPOLINE(1)
SFBLUR_CHAT_TRAMPOLINE(2)
SFBLUR_CHAT_TRAMPOLINE(3)
SFBLUR_CHAT_TRAMPOLINE(4)
SFBLUR_CHAT_TRAMPOLINE(5)
SFBLUR_CHAT_TRAMPOLINE(6)
SFBLUR_CHAT_TRAMPOLINE(7)

using ChatTrampoline = void (__stdcall*)(MsvcString);

ChatTrampoline g_chatTrampolines[kMaxChatCommands] = {
    &chatCommandTrampoline0,
    &chatCommandTrampoline1,
    &chatCommandTrampoline2,
    &chatCommandTrampoline3,
    &chatCommandTrampoline4,
    &chatCommandTrampoline5,
    &chatCommandTrampoline6,
    &chatCommandTrampoline7,
};

}  // namespace

// ---------------------------------------------------------------------------
// SAMPFUNCS
// ---------------------------------------------------------------------------

bool SAMPFUNCS::initPlugin(void (__stdcall* PluginThread)(void), HMODULE hModule) {
    using Fn = bool (__thiscall*)(SAMPFUNCS*, void (__stdcall*)(void), HMODULE);
    Fn real = resolve<Fn>("?initPlugin@SAMPFUNCS@@QAE_NP6GXXZPAUHINSTANCE__@@@Z");
    return real ? real(this, PluginThread, hModule) : false;
}

void SAMPFUNCS::Log(const char* pText, ...) {
    char formatted[16384];
    formatted[0] = '\0';
    if (pText) {
        va_list args;
        va_start(args, pText);
        vsnprintf(formatted, sizeof(formatted), pText, args);
        va_end(args);
        formatted[sizeof(formatted) - 1] = '\0';
    }

    // Реальный Log прогонит текст через printf второй раз — экранируем '%'.
    char escaped[32768];
    size_t out = 0;
    for (size_t i = 0; formatted[i] != '\0' && out + 2 < sizeof(escaped); ++i) {
        if (formatted[i] == '%') {
            escaped[out++] = '%';
        }
        escaped[out++] = formatted[i];
    }
    escaped[out] = '\0';

    using Fn = void (__cdecl*)(SAMPFUNCS*, const char*);
    Fn real = resolve<Fn>("?Log@SAMPFUNCS@@QAAXPBDZZ");
    if (real) {
        real(this, escaped);
    }
}

SFSAMP* SAMPFUNCS::getSAMP() {
    using Fn = SFSAMP* (__thiscall*)(SAMPFUNCS*);
    Fn real = resolve<Fn>("?getSAMP@SAMPFUNCS@@QAEPAVSFSAMP@@XZ");
    return real ? real(this) : nullptr;
}

SFRender* SAMPFUNCS::getRender() {
    using Fn = SFRender* (__thiscall*)(SAMPFUNCS*);
    Fn real = resolve<Fn>("?getRender@SAMPFUNCS@@QAEPAVSFRender@@XZ");
    return real ? real(this) : nullptr;
}

SFGame* SAMPFUNCS::getGame() {
    using Fn = SFGame* (__thiscall*)(SAMPFUNCS*);
    Fn real = resolve<Fn>("?getGame@SAMPFUNCS@@QAEPAVSFGame@@XZ");
    return real ? real(this) : nullptr;
}

// ---------------------------------------------------------------------------
// SFRender
// ---------------------------------------------------------------------------

HRESULT SFRender::BeginRender() {
    using Fn = HRESULT (__thiscall*)(SFRender*);
    Fn real = resolve<Fn>("?BeginRender@SFRender@@QAEJXZ");
    return real ? real(this) : E_FAIL;
}

HRESULT SFRender::EndRender() {
    using Fn = HRESULT (__thiscall*)(SFRender*);
    Fn real = resolve<Fn>("?EndRender@SFRender@@QAEJXZ");
    return real ? real(this) : E_FAIL;
}

IDirect3DDevice9* SFRender::getD3DDevice() {
    using Fn = IDirect3DDevice9* (__thiscall*)(SFRender*);
    Fn real = resolve<Fn>("?getD3DDevice@SFRender@@QAEPAUIDirect3DDevice9@@XZ");
    return real ? real(this) : nullptr;
}

void SFRender::registerD3DCallback(eDirect3DDeviceMethods eMethod, void* pFunc) {
    using Fn = void (__thiscall*)(SFRender*, eDirect3DDeviceMethods, void*);
    Fn real = resolve<Fn>("?registerD3DCallback@SFRender@@QAEXW4eDirect3DDeviceMethods@@PAX@Z");
    if (real) {
        real(this, eMethod, pFunc);
    }
}

// ---------------------------------------------------------------------------
// SFSAMP
// ---------------------------------------------------------------------------

bool SFSAMP::IsInitialized() {
    using Fn = bool (__thiscall*)(SFSAMP*);
    Fn real = resolve<Fn>("?IsInitialized@SFSAMP@@QAE_NXZ");
    return real ? real(this) : false;
}

stChatInfo* SFSAMP::getChat() {
    using Fn = stChatInfo* (__thiscall*)(SFSAMP*);
    Fn real = resolve<Fn>("?getChat@SFSAMP@@QAEPAUstChatInfo@@XZ");
    return real ? real(this) : nullptr;
}

bool SFSAMP::registerChatCommand(std::string command, CommandProc callback) {
    int slot = -1;
    for (int i = 0; i < kMaxChatCommands; ++i) {
        if (!g_chatCallbacks[i]) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        return false;
    }

    // Имена команд короче 15 символов, поэтому всегда попадаем в SSO-буфер.
    MsvcString ms;
    memset(&ms, 0, sizeof(ms));
    size_t length = command.size();
    if (length > 15u) {
        length = 15u;
    }
    ms.capacity = 15;
    ms.size = static_cast<unsigned>(length);
    if (length != 0) {
        memcpy(ms.buf, command.data(), length);
    }
    ms.buf[length] = '\0';

    using Fn = bool (__thiscall*)(SFSAMP*, MsvcString, CommandProc);
    Fn real = resolve<Fn>(
        "?registerChatCommand@SFSAMP@@QAE_NV?$basic_string@DU?$char_traits@D@std@@"
        "V?$allocator@D@2@@std@@P6GX0@Z@Z"
    );
    if (!real) {
        return false;
    }

    g_chatCallbacks[slot] = callback;
    auto trampoline = reinterpret_cast<CommandProc>(g_chatTrampolines[slot]);
    bool registered = real(this, ms, trampoline);
    if (!registered) {
        g_chatCallbacks[slot] = nullptr;
    }
    return registered;
}

// ---------------------------------------------------------------------------
// stChatInfo
// ---------------------------------------------------------------------------

void stChatInfo::AddChatMessage(D3DCOLOR Color, const char* Text, ...) {
    char formatted[4096];
    formatted[0] = '\0';
    if (Text) {
        va_list args;
        va_start(args, Text);
        vsnprintf(formatted, sizeof(formatted), Text, args);
        va_end(args);
        formatted[sizeof(formatted) - 1] = '\0';
    }

    using Fn = void (__cdecl*)(stChatInfo*, D3DCOLOR, const char*);
    Fn real = resolve<Fn>("?AddChatMessage@stChatInfo@@QAAXIPBDZZ");
    if (real) {
        real(this, Color, formatted);
    }
}

// ---------------------------------------------------------------------------
// SFGame
// ---------------------------------------------------------------------------

void SFGame::registerWndProcCallback(
    WndProcCallbackPriority eCallbackPriority,
    bool (__stdcall* pFunc)(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
) {
    using Fn = void (__thiscall*)(SFGame*, WndProcCallbackPriority,
                                  bool (__stdcall*)(HWND, UINT, WPARAM, LPARAM));
    Fn real = resolve<Fn>(
        "?registerWndProcCallback@SFGame@@QAEXW4WndProcCallbackPriority@1@"
        "P6G_NPAUHWND__@@IIJ@Z@Z"
    );
    if (real) {
        real(this, eCallbackPriority, pFunc);
    }
}

#endif  // __GNUC__
