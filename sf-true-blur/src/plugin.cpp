#include "plugin.h"
#include "TrueBlur.h"
#include "menu.h"

#include <cstdarg>
#include <cstdio>
#include <string>

std::unique_ptr<SAMPFUNCS> SF;
TrueBlur g_blur;
volatile bool g_exiting = false;

namespace {

bool g_commandsRegistered = false;
bool g_renderRegistered = false;
bool g_wndRegistered = false;

bool isReadable(const void* pointer) {
    if (!pointer) {
        return false;
    }
    MEMORY_BASIC_INFORMATION info = {};
    if (VirtualQuery(pointer, &info, sizeof(info)) == 0) {
        return false;
    }
    if (info.State != MEM_COMMIT || (info.Protect & PAGE_GUARD) != 0) {
        return false;
    }
    const DWORD protection = info.Protect & 0xFF;
    return protection == PAGE_READONLY || protection == PAGE_READWRITE ||
        protection == PAGE_EXECUTE_READ || protection == PAGE_EXECUTE_READWRITE ||
        protection == PAGE_WRITECOPY || protection == PAGE_EXECUTE_WRITECOPY;
}

void chatMessage(D3DCOLOR color, const char* fmt, ...) {
    if (g_exiting || !SF) {
        return;
    }
    auto* samp = SF->getSAMP();
    auto* chat = samp ? samp->getChat() : nullptr;
    if (!chat) {
        SF->Log("[SFBlur] chat is unavailable");
        return;
    }

    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    buf[sizeof(buf) - 1] = '\0';

    chat->AddChatMessage(color, "%s", buf);
}

void screenSize(IDirect3DDevice9* device, int& width, int& height) {
    width = 0;
    height = 0;

    IDirect3DSurface9* target = nullptr;
    if (FAILED(device->GetRenderTarget(0, &target)) || !target) {
        return;
    }
    D3DSURFACE_DESC desc = {};
    if (SUCCEEDED(target->GetDesc(&desc))) {
        width = static_cast<int>(desc.Width);
        height = static_cast<int>(desc.Height);
    }
    target->Release();
}

void CALLBACK cmdSfBlur(std::string params) {
    g_blur.enabled = !g_blur.enabled;
    chatMessage(D3DCOLOR_XRGB(0xA0, 0xFF, 0xA0), "[SFBlur] true blur %s",
        g_blur.enabled ? "enabled" : "disabled");
}

void CALLBACK cmdSfBlurInfo(std::string params) {
    std::string status = g_blur.status();
    chatMessage(0xFFFFFFFF, "[SFBlur] %s", status.c_str());
}

void CALLBACK cmdSfBlurRegion(std::string params) {
    int x = 0, y = 0, w = 0, h = 0;
    if (sscanf(params.c_str(), "%d %d %d %d", &x, &y, &w, &h) != 4) {
        chatMessage(0xFFFF0000, "[SFBlur] usage: /sfblur_region <x> <y> <w> <h> (0 0 0 0 = fullscreen)");
        return;
    }
    if (w <= 0 || h <= 0) {
        g_blur.region.left = 0;
        g_blur.region.top = 0;
        g_blur.region.right = 0;
        g_blur.region.bottom = 0;
    } else {
        g_blur.region.left = x;
        g_blur.region.top = y;
        g_blur.region.right = x + w;
        g_blur.region.bottom = y + h;
    }
    chatMessage(D3DCOLOR_XRGB(0xA0, 0xFF, 0xA0), "[SFBlur] region updated");
}

void CALLBACK cmdSfBlurParams(std::string params) {
    int downsample = 0, iterations = 0;
    float alpha = 0.0f;
    if (sscanf(params.c_str(), "%d %d %f", &downsample, &iterations, &alpha) != 3) {
        chatMessage(0xFFFF0000, "[SFBlur] usage: /sfblur_params <downsample 2-8> <iterations 1-4> <alpha 0.05-1>");
        return;
    }
    if (downsample < 2) downsample = 2;
    if (downsample > 8) downsample = 8;
    if (iterations < 1) iterations = 1;
    if (iterations > 4) iterations = 4;
    if (alpha < 0.05f) alpha = 0.05f;
    if (alpha > 1.0f) alpha = 1.0f;

    g_blur.downsample = downsample;
    g_blur.iterations = iterations;
    g_blur.alpha = alpha;
    chatMessage(D3DCOLOR_XRGB(0xA0, 0xFF, 0xA0), "[SFBlur] params updated");
}

void CALLBACK cmdSfBlurMenu(std::string params) {
    menu::Toggle();
}

bool CALLBACK presentCallback(
    CONST RECT* sourceRect,
    CONST RECT* destRect,
    HWND destWindowOverride,
    CONST RGNDATA* dirtyRegion
) {
    (void)sourceRect;
    (void)destRect;
    (void)destWindowOverride;
    (void)dirtyRegion;

    if (g_exiting || !SF) {
        return true;
    }

    auto* render = SF->getRender();
    if (!isReadable(render)) {
        return true;
    }
    if (SUCCEEDED(render->BeginRender())) {
        try {
            auto* device = render->getD3DDevice();
            if (device && isReadable(device)) {
                int width = 0, height = 0;
                screenSize(device, width, height);
                if (g_blur.enabled && width > 0 && height > 0) {
                    g_blur.render(device, width, height);
                }
                menu::Draw(render, width, height);
            }
        } catch (const std::exception& e) {
            SF->Log("[SFBlur] render exception: %s", e.what());
        } catch (...) {
            SF->Log("[SFBlur] render unknown exception");
        }
        render->EndRender();
    }
    return true;
}

bool CALLBACK resetCallback(
    IDirect3DDevice9* device,
    D3DPRESENT_PARAMETERS* parameters
) {
    if (g_exiting || !isReadable(device)) {
        return true;
    }
    menu::OnReset(device, parameters);
    g_blur.onReset();
    return true;
}

bool __stdcall wndProcCallback(
    HWND hwnd,
    UINT message,
    WPARAM wParam,
    LPARAM lParam
) {
    if (message == WM_CLOSE || message == WM_DESTROY || message == WM_ENDSESSION) {
        // Game is exiting: stop all callbacks before SAMPFUNCS tears down
        // the renderer and unloads this plugin.
        g_exiting = true;
        return true;
    }
    if (g_exiting) {
        return true;
    }
    return menu::WndProc(hwnd, message, wParam, lParam);
}

void mainloopImpl(SFSAMP* samp) {
    if (!g_commandsRegistered) {
        if (!samp->registerChatCommand("sfblur", &cmdSfBlur)) {
            SF->Log("SFBlur: failed to register /sfblur.");
            return;
        }
        if (!samp->registerChatCommand("sfblurinfo", &cmdSfBlurInfo)) {
            SF->Log("SFBlur: failed to register /sfblurinfo.");
        }
        if (!samp->registerChatCommand("sfblur_region", &cmdSfBlurRegion)) {
            SF->Log("SFBlur: failed to register /sfblur_region.");
        }
        if (!samp->registerChatCommand("sfblur_params", &cmdSfBlurParams)) {
            SF->Log("SFBlur: failed to register /sfblur_params.");
        }
        if (!samp->registerChatCommand("sfblur_menu", &cmdSfBlurMenu)) {
            SF->Log("SFBlur: failed to register /sfblur_menu.");
        }
        g_commandsRegistered = true;
        SF->Log("SFBlur plugin loaded. /sfblur - toggle, /sfblurinfo - status, Insert - menu.");
    }

    if (!g_renderRegistered) {
        auto* render = SF->getRender();
        if (!render) {
            SF->Log("SFBlur: renderer is unavailable.");
            return;
        }
        render->registerD3DCallback(D3DMETHOD_PRESENT, reinterpret_cast<void*>(&presentCallback));
        render->registerD3DCallback(D3DMETHOD_RESET, reinterpret_cast<void*>(&resetCallback));
        g_renderRegistered = true;
    }

    if (!g_wndRegistered) {
        auto* game = SF->getGame();
        if (!game) {
            SF->Log("SFBlur: game input handler is unavailable.");
            return;
        }
        game->registerWndProcCallback(SFGame::HIGH_CB_PRIORITY, &wndProcCallback);
        g_wndRegistered = true;
    }
}

void CALLBACK mainloop() {
    if (g_exiting || !SF) {
        return;
    }

    auto* samp = SF->getSAMP();
    if (!samp || !samp->IsInitialized()) {
        return;
    }

    try {
        mainloopImpl(samp);
    } catch (const std::exception& e) {
        SF->Log("[SFBlur] mainloop exception: %s", e.what());
    } catch (...) {
        SF->Log("[SFBlur] mainloop unknown exception");
    }
}

}  // namespace

bool PluginInit(HMODULE module) {
    SF = std::make_unique<SAMPFUNCS>();
    if (!SF->initPlugin(&mainloop, module)) {
        SF.reset();
        return false;
    }
    return true;
}

void PluginShutdown() {
    g_exiting = true;
    if (SF) {
        // Intentional leak at process exit: deleting SAMPFUNCS or releasing
        // D3D/ImGui resources after the host has torn down crashes.
        SF.release();
    }
}
