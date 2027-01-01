#include "menu.h"
#include "TrueBlur.h"

#include <imgui.h>
#include <imgui_impl_dx9.h>
#include <imgui_impl_win32.h>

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
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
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

bool keyDown(int vk) {
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

// Polls input directly instead of hooking the window procedure, so the game
// never sees this plugin and keeps receiving keyboard and mouse input.
void pollInput() {
    ImGuiIO& io = ImGui::GetIO();

    static bool prevInsert = false;
    const bool insertDown = keyDown(VK_INSERT);
    if (insertDown && !prevInsert) {
        menu::Toggle();
    }
    prevInsert = insertDown;

    io.AddMouseButtonEvent(0, keyDown(VK_LBUTTON));
    io.AddMouseButtonEvent(1, keyDown(VK_RBUTTON));
    io.AddMouseButtonEvent(2, keyDown(VK_MBUTTON));

    io.AddKeyEvent(ImGuiKey_Tab, keyDown(VK_TAB));
    io.AddKeyEvent(ImGuiKey_LeftArrow, keyDown(VK_LEFT));
    io.AddKeyEvent(ImGuiKey_RightArrow, keyDown(VK_RIGHT));
    io.AddKeyEvent(ImGuiKey_UpArrow, keyDown(VK_UP));
    io.AddKeyEvent(ImGuiKey_DownArrow, keyDown(VK_DOWN));
    io.AddKeyEvent(ImGuiKey_Enter, keyDown(VK_RETURN));
    io.AddKeyEvent(ImGuiKey_Space, keyDown(VK_SPACE));
    io.AddKeyEvent(ImGuiKey_Escape, keyDown(VK_ESCAPE));
}

void drawGlassOverlay(int screenW, int screenH) {
    RECT rc = g_blur.region;
    if (rc.right <= rc.left || rc.bottom <= rc.top) {
        rc.left = 0;
        rc.top = 0;
        rc.right = screenW;
        rc.bottom = screenH;
    }

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (!draw) {
        return;
    }

    const ImVec2 p1((float)rc.left, (float)rc.top);
    const ImVec2 p2((float)rc.right, (float)rc.bottom);
    const float radius = (float)g_blur.radius;

    const ImVec4 tint(g_blur.tint[0], g_blur.tint[1], g_blur.tint[2], g_blur.tint[3]);
    draw->AddRectFilled(p1, p2, ImGui::ColorConvertFloat4ToU32(tint), radius);
    draw->AddRect(p1, p2, IM_COL32(190, 198, 222, 140), radius, 0, 1.5f);
    draw->AddText(ImVec2(p1.x + 8.0f, p1.y + 6.0f), IM_COL32(217, 224, 242, 180), "GLASS");
}

void drawMenuContents(int screenW, int screenH) {
    ImGui::SetNextWindowSize(ImVec2(360.0f, 0.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("SF True Blur##sfblur", &menuOpen,
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Checkbox("Enabled", &g_blur.enabled);
        ImGui::Checkbox("Glass overlay", &g_blur.glassEnabled);
        ImGui::SliderInt("Downsample", &g_blur.downsample, 2, 8);
        ImGui::SliderInt("Iterations", &g_blur.iterations, 1, 4);
        ImGui::SliderFloat("Alpha", &g_blur.alpha, 0.05f, 1.0f);
        ImGui::SliderFloat("Blur pixels", &g_blur.blurPixels, 2.0f, 8.0f);

        ImGui::Separator();
        ImGui::Text("Glass panel");
        ImGui::SliderInt("Radius", &g_blur.radius, 0, 24);
        ImGui::SliderFloat("Depth (px)", &g_blur.fadeDepth, 0.0f, 32.0f);
        ImGui::SliderInt("Fade steps", &g_blur.fadeSteps, 3, 8);
        ImGui::SliderFloat("Edge alpha", &g_blur.fadeEdgeAlpha, 0.04f, 0.60f);
        ImGui::ColorEdit4("Glass color", g_blur.tint);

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
        char status[768];
        g_blur.status(status, (int)sizeof(status));
        ImGui::TextWrapped("%s", status);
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

    if (gameWindow && !IsWindow(gameWindow)) {
        g_exiting = true;
        return;
    }

    if (resetRequested) {
        resetRequested = false;
        if (!ImGui_ImplDX9_CreateDeviceObjects()) {
            SF->Log("SFBlur: failed to restore Dear ImGui Direct3D9 resources.");
            return;
        }
    }

    pollInput();

    if (!menuOpen && !g_blur.glassEnabled) {
        return;
    }

    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::GetIO().MouseDrawCursor = menuOpen;
    ImGui::NewFrame();

    if (menuOpen && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        Toggle();
    }

    if (g_blur.glassEnabled) {
        drawGlassOverlay(screenW, screenH);
    }
    if (menuOpen) {
        drawMenuContents(screenW, screenH);
    }

    ImGui::Render();
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
}

}  // namespace menu
