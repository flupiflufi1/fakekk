#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <SAMPFUNCS_API.h>
#include <windows.h>
#include <memory>
#include <string>

extern std::unique_ptr<SAMPFUNCS> SF;

bool PluginInit(HMODULE module);
