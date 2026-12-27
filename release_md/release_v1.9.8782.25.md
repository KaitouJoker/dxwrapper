# Release Notes: DxWrapper x64 General v1.9.8782.25

## 1. Overview

**DxWrapper x64 General v1.9.8782.25** delivers a comprehensive kernel-level bug-fix, hot-path algorithmic optimization, and MSVC v145 build-tuning release for 64-bit native Direct3D 9 games on Windows 10 and Windows 11.

Key highlights include fixing the silent `ProcessPowerThrottling` enum bug (`0x28` -> `4`) so EcoQoS and Win11 22H2+ timer-resolution throttling suppression actually take effect, enabling **`GpuSchedulingPriority = 1`** (`D3DKMT_SCHEDULINGPRIORITYCLASS_HIGH = 4`) by default, replacing `std::unordered_map` with a flat open-addressed power-of-2 hash table, optimizing `WndProc::Handler` and `d3d9` per-draw paths, lazy-loading `d3dx9`/`d3dcompiler` outside the loader lock, and shrinking the compiled Release|x64 binary to **764.00 KiB (782,336 bytes)** (**-10.122%** vs prior packaged `Release\d3d9.dll`).

> [!NOTE]
> Previous 60-second PresentMon telemetry was measured on `v1.9.8777.25`. No new in-game PresentMon capture has been recorded yet for `v1.9.8782.25`; all code changes in this release are strictly equivalence-preserving optimizations and confirmed bug fixes.

---

## 2. Verified Bug Fixes (Included Since v1.9.8777.25)

### Kernel, Timer & Process Hygiene
- **`ProcessPowerThrottling` Enum Fix (`Dllmain/Dllmain.cpp`)**: Corrected invalid enum value `0x28` (40) to `4`, restoring `SetProcessInformation` EcoQoS and `IGNORE_TIMER_RESOLUTION` disabling on Windows 10 1709+ / Windows 11.
- **High-Resolution Timer Clamping & Cleanup (`Dllmain/Dllmain.cpp`)**: Queries `NtQueryTimerResolution` to clamp into hardware limits, skips redundant `timeBeginPeriod(1)` when `NtSetTimerResolution` succeeds, respects `TimerResolution100ns = 0`, and releases timer state on `DLL_PROCESS_DETACH`.
- **Execution State & Termination Safety (`Dllmain/Dllmain.cpp`)**: Guards `SetThreadExecutionState` behind `Config.DisableScreenSaver` with detach reset; replaces `OpenProcess(PROCESS_ALL_ACCESS)` leak in `ForceTermination` with `GetCurrentProcess()`.
- **Processor Group 0 Count (`Utils/Utils.cpp`)**: Changed `GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)` to `GetActiveProcessorCount(0)` to prevent `BYTE` overflow/mismatch on >64-LP systems.
- **Mouse Vanish Setting Restore (`Utils/Utils.cpp`)**: Fixed `SPI_GETFONTSMOOTHING` typo to `SPI_GETMOUSEVANISH` in `ResetScreenSettings()`.
- **Handle Leak Fix (`External/Logging/Logging.cpp`)**: Closed `hProcess` on every return path in `CheckProcessNameFromPID()` (submodule disk fix).

### D3D9, COM, Settings & x64 Safety
- **Active `FlipEx` Rect-Stripping Guard (`IDirect3DDevice9Ex.cpp`, `IDirect3DSwapChain9Ex.cpp`)**: Strips `pSourceRect`/`pDestRect`/`hDestWindowOverride`/`pDirtyRegion` only when `SwapEffect == D3DSWAPEFFECT_FLIPEX` is actually active (epoch-tracked via `m_flipExEpoch` so `Reset`/`ResetEx` never leaves stale state).
- **`Present()` -> `PresentEx()` Double-Call Fix (`IDirect3DDevice9Ex.cpp`)**: Eliminates double invocation of `OptimizeRenderThread()` and `PacingTelemetryBegin()` when `D3d9to9Ex = 1`.
- **COM Reference Count Fix (`InterfaceQuery.cpp`)**: Releases replaced raw `*ppvObj` and returns `p.Detach()` in both D3D9 and Device query branches.
- **Surface & SwapChain Cleanup (`IDirect3DSurface9.cpp`, `IDirect3DSwapChain9Ex.h`)**: Removed unreachable duplicate `else if (ShouldEmulateMultiSampledSurface())`; fixed `WrapperID == riid;` typo with upgrade-only `IID_IDirect3DSwapChain9Ex` assignment.
- **Environment Variable Heap Overflow Fix (`Settings/Settings.cpp`)**: Changed `szSetting` buffer from `MAX_PATH` (260) to `MAX_ENV_VAR` (32,767) with `strlen` + `strcpy_s` guard; removed duplicate `if` checks in float/double setters.
- **x64 Pointer Truncation Fixes (`GDI/User32.cpp`, `Utils/WriteMemory.cpp`, `External/Hooking/Hook.cpp`)**: Replaced 32-bit `DWORD` casts on pointers/handles with `ULONG_PTR`/`uintptr_t`/`LPBYTE` (`Hook.cpp` is a submodule disk fix).

---

## 3. Kernel, D3D9 Hot-Path, Infrastructure & Build Optimizations

### Kernel, Scheduler & Opt-In Pacing
- **`GpuSchedulingPriority = 1` Default (`Settings/Settings.ini`, `Settings/Settings.cpp`)**: Enables unprivileged `D3DKMT_SCHEDULINGPRIORITYCLASS_HIGH` (4) out of the box (also applies in zero-config standalone mode). `D3d9to9Ex` remains `0` pending live Alt-Tab/LostDevice verification.
- **Hybrid P-Core / Core 0 / AMD Multi-CCD L3 Locality (`Utils/Utils.cpp`)**: Excludes Core 0 (DPC/ISR) when >= 4 P-core LPs exist; adds `RelationCache` L3/X3D CCD selection on non-hybrid multi-CCD CPUs (single-CCD 6-core desktops remain unconstrained); prefers soft `SetThreadSelectedCpuSets` (Win10 1607+) over hard affinity when `RenderThreadAffinity = 0`, matching `idealProc` via `_BitScanForward64`. Keeps safe `THREAD_PRIORITY_ABOVE_NORMAL`.
- **`Sleep(0)` Priority-Inversion Fix (`Utils/Utils.cpp`)**: Replaces `SwitchToThread()` with `RealSleep(0)` when `dwMilliseconds == 0`.
- **`LimitPerFrameFPS` High-Resolution Waitable Timer (`Utils/Utils.h`, `Utils/Utils.cpp`)**: Uses `thread_local` `CreateWaitableTimerExW(..., CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, ...)` for waits >= 2 ms (Win10 1803+, graceful fallback), spinning only the final < 1 ms.
- **`PacingTelemetry` & `SingleProcAffinity` (`Utils/Utils.cpp`, `Utils/CPUAffinity.cpp`)**: `alignas(64)` cache-line padding + drop-newest ring guard + high-water wake event; cached `DriverStore` prefix path.

### D3D9 Hot Paths & Data Structures
- **Flat Open-Addressed Hash Table (`AddressLookupTable.h`)**: Replaces 15 `std::unordered_map` instances with `FlatPtrMap` (power-of-2 linear probe, load <= 0.65, multiplicative pointer hash, tombstone compaction, re-entrancy-safe `DeleteAll()`).
- **O(1) Lookup, Single QI & Intrusive `StateBlockCache` (`AddressLookupTable.h/.cpp`, `IDirect3DStateBlock9.h`)**: Caches `m_lookupIdentity` for O(1) `DeleteAddress`, eliminates duplicate `QueryInterface(IID_IUnknown)` via `PendingIdentityGuard`, and replaces `std::list` + `std::find` with an intrusive doubly-linked list (O(1) add/remove/teardown).
- **Compile-Time `GetType()` Constants**: Returns `D3DRTYPE_*` directly across Texture9, CubeTexture9, VolumeTexture9, Surface9, VertexBuffer9, and IndexBuffer9 wrappers.
- **Per-Draw & State-Change Fast Paths (`IDirect3DDevice9Ex.h/.cpp`)**: `_BitScanForward` clip-plane loop guarded by `(ClipPlaneRenderState & 0x3Fu)` (Part 1); compact 1-byte immutable `hotFlags` bitfield; `D3DRS_DEPTHBIAS` zero guard; shadow-state write guards; inline `ApplyPreDrawFixesFast()`/`ApplyPostDrawFixesFast()`; epoch-cached `FlipEx` state.
- **MSAA & CubeMap Opt-In Paths (`IDirect3DDevice9Ex.h/.cpp`, `IDirect3DSurface9.h/.cpp`, `DeviceChecking.cpp`)**: Shadow-bound RT/texture tracking (invalidated on `StateBlock::Apply`/`Reset`/`ResetEx`); O(1) `EnvironmentCubeMapFix` bitmasks; cached immutable `D3DSURFACE_DESC`; `SRWLOCK`-protected vtable-keyed refcount probe cache.
- **Scanner & Opt-In Counters (`IDirect3DDevice9Ex.cpp`)**: Vectorized `ScanKartFrameGateSEH` (`memchr` + fixed-width compares + `SizeOfImage` bounds); O(1) `CalculateFPS`; batched `QPC` (every 16 pauses) and cached `maxSpinTicks` in `ExecuteSpinWaitPacing`.

### Hooking, Settings, Loading & MSVC v145 Build
- **`WndProc::Handler` Fast Path (`GDI/WndProc.cpp`)**: `SRWLOCK` replacing `SwitchToThread` spinlock, cached `IsUnicode` per HWND, single `find()`, removed duplicate `shared_ptr` copy, and gated `IsForeground`/`IsIconic` to focus/size/iconic messages or active config flags.
- **`ValidProcAddress` & `Hook::GetProcAddress` (`Wrappers/wrapper.cpp`, `External/Hooking/Hook.cpp`)**: Skips dead x64 `jmpArray` linear scan; removes redundant `::GetProcAddress` pre-call while preserving forwarded-export fallback.
- **Settings & Startup (`Settings/Settings.cpp`, `Libraries/d3dx9.cpp`, `External/Logging/Logging.cpp`, `Dllmain/Dllmain.cpp`, `Utils/WriteMemory.cpp`)**: Removed `<regex>` in favor of `TrimAsciiWhitespace`; replaced linear `_stricmp` cascade with sorted table + `std::lower_bound` (O(log N)); `InitOnceExecuteOnce` lazy loading for `d3dx9_43`/`d3dcompiler_47` outside loader lock; gated startup logging helpers on `EnableLogging`; gated `DestroyWindow` hook; replaced heap `VirtualProtect` calls with `memcpy`.
- **Build & Hygiene (`dxwrapper_d3d9.vcxproj`)**: Added `/GF` (`StringPooling`), `/Gw`, and full `/LTCG`; removed unused `DXWND` macro, `avrt.lib`, `d3d9ResourceDumper.cpp`, and `DebugOverlay.cpp` from project compilation. (Files remain on disk; `d3d9/d3d9.cpp` and `/SECTION:.rdata,RW` remain untouched as live-verified.)
- **Opt-In Input Bridge (`dinput8/KartSimShm.h`, `dinput8/IDirectInputDevice8.h/.cpp`)**: Cached producer handle, x64 acquire loads, `SRWLOCK`, and O(1) mouse buffer head index (retained locally with pre-existing KartSim WIP).

---

## 4. Build Verification Summary

| Metric | Prior `Release\d3d9.dll` | New `Release\d3d9.dll` (`v1.9.8782.25`) | Delta (Change) |
| :--- | :---: | :---: | :---: |
| **Binary Size** | 870,400 bytes (850.00 KiB) | **782,336 bytes (764.00 KiB)** | **-88,064 bytes (-10.122%)** |
| **Compiler Errors** | 0 | **0** | 0 (0.000%) |
| **Compiler Warnings (Full Rebuild)** | 34 | **32** | **-2 (-5.882%, 0 new)** |
| **Codegen / Link Flags** | `/GL /LTCG:incremental` | **`/GF /Gw /GL /LTCG /OPT:REF /OPT:ICF`** | No `/arch:AVX2` or `/fp:fast` |

---

## Files Included in Release & Checksums

| File Name | SHA-256 Checksum | Description |
| :--- | :--- | :--- |
| `d3d9.dll` | `F48B1A78C9F923D776959ECBAA346C3A84ED6E20F54D4EDCB243DFF4F4BBA2DB` | 64-bit Direct3D 9 proxy binary (764.00 KiB, 782,336 bytes) |
| `d3d9.ini` | `1900648A11BDC90C34DDF421CCC9B24AA9BC2E80D56837BE9C48E988C8F53EE4` | Optimized competitive esports configuration file (4.65 KiB, 4,760 bytes) |
