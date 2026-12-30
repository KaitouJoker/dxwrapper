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

#include "d3d9.h"
#include "ddraw\Shaders\GammaPixelShader.h"

template<typename CreateFunc>
static bool TestDeviceRefChange(IDirect3DDevice9* device, const char* name, CreateFunc createFunc, DWORD ExpectedRefCount, bool& outRefResult)
{
    // Get reference count before creation
    ULONG before = ComPtr<void*>::GetRefCount(device);

    // Create the object
    IUnknown* obj = nullptr;
    HRESULT hr = createFunc(&obj);

    // Get reference count after creation
    ULONG after = ComPtr<void*>::GetRefCount(device);

    if (SUCCEEDED(hr) && obj)
    {
        ULONG ref = obj->Release(); // release the created object
        if (ref != 0)
        {
            Logging::Log() << __FUNCTION__ << " Error: " << name << " failed to release! ref count: " << ref;
        }
    }

    ULONG ref = after - before;
    if (SUCCEEDED(hr) && ref == 0)
    {
        Logging::Log() << __FUNCTION__ << " Warning: " << name << " doesn't increase device reference count!";
        outRefResult = false;
        return true;
    }
    else if (ExpectedRefCount != ref)
    {
        Logging::Log() << __FUNCTION__ << " Error: " << name << " has incorrect reference count. " << ref << " -> " << ExpectedRefCount << " hr = " << (D3DERR)hr;
    }
    outRefResult = true;
    return SUCCEEDED(hr);
}

void D3d9Wrapper::TestAllDeviceRefs(IDirect3DDevice9* device, DEVICE_REFCOUNT_CHECKER& dref)
{
    if (!device)
    {
        return;
    }

    struct ProbeCacheEntry
    {
        void* vtbl = nullptr;
        D3DDEVTYPE deviceType = static_cast<D3DDEVTYPE>(0);
        uint8_t probedMask = 0;
        DEVICE_REFCOUNT_CHECKER dref = {};
    };
    static constexpr size_t MAX_PROBE_CACHE = 4;
    static SRWLOCK s_probeLock = SRWLOCK_INIT;
    static ProbeCacheEntry s_cache[MAX_PROBE_CACHE] = {};

    enum ProbeBits : uint8_t
    {
        PROBE_TEXTURE = 1u << 0,
        PROBE_STATEBLOCK = 1u << 1,
        PROBE_RENDERTARGET = 1u << 2,
        PROBE_PIXELSHADER = 1u << 3,
        PROBE_D3DXFONT = 1u << 4,
        PROBE_D3DXSPRITE = 1u << 5
    };

    void* vtbl = *reinterpret_cast<void**>(device);
    D3DDEVICE_CREATION_PARAMETERS cp = {};
    const bool canCache = SUCCEEDED(device->GetCreationParameters(&cp));
    const D3DDEVTYPE deviceType = cp.DeviceType;

    uint8_t neededMask = PROBE_TEXTURE | PROBE_STATEBLOCK;
    if (Config.UseShadowBackbuffer || Config.AntiAliasing)
    {
        neededMask |= PROBE_RENDERTARGET;
    }
    if (Config.WindowModeGammaShader || Config.DisplayBrightness || Config.DisplayContrast)
    {
        neededMask |= PROBE_PIXELSHADER;
    }
    if (Config.ShowFPSCounter)
    {
        neededMask |= (PROBE_D3DXFONT | PROBE_D3DXSPRITE);
    }

    uint8_t cachedMask = 0;
    DEVICE_REFCOUNT_CHECKER cachedDref = {};
    if (canCache)
    {
        AcquireSRWLockShared(&s_probeLock);
        for (const auto& entry : s_cache)
        {
            if (entry.vtbl == vtbl && entry.deviceType == deviceType)
            {
                cachedMask = entry.probedMask;
                cachedDref = entry.dref;
                break;
            }
        }
        ReleaseSRWLockShared(&s_probeLock);
    }

    uint8_t missingMask = static_cast<uint8_t>(neededMask & ~cachedMask);
    dref = cachedDref;
    if (missingMask == 0)
    {
        return;
    }

    uint8_t newlyProbedMask = 0;

    if (missingMask & PROBE_TEXTURE)
    {
        if (TestDeviceRefChange(device, "Texture", [&](IUnknown** out) {
            IDirect3DTexture9* tex = nullptr;
            HRESULT hr = device->CreateTexture(64, 64, 1, 0, D3DFMT_DXT1, D3DPOOL_DEFAULT, &tex, nullptr);
            *out = tex;
            return hr;
            }, 1, dref.Texture))
        {
            newlyProbedMask |= PROBE_TEXTURE;
        }
    }

    if (missingMask & PROBE_STATEBLOCK)
    {
        if (TestDeviceRefChange(device, "StateBlock", [&](IUnknown** out) {
            IDirect3DStateBlock9* sb = nullptr;
            HRESULT hr = device->CreateStateBlock(D3DSBT_ALL, &sb);
            *out = sb;
            return hr;
            }, 1, dref.StateBlock))
        {
            newlyProbedMask |= PROBE_STATEBLOCK;
        }
    }

    if (missingMask & PROBE_RENDERTARGET)
    {
        if (TestDeviceRefChange(device, "Render Target", [&](IUnknown** out) {
            IDirect3DSurface9* rt = nullptr;
            HRESULT hr = device->CreateRenderTarget(64, 64, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &rt, nullptr);
            *out = rt;
            return hr;
            }, 1, dref.RenderTarget))
        {
            newlyProbedMask |= PROBE_RENDERTARGET;
        }
    }

    if (missingMask & PROBE_PIXELSHADER)
    {
        if (TestDeviceRefChange(device, "Pixel Shader", [&](IUnknown** out) {
            IDirect3DPixelShader9* ps = nullptr;
            HRESULT hr = device->CreatePixelShader((DWORD*)GammaPixelShaderSrc, &ps);
            *out = ps;
            return hr;
            }, 1, dref.PixelShader))
        {
            newlyProbedMask |= PROBE_PIXELSHADER;
        }
    }

    if (missingMask & PROBE_D3DXFONT)
    {
        if (TestDeviceRefChange(device, "D3DXFont", [&](IUnknown** out) {
            ID3DXFont* font = nullptr;
            HRESULT hr = D3DXCreateFontW(device, 16, 0, FW_NORMAL, 1, FALSE, DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                L"Arial", &font);
            *out = font;
            return hr;
            }, 1, dref.D3DXFont))
        {
            newlyProbedMask |= PROBE_D3DXFONT;
        }
    }

    if (missingMask & PROBE_D3DXSPRITE)
    {
        if (TestDeviceRefChange(device, "D3DXSprite", [&](IUnknown** out) {
            ID3DXSprite* sprite = nullptr;
            HRESULT hr = D3DXCreateSprite(device, &sprite);
            *out = sprite;
            return hr;
            }, 2, dref.D3DXSprite))
        {
            newlyProbedMask |= PROBE_D3DXSPRITE;
        }
    }

    if (canCache && newlyProbedMask != 0)
    {
        AcquireSRWLockExclusive(&s_probeLock);
        ProbeCacheEntry* target = nullptr;
        for (auto& entry : s_cache)
        {
            if (entry.vtbl == vtbl && entry.deviceType == deviceType)
            {
                target = &entry;
                break;
            }
            if (!target && entry.vtbl == nullptr)
            {
                target = &entry;
            }
        }
        if (target)
        {
            target->vtbl = vtbl;
            target->deviceType = deviceType;
            target->probedMask |= newlyProbedMask;
            if (newlyProbedMask & PROBE_TEXTURE) target->dref.Texture = dref.Texture;
            if (newlyProbedMask & PROBE_STATEBLOCK) target->dref.StateBlock = dref.StateBlock;
            if (newlyProbedMask & PROBE_RENDERTARGET) target->dref.RenderTarget = dref.RenderTarget;
            if (newlyProbedMask & PROBE_PIXELSHADER) target->dref.PixelShader = dref.PixelShader;
            if (newlyProbedMask & PROBE_D3DXFONT) target->dref.D3DXFont = dref.D3DXFont;
            if (newlyProbedMask & PROBE_D3DXSPRITE) target->dref.D3DXSprite = dref.D3DXSprite;
        }
        ReleaseSRWLockExclusive(&s_probeLock);
    }
}
