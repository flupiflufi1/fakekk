#include "TrueBlur.h"

#include <d3dx9.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cstring>

namespace
{
	const char kShaderSource[] =
		"sampler2D sourceSampler : register(s0);\n"
		"float4 sampleOffset : register(c0);\n"
		"float4 main(float2 uv : TEXCOORD0) : COLOR0\n"
		"{\n"
		"    float4 color = tex2D(sourceSampler, uv) * 0.2270270270;\n"
		"    color += tex2D(sourceSampler, uv + sampleOffset.xy * 1.3846153846) * 0.3162162162;\n"
		"    color += tex2D(sourceSampler, uv - sampleOffset.xy * 1.3846153846) * 0.3162162162;\n"
		"    color += tex2D(sourceSampler, uv + sampleOffset.xy * 3.2307692308) * 0.0702702703;\n"
		"    color += tex2D(sourceSampler, uv - sampleOffset.xy * 3.2307692308) * 0.0702702703;\n"
		"    return color;\n"
		"}\n";

	// Composite pass: rounded-rect SDF mask + quantized edge fade + panel alpha.
	// c0 = screenW, screenH, radius, fadeDepth
	// c1 = region left, top, right, bottom (pixels)
	// c2 = fadeSteps, fadeEdgeAlpha, alpha, reserved
	const char kCompositeShaderSource[] =
		"sampler2D sourceSampler : register(s0);\n"
		"float4 cScreen : register(c0);\n"
		"float4 cRegion : register(c1);\n"
		"float4 cFade : register(c2);\n"
		"float4 main(float2 uv : TEXCOORD0) : COLOR0\n"
		"{\n"
		"    float2 px = uv * cScreen.xy;\n"
		"    float2 center = (cRegion.xy + cRegion.zw) * 0.5;\n"
		"    float2 halfsize = (cRegion.zw - cRegion.xy) * 0.5;\n"
		"    float radius = min(cScreen.z, min(halfsize.x, halfsize.y));\n"
		"    float2 d = abs(px - center) - (halfsize - radius);\n"
		"    float outside = length(max(d, 0.0));\n"
		"    float inside = min(max(d.x, d.y), 0.0);\n"
		"    float sd = outside + inside - radius;\n"
		"    float mask = sd < 0.0 ? 1.0 : 0.0;\n"
		"    float fadeAlpha = 1.0;\n"
		"    if (cScreen.w > 0.0) {\n"
		"        float edge = clamp(-sd / cScreen.w, 0.0, 1.0);\n"
		"        float steps = max(cFade.x, 1.0);\n"
		"        edge = floor(edge * steps + 0.5) / steps;\n"
		"        fadeAlpha = cFade.y + (1.0 - cFade.y) * edge;\n"
		"    }\n"
		"    float4 color = tex2D(sourceSampler, uv);\n"
		"    color.a *= cFade.z * mask * fadeAlpha;\n"
		"    return color;\n"
		"}\n";

	struct BlurVertex
	{
		float x, y, z, rhw;
		D3DCOLOR color;
		float u, v;
	};

	const DWORD kBlurFVF = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;

	typedef HRESULT(WINAPI* tD3DXCompileShader)(
		LPCSTR pSrcData, UINT SrcDataLen, const D3DXMACRO* pDefines,
		LPD3DXINCLUDE pInclude, LPCSTR pFunctionName, LPCSTR pProfile, DWORD Flags,
		ID3DXBuffer** ppShader, ID3DXBuffer** ppErrorMsgs, ID3DXConstantTable** ppConstantTable);

	typedef HRESULT(WINAPI* tD3DCompile)(
		LPCVOID pSrcData, SIZE_T SrcDataSize, LPCSTR pSourceName,
		const D3D_SHADER_MACRO* pDefines, LPD3DINCLUDE pInclude, LPCSTR pEntrypoint,
		LPCSTR pTarget, UINT Flags1, UINT Flags2, ID3DBlob** ppCode, ID3DBlob** ppErrorMsgs);

	void drawQuad(IDirect3DDevice9* device, float x1, float y1, float x2, float y2,
		float u1, float v1, float u2, float v2, D3DCOLOR color)
	{
		BlurVertex v[4];
		const float xs[4] = { x1, x2, x1, x2 };
		const float ys[4] = { y1, y1, y2, y2 };
		const float us[4] = { u1, u2, u1, u2 };
		const float vs[4] = { v1, v1, v2, v2 };

		for (int i = 0; i < 4; ++i)
		{
			v[i].x = xs[i] - 0.5f;
			v[i].y = ys[i] - 0.5f;
			v[i].z = 0.0f;
			v[i].rhw = 1.0f;
			v[i].color = color;
			v[i].u = us[i];
			v[i].v = vs[i];
		}

		device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(BlurVertex));
	}

	int clampInt(int v, int lo, int hi)
	{
		return v < lo ? lo : (v > hi ? hi : v);
	}

	float clampFloat(float v, float lo, float hi)
	{
		return v < lo ? lo : (v > hi ? hi : v);
	}
}

TrueBlur::TrueBlur()
	: enabled(false), downsample(4), iterations(2), alpha(0.85f), blurPixels(4.0f),
	  radius(8), fadeDepth(16.0f), fadeSteps(4), fadeEdgeAlpha(0.25f), glassEnabled(true)
{
	tint[0] = 0.15f;
	tint[1] = 0.18f;
	tint[2] = 0.28f;
	tint[3] = 0.40f;
	region.left = region.top = region.right = region.bottom = 0;

	m_device = nullptr;
	m_textureA = m_textureB = nullptr;
	m_surfaceA = m_surfaceB = nullptr;
	m_shader = nullptr;
	m_compositeShader = nullptr;
	m_stateBlock = nullptr;
	m_screenW = m_screenH = 0;
	m_blurW = m_blurH = 0;
	m_downsampleUsed = 0;
	m_initialized = false;
	m_lastError[0] = '\0';

	m_d3dxLib = nullptr;
	m_d3dcompilerLib = nullptr;
	m_d3dxCompileShader = nullptr;
	m_d3dCompile = nullptr;
}

TrueBlur::~TrueBlur()
{
    // No COM calls here: at process exit the D3D device may already be gone,
    // releasing interfaces then crashes. Resources are released in onReset()
    // while the device is alive; at exit the OS reclaims everything.
}

void TrueBlur::releaseResources()
{
	if (m_stateBlock) { m_stateBlock->Release(); m_stateBlock = nullptr; }
	if (m_compositeShader) { m_compositeShader->Release(); m_compositeShader = nullptr; }
	if (m_shader) { m_shader->Release(); m_shader = nullptr; }
	if (m_surfaceA) { m_surfaceA->Release(); m_surfaceA = nullptr; }
	if (m_surfaceB) { m_surfaceB->Release(); m_surfaceB = nullptr; }
	if (m_textureA) { m_textureA->Release(); m_textureA = nullptr; }
	if (m_textureB) { m_textureB->Release(); m_textureB = nullptr; }

	m_device = nullptr;
	m_initialized = false;
	m_screenW = m_screenH = 0;
	m_blurW = m_blurH = 0;
}

void TrueBlur::onReset()
{
	releaseResources();
}

void TrueBlur::shutdown()
{
	releaseResources();

	if (m_d3dxLib) { FreeLibrary(m_d3dxLib); m_d3dxLib = nullptr; }
	if (m_d3dcompilerLib) { FreeLibrary(m_d3dcompilerLib); m_d3dcompilerLib = nullptr; }
	m_d3dxCompileShader = nullptr;
	m_d3dCompile = nullptr;
}

std::string TrueBlur::status() const
{
	char buf[768];
	snprintf(buf, sizeof(buf),
		"enabled=%s initialized=%s downsample=%d iterations=%d alpha=%.2f blur=%.1f "
		"radius=%d fade=%.0f steps=%d edge=%.2f glass=%s region=%d,%d %dx%d error=%s",
		enabled ? "true" : "false",
		m_initialized ? "true" : "false",
		downsample, iterations, (double)alpha, (double)blurPixels,
		radius, (double)fadeDepth, fadeSteps, (double)fadeEdgeAlpha,
		glassEnabled ? "true" : "false",
		region.left, region.top, region.right - region.left, region.bottom - region.top,
		m_lastError[0] ? m_lastError : "none");
	return std::string(buf);
}

bool TrueBlur::loadCompiler()
{
	if (m_d3dxCompileShader || m_d3dCompile) return true;

	static const char* kD3DXNames[] = {
		"d3dx9_43.dll", "d3dx9_42.dll", "d3dx9_41.dll", "d3dx9_40.dll",
		"d3dx9_39.dll", "d3dx9_38.dll", "d3dx9_37.dll", "d3dx9_36.dll"
	};

	for (size_t i = 0; i < sizeof(kD3DXNames) / sizeof(kD3DXNames[0]); ++i)
	{
		HMODULE lib = LoadLibraryA(kD3DXNames[i]);
		if (!lib) continue;

		void* fn = (void*)GetProcAddress(lib, "D3DXCompileShader");
		if (fn)
		{
			m_d3dxLib = lib;
			m_d3dxCompileShader = fn;
			return true;
		}
		FreeLibrary(lib);
	}

	static const char* kCompilerNames[] = {
		"d3dcompiler_47.dll", "d3dcompiler_46.dll", "d3dcompiler_43.dll"
	};

	for (size_t i = 0; i < sizeof(kCompilerNames) / sizeof(kCompilerNames[0]); ++i)
	{
		HMODULE lib = LoadLibraryA(kCompilerNames[i]);
		if (!lib) continue;

		void* fn = (void*)GetProcAddress(lib, "D3DCompile");
		if (fn)
		{
			m_d3dcompilerLib = lib;
			m_d3dCompile = fn;
			return true;
		}
		FreeLibrary(lib);
	}

	snprintf(m_lastError, sizeof(m_lastError), "%s", "DirectX shader compiler was not found");
	return false;
}

bool TrueBlur::compileShaderFromSource(IDirect3DDevice9* device, const char* source,
	const char* sourceName, IDirect3DPixelShader9** outShader)
{
	if (!loadCompiler()) return false;

	HRESULT hr = E_FAIL;
	IDirect3DPixelShader9* shader = nullptr;

	if (m_d3dxCompileShader)
	{
		ID3DXBuffer* code = nullptr;
		ID3DXBuffer* errors = nullptr;
		ID3DXConstantTable* constants = nullptr;

		hr = ((tD3DXCompileShader)m_d3dxCompileShader)(
			source, (UINT)strlen(source), nullptr, nullptr,
			"main", "ps_2_0", 0, &code, &errors, &constants);

		if (constants) constants->Release();
		if (errors) errors->Release();

		if (SUCCEEDED(hr) && code)
			hr = device->CreatePixelShader((const DWORD*)code->GetBufferPointer(), &shader);
		if (code) code->Release();
	}
	else
	{
		ID3DBlob* code = nullptr;
		ID3DBlob* errors = nullptr;

		hr = ((tD3DCompile)m_d3dCompile)(
			source, strlen(source), sourceName, nullptr, nullptr,
			"main", "ps_2_0", 0, 0, &code, &errors);

		if (errors) errors->Release();

		if (SUCCEEDED(hr) && code)
			hr = device->CreatePixelShader((const DWORD*)code->GetBufferPointer(), &shader);
		if (code) code->Release();
	}

	if (FAILED(hr) || !shader)
	{
		if (shader) shader->Release();
		snprintf(m_lastError, sizeof(m_lastError), "%s", "Pixel shader compilation failed");
		return false;
	}

	*outShader = shader;
	return true;
}

bool TrueBlur::compileShader(IDirect3DDevice9* device)
{
	if (m_shader) return true;
	return compileShaderFromSource(device, kShaderSource, "SFTrueBlur", &m_shader);
}

bool TrueBlur::compileCompositeShader(IDirect3DDevice9* device)
{
	if (m_compositeShader) return true;
	return compileShaderFromSource(device, kCompositeShaderSource, "SFTrueBlurComposite", &m_compositeShader);
}

bool TrueBlur::createTexture(IDirect3DDevice9* device, int w, int h,
	IDirect3DTexture9** outTexture, IDirect3DSurface9** outSurface)
{
	IDirect3DTexture9* texture = nullptr;
	HRESULT hr = device->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET,
		D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &texture, nullptr);
	if (FAILED(hr) || !texture) return false;

	IDirect3DSurface9* surface = nullptr;
	hr = texture->GetSurfaceLevel(0, &surface);
	if (FAILED(hr) || !surface)
	{
		texture->Release();
		return false;
	}

	*outTexture = texture;
	*outSurface = surface;
	return true;
}

bool TrueBlur::ensureResources(IDirect3DDevice9* device, int screenW, int screenH)
{
	int divisor = clampInt(downsample, 2, 8);
	int blurW = screenW / divisor;
	int blurH = screenH / divisor;
	if (blurW < 64) blurW = 64;
	if (blurH < 64) blurH = 64;

	if (m_initialized && m_device == device && m_screenW == screenW && m_screenH == screenH &&
		m_downsampleUsed == divisor && m_textureA && m_textureB &&
		m_surfaceA && m_surfaceB && m_shader && m_compositeShader && m_stateBlock)
	{
		return true;
	}

	releaseResources();
	m_device = device;
	m_screenW = screenW;
	m_screenH = screenH;
	m_blurW = blurW;
	m_blurH = blurH;
	m_downsampleUsed = divisor;

	if (!compileShader(device)) return false;
	if (!compileCompositeShader(device)) return false;

	if (!createTexture(device, blurW, blurH, &m_textureA, &m_surfaceA) ||
		!createTexture(device, blurW, blurH, &m_textureB, &m_surfaceB))
	{
		snprintf(m_lastError, sizeof(m_lastError), "%s", "Could not create DirectX blur render targets");
		releaseResources();
		return false;
	}

	if (FAILED(device->CreateStateBlock(D3DSBT_ALL, &m_stateBlock)) || !m_stateBlock)
	{
		snprintf(m_lastError, sizeof(m_lastError), "%s", "CreateStateBlock failed");
		releaseResources();
		return false;
	}

	m_initialized = true;
	m_lastError[0] = '\0';
	return true;
}

bool TrueBlur::blurPass(IDirect3DTexture9* src, IDirect3DSurface9* dest, float offX, float offY)
{
	HRESULT hr = m_device->SetRenderTarget(0, dest);
	if (FAILED(hr)) return false;

	D3DVIEWPORT9 vp;
	vp.X = 0;
	vp.Y = 0;
	vp.Width = (DWORD)m_blurW;
	vp.Height = (DWORD)m_blurH;
	vp.MinZ = 0.0f;
	vp.MaxZ = 1.0f;
	m_device->SetViewport(&vp);

	m_device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
	m_device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	m_device->SetTexture(0, src);
	m_device->SetPixelShader(m_shader);

	float constants[4] = { offX, offY, 0.0f, 0.0f };
	m_device->SetPixelShaderConstantF(0, constants, 1);

	drawQuad(m_device, 0.0f, 0.0f, (float)m_blurW, (float)m_blurH,
		0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFF);
	return true;
}

void TrueBlur::drawComposite(IDirect3DDevice9* device, const RECT& rc, int screenW, int screenH)
{
	device->SetPixelShader(m_compositeShader);
	device->SetTexture(0, m_textureA);
	device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);

	float constants[12] = {
		(float)screenW, (float)screenH, (float)radius, fadeDepth,
		(float)rc.left, (float)rc.top, (float)rc.right, (float)rc.bottom,
		(float)fadeSteps, fadeEdgeAlpha, alpha, 0.0f
	};
	device->SetPixelShaderConstantF(0, constants, 3);

	device->SetFVF(kBlurFVF);
	device->SetVertexShader(nullptr);
	drawQuad(device, 0.0f, 0.0f, (float)screenW, (float)screenH,
		0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFF);
}

bool TrueBlur::render(IDirect3DDevice9* device, int screenW, int screenH)
{
	if (!enabled || !device || screenW <= 0 || screenH <= 0) return true;

	RECT rc = region;
	if (rc.right <= rc.left || rc.bottom <= rc.top)
	{
		rc.left = 0;
		rc.top = 0;
		rc.right = screenW;
		rc.bottom = screenH;
	}
	if (rc.left < 0) rc.left = 0;
	if (rc.top < 0) rc.top = 0;
	if (rc.right > screenW) rc.right = screenW;
	if (rc.bottom > screenH) rc.bottom = screenH;
	if (rc.right <= rc.left || rc.bottom <= rc.top) return true;

	if (!ensureResources(device, screenW, screenH)) return false;

	m_stateBlock->Capture();

	IDirect3DSurface9* backbuffer = nullptr;
	IDirect3DSurface9* depth = nullptr;
	D3DVIEWPORT9 oldViewport;

	device->GetRenderTarget(0, &backbuffer);
	device->GetDepthStencilSurface(&depth);
	device->GetViewport(&oldViewport);
	device->SetDepthStencilSurface(nullptr);

	bool ok = false;
	do
	{
		if (!backbuffer) break;

		HRESULT hr = device->StretchRect(backbuffer, nullptr, m_surfaceA, nullptr, D3DTEXF_LINEAR);
		if (FAILED(hr)) break;

		device->SetRenderState(D3DRS_ZENABLE, FALSE);
		device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
		device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
		device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
		device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		device->SetFVF(kBlurFVF);
		device->SetVertexShader(nullptr);

		float blurScale = clampFloat(blurPixels, 2.0f, 8.0f) / 4.0f;
		int iters = clampInt(iterations, 1, 4);
		for (int i = 0; i < iters; ++i)
		{
			if (!blurPass(m_textureA, m_surfaceB, 1.0f / (float)m_blurW * blurScale, 0.0f)) break;
			if (!blurPass(m_textureB, m_surfaceA, 0.0f, 1.0f / (float)m_blurH * blurScale)) break;
		}

		device->SetRenderTarget(0, backbuffer);
		device->SetDepthStencilSurface(depth);
		device->SetViewport(&oldViewport);

		device->SetRenderState(D3DRS_ZENABLE, FALSE);
		device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
		device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
		device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
		device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
		device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);

		drawComposite(device, rc, screenW, screenH);
		ok = true;
	} while (false);

	device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
	device->SetTexture(0, nullptr);
	m_stateBlock->Apply();

	if (depth) depth->Release();
	if (backbuffer) backbuffer->Release();

	if (!ok)
	{
		snprintf(m_lastError, sizeof(m_lastError), "%s", "DirectX blur render pass failed");
		releaseResources();
	}
	return ok;
}
