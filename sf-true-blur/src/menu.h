#pragma once

#include "plugin.h"

namespace menu {
bool Initialize(SFRender* render);
void Toggle();
bool IsOpen();
HWND GetGameWindow();
void WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
bool OnReset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* parameters);
void Draw(SFRender* render, int screenW, int screenH);
}
