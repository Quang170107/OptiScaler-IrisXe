// OptiScaler IrisXe FPS (modified fork of OptiScaler) - Modified 2026-12-15
// Licensed under the GNU General Public License v3.0 or later. See LICENSE.
#include "pch.h"
#include "LowLatency.h"
#include "FrameLimit.h"
#include "LosslessSync.h"

#include <Config.h>
#include <State.h>
#include <nvapi/fakenvapi.h>
#include <detours/detours.h>
#include <proxies/XeLL_Proxy.h>

#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_4.h>

#include <algorithm>
#include <cmath>
#include <mutex>

namespace
{
std::mutex g_mutex;

LowLatencyStats g_stats {};
uint64_t g_prePresentNs = 0;
uint64_t g_lastFrameEndNs = 0;
double g_emaSlackNs = 0.0;
double g_emaFrameNs = 16'666'667.0;
int64_t g_lastJitSleepNs = 0;

// DX11 state (raw pointer identity only; never addref'd long-term)
ID3D11Device* g_lastDx11Device = nullptr;
IDXGISwapChain* g_lastWaitableSc = nullptr;
UINT g_savedDx11Latency = 3;
bool g_dx11LatencyApplied = false;

// DX12 Fence state
ID3D12Fence* g_fence = nullptr;
ID3D12Device* g_fenceDevice = nullptr;
UINT64 g_fenceValue = 0;
HANDLE g_fenceEvent = nullptr;
bool g_fenceBroken = false;

// XeLL state
bool g_ownsXeLLContext = false;
ID3D12Device* g_xellFailedDevice = nullptr;
xell_context_handle_t g_lastSeenXellCtx = nullptr;
bool g_xellSleepModeSet = false;
bool g_lastXellLowLatency = false;
uint32_t g_lastXellMinIntervalUs = 0;
uint32_t g_xellFrameId = 1;
bool g_xellFrameStarted = false;

uint32_t GetFgMultiplier(bool fgActive)
{
    if (!fgActive)
        return 1;

    if (State::Instance().activeFgOutput == FGOutput::XeFG)
        return 1u + static_cast<uint32_t>(std::clamp(Config::Instance()->FGXeFGInterpolationCount.value_or_default(), 1, 3));

    return 2u;
}

void ResetPacingTimingLocked()
{
    g_emaSlackNs = 0.0;
    g_emaFrameNs = 16'666'667.0;
    g_lastJitSleepNs = 0;
    g_lastFrameEndNs = 0;
    g_xellFrameStarted = false;
}

void ApplyUnifiedPostPresentSleep(int64_t waitNs, bool ultraMode, bool fgActive, uint32_t fgMultiplier)
{
    LosslessSync::Poll();

    int64_t totalSleepNs = 0;
    int64_t fpsCapSleepNs = 0;
    int64_t jitSleepNs = 0;

    {
        std::scoped_lock lock(g_mutex);
        uint64_t nowNs = FrameLimit::get_timestamp();
        int64_t frameDeltaNs =
            (g_lastFrameEndNs > 0 && nowNs > g_lastFrameEndNs) ? static_cast<int64_t>(nowNs - g_lastFrameEndNs) : 0;

        if (frameDeltaNs > 250'000'000LL)
        {
            g_emaSlackNs = 0.0;
            g_emaFrameNs = 16'666'667.0;
            g_lastJitSleepNs = 0;
        }
        else if (frameDeltaNs > 500'000LL)
        {
            g_emaFrameNs = 0.90 * g_emaFrameNs + 0.10 * static_cast<double>(frameDeltaNs);
        }

        fpsCapSleepNs = FrameLimit::compute_cap_sleep_ns(fgActive, nowNs, fgMultiplier);

        if (ultraMode)
        {
            float baseHeadroomMs = Config::Instance()->LowLatencyHeadroomMs.value_or_default();
            float effHeadroomMs = LosslessSync::GetEffectiveHeadroomMs(baseHeadroomMs);
            int64_t headroomNs = static_cast<int64_t>(std::clamp(effHeadroomMs, 0.3f, 6.0f) * 1'000'000.0f);

            if (fpsCapSleepNs > 0)
            {
                g_emaSlackNs *= 0.85;
                jitSleepNs = 0;
            }
            else
            {
                double totalSlackNs =
                    static_cast<double>(g_lastJitSleepNs) + static_cast<double>(std::max<int64_t>(0, waitNs));
                double alpha = (waitNs < headroomNs / 2) ? 0.45 : 0.12;
                g_emaSlackNs = (1.0 - alpha) * g_emaSlackNs + alpha * totalSlackNs;

                int64_t maxJitNs = static_cast<int64_t>(std::min(50'000'000.0, g_emaFrameNs * 0.75));
                jitSleepNs = std::clamp(static_cast<int64_t>(g_emaSlackNs) - headroomNs, 0LL, maxJitNs);
            }
        }
        else
        {
            g_emaSlackNs = 0.0;
        }

        totalSleepNs = std::max(fpsCapSleepNs, jitSleepNs);
    }

    if (totalSleepNs > 0)
        FrameLimit::combined_sleep(totalSleepNs);

    uint64_t endNs = FrameLimit::get_timestamp();
    FrameLimit::mark_frame_end(endNs);

    {
        std::scoped_lock lock(g_mutex);
        g_lastFrameEndNs = endNs;
        g_lastJitSleepNs = (jitSleepNs > fpsCapSleepNs) ? jitSleepNs : 0;

        g_stats.lastWaitMs = static_cast<float>(std::max<int64_t>(0, waitNs)) / 1'000'000.0f;
        g_stats.lastJitSleepMs = static_cast<float>(g_lastJitSleepNs) / 1'000'000.0f;
        g_stats.emaSlackMs = static_cast<float>(g_emaSlackNs / 1'000'000.0);
        g_stats.jitActive = (ultraMode && g_lastJitSleepNs > 0);
    }
}

xell_context_handle_t TryGetActiveXeLLContext(ID3D12CommandQueue* cq)
{
    int mode = std::clamp(Config::Instance()->LowLatencyMode.value_or_default(), 0, 2);
    if (mode == 0 || !Config::Instance()->LowLatencyAutoXeLL.value_or_default() || fakenvapi::isUsingFakenvapi() ||
        State::Instance().activeFgOutput == FGOutput::FSRFG)
    {
        return nullptr;
    }

    if (auto existing = XeLLProxy::Context(); existing != nullptr)
    {
        std::scoped_lock lock(g_mutex);
        if (existing != g_lastSeenXellCtx)
        {
            if (State::Instance().activeFgOutput == FGOutput::XeFG)
                g_ownsXeLLContext = false;
            g_lastSeenXellCtx = existing;
            g_xellSleepModeSet = false;
            g_xellFrameStarted = false;
        }
        return existing;
    }

    if (State::Instance().activeFgOutput != FGOutput::NoFG || cq == nullptr)
        return nullptr;

    ID3D12Device* dev = nullptr;
    if (FAILED(cq->GetDevice(IID_PPV_ARGS(&dev))) || dev == nullptr)
        return nullptr;

    {
        std::scoped_lock lock(g_mutex);
        if (dev == g_xellFailedDevice)
        {
            dev->Release();
            return nullptr;
        }
    }

    bool created = XeLLProxy::CreateContext(dev);
    {
        std::scoped_lock lock(g_mutex);
        if (created && XeLLProxy::Context() != nullptr)
        {
            g_ownsXeLLContext = true;
            g_lastSeenXellCtx = XeLLProxy::Context();
            g_xellSleepModeSet = false;
            g_xellFrameStarted = false;
            dev->Release();
            return g_lastSeenXellCtx;
        }
        else
        {
            g_xellFailedDevice = dev;
        }
    }

    dev->Release();
    return nullptr;
}
} // namespace

void LowLatency::OnPrePresentDx11()
{
    std::scoped_lock lock(g_mutex);
    g_prePresentNs = FrameLimit::get_timestamp();
}

void LowLatency::OnPostPresentDx11(ID3D11Device* device, IDXGISwapChain* swapchain, bool fgActive)
{
    if (State::Instance().reflexLimitsFps)
    {
        std::scoped_lock lock(g_mutex);
        g_stats.backend = LowLatencyBackend::ExternalReflex;
        g_stats.jitActive = false;
        g_stats.lastWaitMs = 0.0f;
        g_stats.lastJitSleepMs = 0.0f;
        return;
    }

    int64_t presentWaitNs = 0;
    {
        std::scoped_lock lock(g_mutex);
        uint64_t now = FrameLimit::get_timestamp();
        if (g_prePresentNs > 0 && now > g_prePresentNs)
            presentWaitNs = static_cast<int64_t>(now - g_prePresentNs);
    }

    const int mode = std::clamp(Config::Instance()->LowLatencyMode.value_or_default(), 0, 2);
    const uint32_t fgMult = GetFgMultiplier(fgActive);

    if (device != nullptr)
    {
        bool needApply = false;
        bool needRestore = false;
        UINT restoreValue = 3;

        {
            std::scoped_lock lock(g_mutex);
            if (mode >= 1 && (g_lastDx11Device != device || !g_dx11LatencyApplied))
                needApply = true;
            else if (mode == 0 && g_dx11LatencyApplied && g_lastDx11Device == device)
            {
                needRestore = true;
                restoreValue = g_savedDx11Latency > 0 ? g_savedDx11Latency : 3;
            }
        }

        if (needApply)
        {
            IDXGIDevice1* dxgiDev = nullptr;
            if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&dxgiDev))) && dxgiDev != nullptr)
            {
                UINT origLatency = 3;
                if (FAILED(dxgiDev->GetMaximumFrameLatency(&origLatency)) || origLatency == 0)
                    origLatency = 3;
                dxgiDev->SetMaximumFrameLatency(1);
                dxgiDev->Release();

                std::scoped_lock lock(g_mutex);
                g_savedDx11Latency = origLatency;
                g_lastDx11Device = device;
                g_dx11LatencyApplied = true;
            }
        }
        else if (needRestore)
        {
            IDXGIDevice1* dxgiDev = nullptr;
            if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&dxgiDev))) && dxgiDev != nullptr)
            {
                dxgiDev->SetMaximumFrameLatency(restoreValue);
                dxgiDev->Release();
            }

            std::scoped_lock lock(g_mutex);
            g_dx11LatencyApplied = false;
        }
    }

    if (swapchain != nullptr && mode >= 1)
    {
        bool checkWaitable = false;
        {
            std::scoped_lock lock(g_mutex);
            checkWaitable = (g_lastWaitableSc != swapchain);
        }

        if (checkWaitable)
        {
            DXGI_SWAP_CHAIN_DESC scDesc {};
            if (SUCCEEDED(swapchain->GetDesc(&scDesc)) &&
                (scDesc.Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) != 0)
            {
                IDXGISwapChain2* sc2 = nullptr;
                if (SUCCEEDED(swapchain->QueryInterface(IID_PPV_ARGS(&sc2))) && sc2 != nullptr)
                {
                    sc2->SetMaximumFrameLatency(1);
                    sc2->Release();
                }
            }

            std::scoped_lock lock(g_mutex);
            g_lastWaitableSc = swapchain;
        }
    }

    if (mode == 0)
    {
        {
            std::scoped_lock lock(g_mutex);
            g_stats.backend = LowLatencyBackend::Off;
            g_stats.jitActive = false;
        }
        ApplyUnifiedPostPresentSleep(0, false, fgActive, fgMult);
        return;
    }

    {
        std::scoped_lock lock(g_mutex);
        g_stats.backend = LowLatencyBackend::Dx11QueueCap;
    }
    ApplyUnifiedPostPresentSleep(presentWaitNs, mode == 2, fgActive, fgMult);
}

void LowLatency::OnPrePresentDx12(ID3D12CommandQueue* cq, bool fgActive)
{
    (void) fgActive;
    {
        std::scoped_lock lock(g_mutex);
        g_prePresentNs = FrameLimit::get_timestamp();
    }

    if (State::Instance().reflexLimitsFps)
        return;

    if (auto ctx = TryGetActiveXeLLContext(cq); ctx != nullptr)
    {
        uint32_t frameId = 0;
        bool frameStarted = false;
        {
            std::scoped_lock lock(g_mutex);
            frameStarted = g_xellFrameStarted;
            frameId = g_xellFrameId;
        }

        if (frameStarted && XeLLProxy::AddMarkerData() != nullptr)
        {
            XeLLProxy::AddMarkerData()(ctx, frameId, XELL_SIMULATION_END);
            XeLLProxy::AddMarkerData()(ctx, frameId, XELL_RENDERSUBMIT_END);
            XeLLProxy::AddMarkerData()(ctx, frameId, XELL_PRESENT_START);
        }
    }
}

void LowLatency::OnPostPresentDx12(ID3D12CommandQueue* cq, bool fgActive)
{
    if (State::Instance().reflexLimitsFps)
    {
        std::scoped_lock lock(g_mutex);
        g_stats.backend = LowLatencyBackend::ExternalReflex;
        g_stats.jitActive = false;
        g_stats.lastWaitMs = 0.0f;
        g_stats.lastJitSleepMs = 0.0f;
        return;
    }

    int64_t presentCallNs = 0;
    {
        std::scoped_lock lock(g_mutex);
        uint64_t now = FrameLimit::get_timestamp();
        if (g_prePresentNs > 0 && now > g_prePresentNs)
            presentCallNs = static_cast<int64_t>(now - g_prePresentNs);
    }

    const int mode = std::clamp(Config::Instance()->LowLatencyMode.value_or_default(), 0, 2);
    const uint32_t fgMult = GetFgMultiplier(fgActive);

    if (mode == 0)
    {
        bool disableOwnXeLL = false;
        {
            std::scoped_lock lock(g_mutex);
            disableOwnXeLL = (g_ownsXeLLContext && XeLLProxy::Context() != nullptr && g_xellSleepModeSet &&
                              g_lastXellLowLatency);
            g_xellFrameStarted = false;
            g_stats.backend = LowLatencyBackend::Off;
            g_stats.jitActive = false;
        }

        if (disableOwnXeLL && XeLLProxy::SetSleepMode() != nullptr)
        {
            xell_sleep_params_t sleepParams {};
            sleepParams.bLowLatencyMode = 0;
            sleepParams.bLowLatencyBoost = 0;
            sleepParams.minimumIntervalUs = 0;
            XeLLProxy::SetSleepMode()(XeLLProxy::Context(), &sleepParams);

            std::scoped_lock lock(g_mutex);
            g_lastXellLowLatency = false;
            g_lastXellMinIntervalUs = 0;
        }

        ApplyUnifiedPostPresentSleep(0, false, fgActive, fgMult);
        return;
    }

    // Path 1: Native Intel XeLL (auto-used on DX12 when supported)
    if (auto ctx = TryGetActiveXeLLContext(cq); ctx != nullptr && XeLLProxy::SetSleepMode() != nullptr &&
                                                XeLLProxy::Sleep() != nullptr && XeLLProxy::AddMarkerData() != nullptr)
    {
        float fpsCap = LosslessSync::GetEffectiveFpsCap(Config::Instance()->FramerateLimit.value_or_default());
        uint32_t minIntervalUs = (fpsCap > 0.0f) ? static_cast<uint32_t>(std::round(1'000'000.0f / fpsCap)) : 0u;

        bool needSetMode = false;
        uint32_t prevFrameId = 0;
        bool wasStarted = false;
        uint32_t nextFrameId = 1;

        {
            std::scoped_lock lock(g_mutex);
            needSetMode = (!g_xellSleepModeSet || !g_lastXellLowLatency || g_lastXellMinIntervalUs != minIntervalUs);
            wasStarted = g_xellFrameStarted;
            prevFrameId = g_xellFrameId;
            if (wasStarted)
                g_xellFrameId++;
            if (g_xellFrameId == 0)
                g_xellFrameId = 1;
            nextFrameId = g_xellFrameId;
        }

        if (needSetMode)
        {
            xell_sleep_params_t sleepParams {};
            sleepParams.bLowLatencyMode = 1;
            sleepParams.bLowLatencyBoost = 0;
            sleepParams.minimumIntervalUs = minIntervalUs;
            if (XeLLProxy::SetSleepMode()(ctx, &sleepParams) == XELL_RESULT_SUCCESS)
            {
                std::scoped_lock lock(g_mutex);
                g_xellSleepModeSet = true;
                g_lastXellLowLatency = true;
                g_lastXellMinIntervalUs = minIntervalUs;
            }
        }

        if (wasStarted)
            XeLLProxy::AddMarkerData()(ctx, prevFrameId, XELL_PRESENT_END);

        XeLLProxy::Sleep()(ctx, nextFrameId);
        XeLLProxy::AddMarkerData()(ctx, nextFrameId, XELL_SIMULATION_START);
        XeLLProxy::AddMarkerData()(ctx, nextFrameId, XELL_INPUT_SAMPLE);
        XeLLProxy::AddMarkerData()(ctx, nextFrameId, XELL_RENDERSUBMIT_START);

        {
            std::scoped_lock lock(g_mutex);
            g_xellFrameStarted = true;
            g_stats.backend = LowLatencyBackend::XeLL;
            g_stats.jitActive = false;
            g_stats.lastWaitMs = static_cast<float>(presentCallNs) / 1'000'000.0f;
            g_stats.lastJitSleepMs = 0.0f;
        }
        return;
    }

    // Path 2: DX12 GPU Fence Queue Cap (1 frame in flight) + Optional Ultra JIT Pacing
    {
        std::scoped_lock lock(g_mutex);
        g_xellFrameStarted = false;
    }

    int64_t fenceWaitNs = 0;
    if (cq != nullptr)
    {
        ID3D12Device* dev = nullptr;
        if (SUCCEEDED(cq->GetDevice(IID_PPV_ARGS(&dev))) && dev != nullptr)
        {
            ID3D12Fence* fenceToUse = nullptr;
            HANDLE eventToUse = nullptr;
            UINT64 waitTarget = 0;
            bool shouldWait = false;
            bool fenceOk = false;

            {
                std::scoped_lock lock(g_mutex);
                if (g_fenceDevice != dev || g_fence == nullptr)
                {
                    if (g_fence != nullptr)
                    {
                        g_fence->Release();
                        g_fence = nullptr;
                    }
                    g_fenceValue = 0;
                    g_fenceBroken = false;
                    g_fenceDevice = dev;

                    if (FAILED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence))))
                    {
                        g_fence = nullptr;
                        g_fenceBroken = true;
                    }

                    if (g_fenceEvent == nullptr)
                        g_fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
                }

                fenceToUse = g_fence;
                eventToUse = g_fenceEvent;
                fenceOk = (fenceToUse != nullptr && eventToUse != nullptr && !g_fenceBroken);
                waitTarget = g_fenceValue;
                shouldWait = fenceOk && (waitTarget > 0);
            }

            dev->Release();

            if (shouldWait && fenceToUse->GetCompletedValue() < waitTarget)
            {
                uint64_t wStart = FrameLimit::get_timestamp();
                if (SUCCEEDED(fenceToUse->SetEventOnCompletion(waitTarget, eventToUse)))
                    WaitForSingleObject(eventToUse, 200);
                uint64_t wEnd = FrameLimit::get_timestamp();
                if (wEnd > wStart)
                    fenceWaitNs = static_cast<int64_t>(wEnd - wStart);
            }

            if (fenceOk)
            {
                UINT64 nextSignal = 0;
                {
                    std::scoped_lock lock(g_mutex);
                    nextSignal = ++g_fenceValue;
                }
                if (FAILED(cq->Signal(fenceToUse, nextSignal)))
                {
                    std::scoped_lock lock(g_mutex);
                    g_fenceBroken = true;
                }
            }
        }
    }

    {
        std::scoped_lock lock(g_mutex);
        g_stats.backend = LowLatencyBackend::Dx12Fence;
    }
    ApplyUnifiedPostPresentSleep(presentCallNs + fenceWaitNs, mode == 2, fgActive, fgMult);
}

void LowLatency::OnPrePresentVk()
{
    std::scoped_lock lock(g_mutex);
    g_prePresentNs = FrameLimit::get_timestamp();
}

void LowLatency::OnPostPresentVk()
{
    if (State::Instance().reflexLimitsFps)
    {
        std::scoped_lock lock(g_mutex);
        g_stats.backend = LowLatencyBackend::ExternalReflex;
        g_stats.jitActive = false;
        g_stats.lastWaitMs = 0.0f;
        g_stats.lastJitSleepMs = 0.0f;
        return;
    }

    int64_t presentCallNs = 0;
    {
        std::scoped_lock lock(g_mutex);
        uint64_t now = FrameLimit::get_timestamp();
        if (g_prePresentNs > 0 && now > g_prePresentNs)
            presentCallNs = static_cast<int64_t>(now - g_prePresentNs);
    }

    const int mode = std::clamp(Config::Instance()->LowLatencyMode.value_or_default(), 0, 2);
    if (mode == 0)
    {
        {
            std::scoped_lock lock(g_mutex);
            g_stats.backend = LowLatencyBackend::Off;
            g_stats.jitActive = false;
        }
        ApplyUnifiedPostPresentSleep(0, false, false, 2);
        return;
    }

    {
        std::scoped_lock lock(g_mutex);
        g_stats.backend = LowLatencyBackend::VulkanPacer;
    }
    ApplyUnifiedPostPresentSleep(presentCallNs, mode == 2, false, 2);
}

void LowLatency::OnSwapchainResize()
{
    std::scoped_lock lock(g_mutex);
    ResetPacingTimingLocked();
}

void LowLatency::OnSwapchainRelease()
{
    bool destroyOwnXeLL = false;
    {
        std::scoped_lock lock(g_mutex);
        ResetPacingTimingLocked();

        if (g_fence != nullptr)
        {
            g_fence->Release();
            g_fence = nullptr;
        }

        g_fenceDevice = nullptr;
        g_fenceValue = 0;
        g_fenceBroken = false;

        g_lastWaitableSc = nullptr;
        g_lastDx11Device = nullptr;
        g_dx11LatencyApplied = false;

        g_xellSleepModeSet = false;
        g_lastXellLowLatency = false;
        g_lastXellMinIntervalUs = 0;
        g_lastSeenXellCtx = nullptr;

        if (g_ownsXeLLContext && XeLLProxy::Context() != nullptr)
        {
            destroyOwnXeLL = true;
            g_ownsXeLLContext = false;
        }
    }

    if (destroyOwnXeLL)
        XeLLProxy::DestroyXeLLContext();
}

LowLatencyStats LowLatency::GetStats()
{
    std::scoped_lock lock(g_mutex);
    return g_stats;
}

std::string LowLatency::GetStatusString()
{
    auto stats = GetStats();
    switch (stats.backend)
    {
    case LowLatencyBackend::ExternalReflex:
        return "External Reflex / fakenvapi";
    case LowLatencyBackend::XeLL:
        return "Intel XeLL (Native)";
    case LowLatencyBackend::Dx12Fence:
        return stats.jitActive ? "DX12 Fence + Ultra JIT" : "DX12 Fence (Queue 1)";
    case LowLatencyBackend::Dx11QueueCap:
        return stats.jitActive ? "DX11 Queue 1 + Ultra JIT" : "DX11 Queue 1";
    case LowLatencyBackend::VulkanPacer:
        return stats.jitActive ? "Vulkan Ultra JIT" : "Vulkan Pacer";
    case LowLatencyBackend::Off:
    default:
        return "Off";
    }
}
