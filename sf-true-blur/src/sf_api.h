#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <d3d9.h>

// Минимальные объявления SAMPFUNCS API под GCC.
// Реальные функции вызываются шимами из sf_shim.cpp через GetProcAddress
// по MSVC-экспортам SAMPFUNCS.asi, поэтому здесь только декларации
// с C-строками. libstdc++ и std::string не используются.

typedef void (__stdcall *CommandProc)(const char* params);

enum eDirect3DDeviceMethods
{
	D3DMETHOD_RESET = 16,
	D3DMETHOD_PRESENT = 17
};

class SFSAMP;
class SFRender;
struct stChatInfo;

class SAMPFUNCS
{
	// Запас под поля реального объекта: initPlugin может записывать в this.
	void* m_storage[16];

public:
	bool initPlugin(void (__stdcall* PluginThread)(void), HMODULE hModule);
	void Log(const char* pText, ...);
	SFSAMP* getSAMP();
	SFRender* getRender();
};

class SFRender
{
public:
	HRESULT BeginRender();
	HRESULT EndRender();
	IDirect3DDevice9* getD3DDevice();
	void registerD3DCallback(eDirect3DDeviceMethods eMethod, void* pFunc);
};

struct stChatInfo
{
	void AddChatMessage(D3DCOLOR Color, const char* Text, ...);
};

class SFSAMP
{
public:
	bool IsInitialized();
	stChatInfo* getChat();
	bool registerChatCommand(const char* command, CommandProc callback);
};
