// OptiScaler IrisXe FPS (modified fork of OptiScaler) - Modified 2026-12-15
// Licensed under the GNU General Public License v3.0 or later. See LICENSE.
#pragma once
#include "SysUtils.h"
#include <string>

struct ID3D11Device;
struct IDXGISwapChain;
struct ID3D12CommandQueue;

enum class LowLatencyBackend : uint32_t
{
    Off = 0,
    ExternalReflex,
    XeLL,
    Dx12Fence,
    Dx11QueueCap,
    VulkanPacer
};

struct LowLatencyStats
{
    LowLatencyBackend backend = LowLatencyBackend::Off;
    bool jitActive = false;
    float lastWaitMs = 0.0f;
    float lastJitSleepMs = 0.0f;
    float emaSlackMs = 0.0f;
};

class LowLatency
{
  public:
    static void OnPrePresentDx11();
    static void OnPostPresentDx11(ID3D11Device* device, IDXGISwapChain* swapchain, bool fgActive);

    static void OnPrePresentDx12(ID3D12CommandQueue* cq, bool fgActive);
    static void OnPostPresentDx12(ID3D12CommandQueue* cq, bool fgActive);

    static void OnPrePresentVk();
    static void OnPostPresentVk();

    static void OnSwapchainResize();
    static void OnSwapchainRelease();

    static LowLatencyStats GetStats();
    static std::string GetStatusString();
};
