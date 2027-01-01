#pragma once

#include "plugin.h"

namespace menu {
bool Initialize(SFRender* render);
void Toggle();
bool IsOpen();
bool OnReset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* parameters);
void Draw(SFRender* render, int screenW, int screenH);
}
