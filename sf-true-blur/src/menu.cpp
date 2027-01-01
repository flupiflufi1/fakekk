#include "menu.h"
#include "TrueBlur.h"

#include <imgui.h>
#include <imgui_impl_dx9.h>
#include <imgui_impl_win32.h>

#include <string>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

namespace {

bool imguiInitialized = false;
bool imguiInitFailed = false;
bool resetRequested = false;
bool menuOpen = false;
HWND gameWindow = nullptr;

bool initializeImGui(SFRender* render) {
    if (imguiInitialized) {
        return true;
    }
    if (imguiInitFailed) {
        return false;
    }

    IDirect3DDevice9* device = render->getD3DDevice();
    D3DDEVICE_CREATION_PARAMETERS creationParameters = {};
    if (!device || FAILED(device->GetCreationParameters(&creationParameters))
        || !creationParameters.hFocusWindow) {
        imguiInitFailed = true;
        SF->Log("SFBlur: could not locate the Direct3D game window.");
        return false;
    }
    gameWindow = creationParameters.hFocusWindow;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    ImGui::StyleColorsDark();
    io.Fonts->AddFontFromFileTTF(
        "C:\\Windows\\Fonts\\tahoma.ttf",
        14.0f,
        nullptr,
        io.Fonts->GetGlyphRangesCyrillic());

    if (!ImGui_ImplWin32_Init(gameWindow)) {
        imguiInitFailed = true;
        ImGui::DestroyContext();
        SF->Log("SFBlur: Dear ImGui Win32 initialization failed.");
        return false;
    }
    if (!ImGui_ImplDX9_Init(device)) {
        imguiInitFailed = true;
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        SF->Log("SFBlur: Dear ImGui Direct3D9 initialization failed.");
        return false;
    }

    imguiInitialized = true;
    SF->Log("SFBlur: Dear ImGui initialized. Press Insert to open the menu.");
    return true;
}

void drawMenuContents(int screenW, int screenH) {
    ImGui::SetNextWindowSize(ImVec2(360.0f, 0.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("SF True Blur##sfblur", &menuOpen,
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Checkbox("Enabled", &g_blur.enabled);
        ImGui::SliderInt("Downsample", &g_blur.downsample, 2, 8);
        ImGui::SliderInt("Iterations", &g_blur.iterations, 1, 4);
        ImGui::SliderFloat("Alpha", &g_blur.alpha, 0.05f, 1.0f);

        ImGui::Separator();
        ImGui::Text("Blur region");

        int x = g_blur.region.left;
        int y = g_blur.region.top;
        int w = g_blur.region.right - g_blur.region.left;
        int h = g_blur.region.bottom - g_blur.region.top;
        const int maxX = screenW > 0 ? screenW : 1;
        const int maxY = screenH > 0 ? screenH : 1;

        bool regionChanged = false;
        regionChanged |= ImGui::SliderInt("X", &x, 0, maxX);
        regionChanged |= ImGui::SliderInt("Y", &y, 0, maxY);
        regionChanged |= ImGui::SliderInt("W", &w, 0, maxX);
        regionChanged |= ImGui::SliderInt("H", &h, 0, maxY);

        if (regionChanged) {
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
        }
        if (ImGui::Button("Fullscreen")) {
            g_blur.region.left = 0;
            g_blur.region.top = 0;
            g_blur.region.right = 0;
            g_blur.region.bottom = 0;
        }

        ImGui::Separator();
        ImGui::Text("Insert / Escape - close, /sfblurinfo - status");
        std::string status = g_blur.status();
        ImGui::TextWrapped("%s", status.c_str());
    }
    ImGui::End();
}

}  // namespace

namespace menu {

bool Initialize(SFRender* render) {
    return initializeImGui(render);
}

void Toggle() {
    menuOpen = !menuOpen;
    if (imguiInitialized) {
        ImGui::GetIO().MouseDrawCursor = menuOpen;
    }
}

bool IsOpen() {
    return menuOpen;
}

bool WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_KEYDOWN && wParam == VK_INSERT) {
        Toggle();
    }
    ImGui_ImplWin32_WndProcHandler(hwnd, message, wParam, lParam);
    return true;
}

bool OnReset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* parameters) {
    (void)device;
    (void)parameters;
    if (imguiInitialized) {
        ImGui_ImplDX9_InvalidateDeviceObjects();
        resetRequested = true;
    }
    return true;
}

void Draw(SFRender* render, int screenW, int screenH) {
    if (!render || !initializeImGui(render)) {
        return;
    }

    if (resetRequested) {
        resetRequested = false;
        if (!ImGui_ImplDX9_CreateDeviceObjects()) {
            SF->Log("SFBlur: failed to restore Dear ImGui Direct3D9 resources.");
            return;
        }
    }

    if (!menuOpen) {
        ImGui::GetIO().MouseDrawCursor = false;
        return;
    }

    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::GetIO().MouseDrawCursor = true;
    ImGui::NewFrame();

    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        Toggle();
    }
    if (menuOpen) {
        drawMenuContents(screenW, screenH);
    }

    ImGui::Render();
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
}

}  // namespace menu
