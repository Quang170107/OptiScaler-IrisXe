#include "pch.h"
#include "UpscalerTime_Dx11.h"

#include <Config.h>
#include <State.h>
#include <menu/menu_overlay_base.h>

#include <atomic>

static std::atomic<bool> s_dx11QueryActive { false };

static bool ShouldMeasureUpscalerTime()
{
    auto cfg = Config::Instance();
    return MenuOverlayBase::IsVisible() ||
           (cfg->ShowFps.value_or_default() && cfg->FpsOverlayType.value_or_default() >= FpsOverlay_Full);
}

void UpscalerTimeDx11::Init(ID3D11Device* device)
{
    // Create Disjoint Query
    D3D11_QUERY_DESC disjointQueryDesc = {};
    disjointQueryDesc.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;

    // Create Timestamp Queries
    D3D11_QUERY_DESC timestampQueryDesc = {};
    timestampQueryDesc.Query = D3D11_QUERY_TIMESTAMP;

    for (int i = 0; i < QUERY_BUFFER_COUNT; i++)
    {
        device->CreateQuery(&disjointQueryDesc, &_disjointQueries[i]);
        device->CreateQuery(&timestampQueryDesc, &_startQueries[i]);
        device->CreateQuery(&timestampQueryDesc, &_endQueries[i]);
    }
}

void UpscalerTimeDx11::UpscaleStart(ID3D11DeviceContext* devieContext)
{
    _previousFrameIndex = (_currentFrameIndex + QUERY_BUFFER_COUNT - 2) % QUERY_BUFFER_COUNT;

    const bool active = ShouldMeasureUpscalerTime() && _disjointQueries[_currentFrameIndex] != nullptr;
    s_dx11QueryActive.store(active, std::memory_order_relaxed);
    if (!active)
        return;

    // Record the queries in the current frame
    devieContext->Begin(_disjointQueries[_currentFrameIndex]);
    devieContext->End(_startQueries[_currentFrameIndex]);
}

void UpscalerTimeDx11::UpscaleEnd(ID3D11DeviceContext* devieContext)
{
    if (!s_dx11QueryActive.exchange(false, std::memory_order_relaxed))
        return;

    devieContext->End(_endQueries[_currentFrameIndex]);
    devieContext->End(_disjointQueries[_currentFrameIndex]);

    _dx11UpscaleTrig[_currentFrameIndex] = true;
}

void UpscalerTimeDx11::ReadUpscalingTime(ID3D11DeviceContext* devieContext)
{
    if (_dx11UpscaleTrig[_previousFrameIndex] && _disjointQueries[_previousFrameIndex] != nullptr)
    {
        _dx11UpscaleTrig[_previousFrameIndex] = false;

        // Retrieve the results from the previous frame without flushing the command buffer
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjointData;
        if (devieContext->GetData(_disjointQueries[_previousFrameIndex], &disjointData, sizeof(disjointData),
                                  D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK)
        {
            if (!disjointData.Disjoint && disjointData.Frequency > 0)
            {
                UINT64 startTime = 0, endTime = 0;
                if (devieContext->GetData(_startQueries[_previousFrameIndex], &startTime, sizeof(UINT64),
                                          D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
                    devieContext->GetData(_endQueries[_previousFrameIndex], &endTime, sizeof(UINT64),
                                          D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK)
                {
                    double elapsedTimeMs =
                        (endTime - startTime) / static_cast<double>(disjointData.Frequency) * 1000.0;

                    // filter out posibly wrong measured high values
                    if (elapsedTimeMs < 100.0)
                    {
                        State::Instance().frameTimeMutex.lock();
                        State::Instance().upscaleTimes.push_back(elapsedTimeMs);
                        State::Instance().upscaleTimes.pop_front();
                        State::Instance().frameTimeMutex.unlock();
                    }
                }
            }
        }
    }

    _currentFrameIndex = (_currentFrameIndex + 1) % QUERY_BUFFER_COUNT;
}
