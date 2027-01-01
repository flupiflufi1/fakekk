#pragma once

#include <windows.h>
#include <d3d9.h>
#include <string>

class TrueBlur
{
public:
	TrueBlur();
	~TrueBlur();

	bool render(IDirect3DDevice9* device, int screenW, int screenH);
	void onReset();
	void shutdown();

	std::string status() const;

	bool enabled;
	int downsample;
	int iterations;
	float alpha;
	float blurPixels;
	int radius;
	float fadeDepth;
	int fadeSteps;
	float fadeEdgeAlpha;
	float tint[4];
	bool glassEnabled;
	RECT region;

private:
	bool ensureResources(IDirect3DDevice9* device, int screenW, int screenH);
	bool loadCompiler();
	bool compileShaderFromSource(IDirect3DDevice9* device, const char* source,
		const char* sourceName, IDirect3DPixelShader9** outShader);
	bool compileShader(IDirect3DDevice9* device);
	bool compileCompositeShader(IDirect3DDevice9* device);
	bool createTexture(IDirect3DDevice9* device, int w, int h,
		IDirect3DTexture9** outTexture, IDirect3DSurface9** outSurface);
	void releaseResources();
	bool blurPass(IDirect3DTexture9* src, IDirect3DSurface9* dest, float offX, float offY);
	void drawComposite(IDirect3DDevice9* device, const RECT& rc, int screenW, int screenH);

	IDirect3DDevice9* m_device;
	IDirect3DTexture9* m_textureA;
	IDirect3DTexture9* m_textureB;
	IDirect3DSurface9* m_surfaceA;
	IDirect3DSurface9* m_surfaceB;
	IDirect3DPixelShader9* m_shader;
	IDirect3DPixelShader9* m_compositeShader;
	IDirect3DStateBlock9* m_stateBlock;
	int m_screenW;
	int m_screenH;
	int m_blurW;
	int m_blurH;
	int m_downsampleUsed;
	bool m_initialized;
	std::string m_lastError;

	HMODULE m_d3dxLib;
	HMODULE m_d3dcompilerLib;
	void* m_d3dxCompileShader;
	void* m_d3dCompile;
};
