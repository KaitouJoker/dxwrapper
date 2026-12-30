/**
* Copyright (C) 2025 Elisha Riedlinger
*
* This software is  provided 'as-is', without any express  or implied  warranty. In no event will the
* authors be held liable for any damages arising from the use of this software.
* Permission  is granted  to anyone  to use  this software  for  any  purpose,  including  commercial
* applications, and to alter it and redistribute it freely, subject to the following restrictions:
*
*   1. The origin of this software must not be misrepresented; you must not claim that you  wrote the
*      original  software. If you use this  software  in a product, an  acknowledgment in the product
*      documentation would be appreciated but is not required.
*   2. Altered source versions must  be plainly  marked as such, and  must not be  misrepresented  as
*      being the original software.
*   3. This notice may not be removed or altered from any source distribution.
*/

#define WIN32_LEAN_AND_MEAN
#include "d3dx9.h"
#include <string>
#include <type_traits>
#include "External\MemoryModule\MemoryModule.h"
#include "ComPtr.h"
#include "IClassFactory\IClassFactory.h"
#include "Utils\Utils.h"
#include "Logging\Logging.h"

#define D3DX_LOAD_FUNCT(procName) \
	{ \
		PFN_ ## procName loaded = reinterpret_cast<PFN_ ## procName>(GetProcAddress(dll, #procName)); \
		if (!loaded) Logging::Log() << __FUNCTION__ << " Error: failed to find d3dx9 '" << #procName << "' function!"; \
		InterlockedExchangePointer(reinterpret_cast<PVOID*>(&procName), reinterpret_cast<PVOID>(loaded)); \
	}

namespace
{
	INIT_ONCE g_D3dx9InitOnce = INIT_ONCE_STATIC_INIT;
	INIT_ONCE g_D3dCompileInitOnce = INIT_ONCE_STATIC_INIT;

	void EnsureD3dx9Module();
	void EnsureD3dCompileModule();

	template <typename FnPtr, typename Enable = void>
	struct LazyD3dxThunk;

	template <typename Ret, typename... Args>
	struct LazyD3dxThunk<Ret(WINAPI*)(Args...)>
	{
		using FnPtr = Ret(WINAPI*)(Args...);
		template <FnPtr* Target, void(*Loader)()>
		static Ret WINAPI Call(Args... args)
		{
			Loader();
			FnPtr real = static_cast<FnPtr>(InterlockedCompareExchangePointer(reinterpret_cast<PVOID*>(Target), nullptr, nullptr));
			if (real && real != &Call<Target, Loader>)
			{
				return real(args...);
			}
			if constexpr (std::is_same_v<Ret, HRESULT>)
			{
				return E_FAIL;
			}
			else if constexpr (std::is_pointer_v<Ret>)
			{
				return nullptr;
			}
			else
			{
				return Ret{};
			}
		}
	};
}

#define D3DX_DEFINE_MODULE_FUNCT(procName) \
	PFN_ ## procName procName = &LazyD3dxThunk<PFN_ ## procName>::Call<&procName, EnsureD3dx9Module>;

#define D3DX_DEFINE_COMPILE_FUNCT(procName) \
	PFN_ ## procName procName = &LazyD3dxThunk<PFN_ ## procName>::Call<&procName, EnsureD3dCompileModule>;

VISIT_D3DX_MODULE_FUNCT(D3DX_DEFINE_MODULE_FUNCT);
VISIT_D3DX_COMPILE_FUNCT(D3DX_DEFINE_COMPILE_FUNCT);

typedef HRESULT(WINAPI* PFN_D3DXLoadSurfaceFromMemory)(LPDIRECT3DSURFACE9 pDestSurface, const PALETTEENTRY* pDestPalette, const RECT* pDestRect, LPCVOID pSrcMemory, D3DFORMAT SrcFormat, UINT SrcPitch, const PALETTEENTRY* pSrcPalette, const RECT* pSrcRect, DWORD Filter, D3DCOLOR ColorKey);
typedef HRESULT(WINAPI* PFN_D3DXLoadSurfaceFromSurface)(LPDIRECT3DSURFACE9 pDestSurface, const PALETTEENTRY* pDestPalette, const RECT* pDestRect, LPDIRECT3DSURFACE9 pSrcSurface, const PALETTEENTRY* pSrcPalette, const RECT* pSrcRect, DWORD Filter, D3DCOLOR ColorKey);

HMODULE d3dx9Module = nullptr;
HMODULE d3dCompileModule = nullptr;

PFN_D3DXLoadSurfaceFromMemory p_D3DXLoadSurfaceFromMemory = nullptr;
PFN_D3DXLoadSurfaceFromSurface p_D3DXLoadSurfaceFromSurface = nullptr;

FARPROC f_D3DXAssembleShader = (FARPROC)*D3DXAssembleShader;
FARPROC f_D3DXDisassembleShader = (FARPROC)*D3DXDisassembleShader;
FARPROC f_D3DXLoadSurfaceFromSurface = (FARPROC)*D3DXLoadSurfaceFromSurface;

static BOOL CALLBACK InitD3dx9OnceCallback(PINIT_ONCE, PVOID, PVOID*)
{
	Logging::Log() << "Loading d3dx9_43.dll";

	HMODULE dll = LoadLibraryA("d3dx9_43.dll");
	d3dx9Module = dll;
	if (dll)
	{
		p_D3DXLoadSurfaceFromMemory = reinterpret_cast<PFN_D3DXLoadSurfaceFromMemory>(GetProcAddress(dll, "D3DXLoadSurfaceFromMemory"));
		if (!p_D3DXLoadSurfaceFromMemory)
		{
			Logging::Log() << __FUNCTION__ << " Error: failed to find d3dx9 'D3DXLoadSurfaceFromMemory' function!";
		}

		p_D3DXLoadSurfaceFromSurface = reinterpret_cast<PFN_D3DXLoadSurfaceFromSurface>(GetProcAddress(dll, "D3DXLoadSurfaceFromSurface"));
		if (!p_D3DXLoadSurfaceFromSurface)
		{
			Logging::Log() << __FUNCTION__ << " Error: failed to find d3dx9 'D3DXLoadSurfaceFromSurface' function!";
		}

		VISIT_D3DX_MODULE_FUNCT(D3DX_LOAD_FUNCT);
	}
	else
	{
		Logging::Log() << __FUNCTION__ << " Error: failed to load d3dx9 module!";
	}

	return TRUE;
}

static BOOL CALLBACK InitD3dCompileOnceCallback(PINIT_ONCE, PVOID, PVOID*)
{
	Logging::Log() << "Loading d3dcompiler library";

	HMODULE dll = LoadLibraryA("d3dcompiler_47.dll");
	if (!dll)
	{
		dll = LoadLibraryA("d3dcompiler_43.dll");
	}
	d3dCompileModule = dll;
	if (dll)
	{
		VISIT_D3DX_COMPILE_FUNCT(D3DX_LOAD_FUNCT);
	}
	else
	{
		Logging::Log() << __FUNCTION__ << " Error: failed to load d3dx9 compile module!";
	}

	return TRUE;
}

namespace
{
	void EnsureD3dx9Module()
	{
		InitOnceExecuteOnce(&g_D3dx9InitOnce, InitD3dx9OnceCallback, nullptr, nullptr);
	}

	void EnsureD3dCompileModule()
	{
		InitOnceExecuteOnce(&g_D3dCompileInitOnce, InitD3dCompileOnceCallback, nullptr, nullptr);
	}
}

void LoadD3dx9()
{
	// Deferred: d3dx9_43.dll and d3dcompiler_47.dll are lazy-loaded via InitOnceExecuteOnce
	// on first actual use so DLL_PROCESS_ATTACH does not perform synchronous disk loads under loader lock.
}

static void MarkSurfaceAsDirty(LPDIRECT3DSURFACE9 pDestSurface, const RECT* pDestRect)
{
	if (!pDestSurface)
	{
		return;
	}

	// Add dirty rect if surface is a 2D texture
	{
		ComPtr<IDirect3DTexture9> pDestTexture;
		if (SUCCEEDED(pDestSurface->GetContainer(IID_IDirect3DTexture9, (void**)pDestTexture.GetAddressOf())))
		{
			pDestTexture->AddDirtyRect(pDestRect);
			return;
		}
	}

	// Add dirty rect if surface is a cube texture
	{
		ComPtr<IDirect3DCubeTexture9> pDestTexture;
		if (FAILED(pDestSurface->GetContainer(IID_IDirect3DCubeTexture9, (void**)pDestTexture.GetAddressOf())))
		{
			return;
		}

		// Get the canonical IUnknown for the destination surface.
		ComPtr<IUnknown> pDestUnknown;
		if (FAILED(pDestSurface->QueryInterface(IID_IUnknown, (void**)pDestUnknown.GetAddressOf())))
		{
			return;
		}

		// Find the cube face containing the surface (level 0 only).
		for (UINT Face = 0; Face < 6; Face++)
		{
			ComPtr<IDirect3DSurface9> pFaceSurface;
			if (FAILED(pDestTexture->GetCubeMapSurface((D3DCUBEMAP_FACES)Face, 0, pFaceSurface.GetAddressOf())))
			{
				continue;
			}

			ComPtr<IUnknown> pFaceUnknown;
			if (FAILED(pFaceSurface->QueryInterface(IID_IUnknown, (void**)pFaceUnknown.GetAddressOf())))
			{
				continue;
			}

			if (pDestUnknown.Get() == pFaceUnknown.Get())
			{
				pDestTexture->AddDirtyRect((D3DCUBEMAP_FACES)Face, pDestRect);
				return;
			}
		}
	}
}

HRESULT WINAPI D3DXLoadSurfaceFromMemory(LPDIRECT3DSURFACE9 pDestSurface, const PALETTEENTRY* pDestPalette, const RECT* pDestRect, LPCVOID pSrcMemory, D3DFORMAT SrcFormat, UINT SrcPitch, const PALETTEENTRY* pSrcPalette, const RECT* pSrcRect, DWORD Filter, D3DCOLOR ColorKey)
{
	Logging::LogDebug() << __FUNCTION__;

	if (!pDestSurface)
	{
		return D3DERR_INVALIDCALL;
	}

	// Get real d3d9 surface (no need to Release)
	LPDIRECT3DSURFACE9 pDestRealSurface = nullptr;
	if (SUCCEEDED(pDestSurface->QueryInterface(IID_GetRealInterface, (void**)&pDestRealSurface)))
	{
		pDestSurface = pDestRealSurface;
	}

	EnsureD3dx9Module();
	if (!p_D3DXLoadSurfaceFromMemory)
	{
		return E_FAIL;
	}

	HRESULT hr = p_D3DXLoadSurfaceFromMemory(pDestSurface, pDestPalette, pDestRect, pSrcMemory, SrcFormat, SrcPitch, pSrcPalette, pSrcRect, Filter, ColorKey);

	if (FAILED(hr))
	{
		Logging::Log() << __FUNCTION__ << " Error: Failed to Copy surface from memory!";
		return hr;
	}

	MarkSurfaceAsDirty(pDestSurface, pDestRect);

	return D3D_OK;
}

HRESULT WINAPI D3DXLoadSurfaceFromSurface(LPDIRECT3DSURFACE9 pDestSurface, const PALETTEENTRY* pDestPalette, const RECT* pDestRect, LPDIRECT3DSURFACE9 pSrcSurface, const PALETTEENTRY* pSrcPalette, const RECT* pSrcRect, DWORD Filter, D3DCOLOR ColorKey)
{
	Logging::LogDebug() << __FUNCTION__;

	if (!pDestSurface || !pSrcSurface)
	{
		return D3DERR_INVALIDCALL;
	}

	// Get real d3d9 surface (no need to Release)
	LPDIRECT3DSURFACE9 pDestRealSurface = nullptr;
	if (SUCCEEDED(pDestSurface->QueryInterface(IID_GetRealInterface, (void**)&pDestRealSurface)))
	{
		pDestSurface = pDestRealSurface;
	}

	LPDIRECT3DSURFACE9 pSrcRealSurface = nullptr;
	if (SUCCEEDED(pSrcSurface->QueryInterface(IID_GetRealInterface, (void**)&pSrcRealSurface)))
	{
		pSrcSurface = pSrcRealSurface;
	}

	EnsureD3dx9Module();
	if (!p_D3DXLoadSurfaceFromSurface)
	{
		return E_FAIL;
	}

	HRESULT hr = p_D3DXLoadSurfaceFromSurface(pDestSurface, pDestPalette, pDestRect, pSrcSurface, pSrcPalette, pSrcRect, Filter, ColorKey);

	if (FAILED(hr))
	{
		Logging::Log() << __FUNCTION__ << " Error: Failed to Copy surface!";
		return hr;
	}

	MarkSurfaceAsDirty(pDestSurface, pDestRect);

	return D3D_OK;
}

HRESULT WINAPI D3DXAssembleShader(LPCSTR pSrcData, UINT SrcDataLen, const D3DXMACRO* pDefines, LPD3DXINCLUDE pInclude, DWORD Flags, LPD3DXBUFFER* ppShader, LPD3DXBUFFER* ppErrorMsgs)
{
	Logging::LogDebug() << __FUNCTION__;

	return D3DAssemble(pSrcData, SrcDataLen, nullptr, pDefines, (ID3DInclude*)pInclude, Flags, ppShader, ppErrorMsgs);
}

HRESULT WINAPI D3DXDisassembleShader(const DWORD* pShader, BOOL EnableColorCode, LPCSTR pComments, LPD3DXBUFFER* ppDisassembly)
{
	Logging::LogDebug() << __FUNCTION__;

	if (!pShader)
	{
		return D3DERR_INVALIDCALL;
	}

	// Get ASM flags
	UINT Flags = (EnableColorCode) ? D3D_DISASM_ENABLE_COLOR_CODE : 0;

	// Get shader size
	SIZE_T SrcDataSize = 0;
	if (((byte*)pShader)[0] <= 0x04 &&	// Minor version
		((byte*)pShader)[1] <= 0x02 &&	// Majer version
		(((byte*)pShader)[2] == 0xFF || ((byte*)pShader)[2] == 0xFE) &&	// 0xFF = ps_x_x, 0xFE = vs_x_x
		((byte*)pShader)[3] == 0xFF)
	{
		SrcDataSize = 4;
		while (true)
		{
			if (((byte*)pShader)[SrcDataSize + 0] == 0xFF &&
				((byte*)pShader)[SrcDataSize + 1] == 0xFF &&
				((byte*)pShader)[SrcDataSize + 2] == 0x00 &&
				((byte*)pShader)[SrcDataSize + 3] == 0x00)
			{
				SrcDataSize += 4;
				break;
			}
			SrcDataSize++;
			if (SrcDataSize > 50000)
			{
				Logging::Log() << __FUNCTION__ " Error: Shader buffer exceeded!";
				return E_OUTOFMEMORY;
			}
		}
	}
	// Shader byte header not recognized, cannot get shader size
	else
	{
		// Log the byte header
		Logging::Log() << __FUNCTION__ " Error: Shader format not recognized!";
		std::string strerr;
		for (UINT x = 0; x < 11; x++)
		{
			strerr.append(", x");
			char str[20] = { '\0' };
			sprintf_s(str, "%x", ((byte*)pShader)[x]);
			strerr.append(str);
		}
		Logging::Log() << __FUNCTION__ " Beginning bytes: " << strerr.c_str();
		return D3DERR_INVALIDCALL;
	}

	return D3DDisassemble(pShader, SrcDataSize, Flags, pComments, ppDisassembly);
}
