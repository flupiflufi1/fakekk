#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <SAMPFUNCS_API.h>
#include <windows.h>
#include <memory>
#include <string>

#include "TrueBlur.h"

extern std::unique_ptr<SAMPFUNCS> SF;
extern TrueBlur g_blur;
extern volatile bool g_exiting;

bool PluginInit(HMODULE module);
void PluginShutdown();
