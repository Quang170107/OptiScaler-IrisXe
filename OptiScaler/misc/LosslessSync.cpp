// OptiScaler IrisXe FPS (modified fork of OptiScaler) - Modified 2026-12-15
// Licensed under the GNU General Public License v3.0 or later. See LICENSE.
#include "pch.h"
#include "LosslessSync.h"

#include <Config.h>
#include <algorithm>
#include <cstdio>
#include <mutex>

namespace
{
std::mutex g_lsMutex;

bool g_appDetected = false;
bool g_scalingDetected = false;
int g_monitorHz = 60;
ULONGLONG g_lastWindowPollMs = 0;
ULONGLONG g_lastHzPollMs = 0;

LosslessSyncState BuildEffectiveStateLocked()
{
    LosslessSyncState s {};
    s.appDetected = g_appDetected;
    s.scalingDetected = g_scalingDetected;
    s.monitorHz = g_monitorHz > 0 ? g_monitorHz : 60;

    const int mode = std::clamp(Config::Instance()->LosslessSyncMode.value_or_default(), 0, 3);
    if (mode == 2)
    {
        s.active = true;
        s.activeMultiplier = 2;
    }
    else if (mode == 3)
    {
        s.active = true;
        s.activeMultiplier = 3;
    }
    else if (mode == 1)
    {
        s.activeMultiplier = std::clamp(Config::Instance()->LosslessMultiplier.value_or_default(), 2, 4);
        s.active = g_scalingDetected;
    }
    else
    {
        s.activeMultiplier = std::clamp(Config::Instance()->LosslessMultiplier.value_or_default(), 2, 4);
        s.active = false;
    }

    s.targetBaseFps = static_cast<float>(s.monitorHz) / static_cast<float>(s.activeMultiplier);
    return s;
}
} // namespace

void LosslessSync::Poll(bool forceNow)
{
    const ULONGLONG nowMs = GetTickCount64();
    bool needWindowPoll = false;
    bool needHzPoll = false;

    {
        std::scoped_lock lock(g_lsMutex);
        needWindowPoll = forceNow || g_lastWindowPollMs == 0 || (nowMs - g_lastWindowPollMs >= 1000ULL);
        needHzPoll = forceNow || g_lastHzPollMs == 0 || (nowMs - g_lastHzPollMs >= 5000ULL);
        if (needWindowPoll)
            g_lastWindowPollMs = nowMs;
        if (needHzPoll)
            g_lastHzPollMs = nowMs;
    }

    if (!needWindowPoll && !needHzPoll)
        return;

    bool scalingDetected = false;
    bool appDetected = false;
    if (needWindowPoll)
    {
        HWND scaleWnd = FindWindowW(L"LosslessScaling", nullptr);
        if (scaleWnd != nullptr && IsWindowVisible(scaleWnd) != FALSE)
        {
            RECT rc {};
            if (GetWindowRect(scaleWnd, &rc) && (rc.right - rc.left) >= 640 && (rc.bottom - rc.top) >= 480)
                scalingDetected = true;
        }

        HWND appWnd = FindWindowW(nullptr, L"Lossless Scaling");
        appDetected = (appWnd != nullptr) || scalingDetected;
    }

    int monitorHz = 0;
    if (needHzPoll)
    {
        DEVMODEW dm {};
        dm.dmSize = sizeof(dm);
        if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency >= 30 &&
            dm.dmDisplayFrequency <= 500)
        {
            monitorHz = static_cast<int>(dm.dmDisplayFrequency);
        }
        else
        {
            monitorHz = 60;
        }
    }

    {
        std::scoped_lock lock(g_lsMutex);
        if (needWindowPoll)
        {
            g_scalingDetected = scalingDetected;
            g_appDetected = appDetected;
        }
        if (needHzPoll && monitorHz > 0)
        {
            g_monitorHz = monitorHz;
        }
    }
}

LosslessSyncState LosslessSync::GetState()
{
    std::scoped_lock lock(g_lsMutex);
    return BuildEffectiveStateLocked();
}

bool LosslessSync::IsActive() { return GetState().active; }

bool LosslessSync::IsAppOrScalingDetected()
{
    std::scoped_lock lock(g_lsMutex);
    return g_appDetected || g_scalingDetected;
}

bool LosslessSync::ShouldForceBorderless()
{
    if (!Config::Instance()->LosslessForceBorderless.value_or_default())
        return false;

    const int mode = std::clamp(Config::Instance()->LosslessSyncMode.value_or_default(), 0, 3);
    if (mode == 2 || mode == 3)
        return true;

    if (mode == 1)
    {
        std::scoped_lock lock(g_lsMutex);
        return g_appDetected || g_scalingDetected;
    }

    return false;
}

bool LosslessSync::ShouldHideFpsOverlay()
{
    return IsActive() && Config::Instance()->LosslessAutoHideOverlay.value_or_default();
}

float LosslessSync::GetEffectiveFpsCap(float configuredFpsCap)
{
    auto s = GetState();
    if (!s.active)
        return configuredFpsCap;

    return s.targetBaseFps;
}

float LosslessSync::GetEffectiveHeadroomMs(float baseHeadroomMs)
{
    if (!IsActive())
        return baseHeadroomMs;

    float lsHeadroom = std::clamp(Config::Instance()->LosslessGpuHeadroomMs.value_or_default(), 1.0f, 6.0f);
    return std::max(baseHeadroomMs, lsHeadroom);
}

int LosslessSync::GetMonitorRefreshRate() { return GetState().monitorHz; }

int LosslessSync::GetActiveMultiplier() { return GetState().activeMultiplier; }

std::string LosslessSync::GetStatusString()
{
    const int mode = std::clamp(Config::Instance()->LosslessSyncMode.value_or_default(), 0, 3);
    if (mode == 0)
        return "Off";

    auto s = GetState();
    char buf[128] {};
    if (s.active)
    {
        std::snprintf(buf, sizeof(buf), "ACTIVE (%dx -> %.0f FPS @ %dHz)", s.activeMultiplier, s.targetBaseFps,
                      s.monitorHz);
    }
    else if (s.appDetected)
    {
        std::snprintf(buf, sizeof(buf), "Standby (LS app detected -> %.0f FPS on %dx)", s.targetBaseFps,
                      s.activeMultiplier);
    }
    else
    {
        std::snprintf(buf, sizeof(buf), "Waiting (%dHz -> %.0f FPS on %dx)", s.monitorHz, s.targetBaseFps,
                      s.activeMultiplier);
    }
    return std::string(buf);
}
