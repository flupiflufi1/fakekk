#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include "sf_api.h"
#include "TrueBlur.h"

extern SAMPFUNCS* SF;
extern TrueBlur g_blur;
extern volatile bool g_exiting;

bool PluginInit(HMODULE module);
void PluginShutdown();
