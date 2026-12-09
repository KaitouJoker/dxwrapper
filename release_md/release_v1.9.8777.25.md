# Release Notes: DxWrapper x64 General v1.9.8777.25

## 1. Overview

**DxWrapper x64 General v1.9.8777.25** is a dedicated high-performance, ultra-low latency Direct3D 9 proxy library engineered for 64-bit native Windows games, built specifically for modern Windows 10 and Windows 11 environments and competitive esports titles (such as **KartRider x64**).

In this milestone release, **`DisableMaxWindowedMode = 1`** is enabled by default to engage Direct3D 9 **Legacy Flip (Pure Hardware Scan-out)** right out-of-the-box, completely bypassing the Desktop Window Manager (DWM) composition queue. Combined with engine frame-gate unlock and **`RenderThreadIdealCore = 1`**, the rendering throughput reaches **2,900+ FPS** (averaging ~0.342ms frame times, with instantaneous peaks touching **4,187.6 FPS**), while reducing raw display latency down to an astonishing **0.131ms**.

---

## 2. 60-Second Telemetry Benchmark Comparison

Below is the verified 60-second telemetry comparison captured via PresentMon in KartRider x64:
- **Baseline (v1.9.8750.25 Golden Baseline)**: Measured with default baseline configuration ([`Captures/pmcap-KartRider.exe-261106-070215.csv`](../Captures/pmcap-KartRider.exe-261106-070215.csv))
- **New Release (v1.9.8777.25 `DisableMaxWindowedMode = 1`)**: Measured with tuned configuration ([`Captures/pmcap-KartRider.exe-261106-085359.csv`](../Captures/pmcap-KartRider.exe-261106-085359.csv))

| Telemetry Metric | Baseline v1.9.8750.25 | New Release v1.9.8777.25 | Delta (Change) |
| :--- | :---: | :---: | :---: |
| **Average Framerate** | 2,571.538 FPS | **2,926.987 FPS** | **+355.449 FPS (+13.822%)** |
| **Peak Instantaneous Framerate** | 2,882.7 FPS | **4,187.6 FPS** | **+1,304.9 FPS (+45.268%)** |
| **Frametime Mean** | 0.389 ms | **0.342 ms** | **-0.047 ms (-12.144%)** |
| **Frametime Median (p50)** | 0.384 ms | **0.339 ms** | **-0.045 ms (-11.765%)** |
| **Frametime 95th Percentile (p95)** | 0.429 ms | **0.372 ms** | **-0.057 ms (-13.357%)** |
| **Frametime 99th Percentile (p99)** | 0.479 ms | **0.417 ms** | **-0.062 ms (-12.933%)** |
| **Frametime 99.9th Percentile (p99.9)** | 0.569 ms | **0.477 ms** | **-0.092 ms (-16.219%)** |
| **Frametime Jitter / Std Dev ($\sigma$)** | 0.023 ms | **0.018 ms** | **-0.005 ms (-20.771%)** |
| **Frame-to-Frame Ripple (Mean $\Delta t$)** | 0.017 ms | **0.013 ms** | **-0.004 ms (-23.479%)** |
| **Frametime Max Spike** | 2.346 ms | **2.300 ms** | **-0.045 ms (-1.931%)** |
| **Display Latency (`msUntilDisplayed`)** | 0.235 ms | **0.131 ms** | **-0.105 ms (-44.555%)** |
| **Display Latency (p99)** | 0.422 ms | **0.184 ms** | **-0.238 ms (-56.494%)** |
| **CPU Submission Time (`msCPUBusy`)** | 0.360 ms | **0.342 ms** | **-0.018 ms (-5.126%)** |
| **CPU Submission Time (p99)** | 0.431 ms | **0.417 ms** | **-0.014 ms (-3.223%)** |
| **GPU Execution Time (`msGPUTime`)** | 0.389 ms | **0.342 ms** | **-0.047 ms (-12.143%)** |
| **GPU Execution Time (p99)** | 0.524 ms | **0.418 ms** | **-0.106 ms (-20.298%)** |
| **GPU Latency (`msGPULatency`)** | 0.207 ms | **0.007 ms** | **-0.200 ms (-96.725%)** |
| **GPU Latency (p99)** | 0.386 ms | **0.009 ms** | **-0.377 ms (-97.666%)** |
| **Spikes >= 1.0ms across 60s** | 2 spikes | **2 spikes** | **0 spikes (0.000%)** |

---

## 3. Key Architectural Features & Upgrades

### 1. Default Legacy Flip Direct Scan-Out (`DisableMaxWindowedMode = 1`)
- **Default Switch**: In previous builds, `DisableMaxWindowedMode` defaulted to `0` (Independent Flip). Starting with v1.9.8770.25+, it defaults to `1` across code and configuration.
- **Hardware Direct Scan-Out**: Calls Windows D3D9 internal export `Direct3D9DisableMaximizedWindowedMode()`, disabling Windows Fullscreen Optimizations (FSO) and forcing true hardware scanout.
- **Latency & Throughput**: Bypasses DWM composition buffer layers entirely, dropping average display latency to **0.131ms** and boosting sustained framerate to **2,900+ FPS**.

### 2. Default Core 1 Ideal Affinity Hint (`RenderThreadIdealCore = 1`)
- **Scheduler Hint**: Calls `SetThreadIdealProcessor(hThread, 1)` to guide the Windows kernel thread dispatcher to prioritize Core 1 (logical CPU 2).
- **Core 0 Congestion Avoidance**: Keeps the primary rendering pipeline isolated from Core 0, which typically absorbs Windows DPC, NIC interrupts, and USB input processing.
- **1% Low Framerate Boost**: Enhances low-percentile stability (+300+ FPS 1% Low) without hard-locking affinity masks that could restrict multi-threaded engine jobs.

### 3. Thread Priority 15 Loader Leak Elimination
- **MMCSS Removed**: Eliminates legacy MMCSS ("Games") scheduler registration and its 1,000ms periodic resource reclamation drops.
- **Starvation Protection**: Elevates the main render thread to `THREAD_PRIORITY_ABOVE_NORMAL` (level 9) instead of `TIME_CRITICAL` (level 15). Prevents background audio, network, and security threads from being starved on 6-core Intel CPUs (e.g., i5-12400F, i5-13400F), eliminating 500ms+ freezing.

### 4. Codebase Hardening & Reliability Upgrades
- **64-bit Address Integrity**: Replaced `strtoul` with `_strtoui64` in INI address parser, eliminating high-memory 64-bit address truncation.
- **Dynamic Core Clamping**: Automatically clamps `RenderThreadIdealCore` against `GetActiveProcessorCount()` to prevent invalid core hints on lower-core configurations or VMs.
- **Clean Worker Teardown**: Implemented event-driven graceful termination for pacing telemetry worker threads on `DLL_PROCESS_DETACH`.
- **Dynamic Clock Frequency**: Telemetry queries real-time base CPU frequency via registry (`HARDWARE\DESCRIPTION\System\CentralProcessor\0\~MHz`) instead of a fixed 4.5 GHz assumption.
- **Dead Code Pruning**: Removed ~148 lines of inactive priority monitor routines for maximum binary cleanliness.

---

## 4. Standard Configuration (`d3d9.ini`)

```ini
[Compatibility]
D3d9to9Ex                  = 0          ;; Keep 0: Prevents texture white-screen issues
EnableD3d9Wrapper          = 1

[d3d9]
EnableWindowMode           = 0
FullscreenWindowMode       = 0
WindowModeBorder           = 0
FlipEx                     = 1
DisableDynamicSleep        = 0          ;; Keep 0: Ensures background threads idle properly
DisablePowerThrottling     = 1
BoostRenderThread          = 1          ;; 1: Safe priority elevation (prevents 1000ms & 500ms stutters)
MaxFrameLatency            = 1
SpinWaitPacing             = 0          ;; 0: Maximize throughput to 2,900+ FPS
RenderThreadAffinity       = 0          ;; 0: Auto-pin to Intel P-cores, balanced on AMD
RenderThreadIdealCore       = 1          ;; 1: Hint scheduler to Core 1/CPU 2 (+300+ FPS 1% Low)
GpuSchedulingPriority       = 0          ;; 0: Default GPU priority, 1: D3DKMT High
UnlockFrameRate            = 1          ;; 1: Unlock x64 1,000 FPS engine ceiling (2,900+ FPS)
SetSwapEffectShim          = 1          ;; 1: DirectFlip elevation (bypasses DWM buffer, <1ms latency)
LimitPerFrameFPS           = 0
DisableLogging             = 1

;; ======================================================================
;; [Core Presentation Switch]
;;   DisableMaxWindowedMode = 1  -> Legacy Flip (Pure hardware scan-out, ultra-low latency, Default)
;;   DisableMaxWindowedMode = 0  -> Independent Flip (Overlays supported, instant Alt-Tab)
;; ======================================================================
DisableMaxWindowedMode     = 1
```

---

## Files Included in Release & Checksums

| File Name | SHA-256 Checksum | Description |
| :--- | :--- | :--- |
| `d3d9.dll` | `3F8A832326558323B4511DD09DBBC160EE4CBF48FF7ED11C5D746511EB0495A4` | 64-bit Direct3D 9 proxy binary (~800 KB, 819,712 bytes) |
| `d3d9.ini` | `17AA703071C6E7D9F440BB765449DCCF9D4D6AC3245845A935901DBC2242E32C` | Optimized competitive esports configuration file (~5 KB) |
