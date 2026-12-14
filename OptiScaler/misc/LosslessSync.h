// OptiScaler IrisXe FPS (modified fork of OptiScaler) - Modified 2026-12-15
// Licensed under the GNU General Public License v3.0 or later. See LICENSE.
#pragma once
#include "SysUtils.h"
#include <string>

struct LosslessSyncState
{
    bool appDetected = false;     // Lossless Scaling settings window found
    bool scalingDetected = false; // Active fullscreen LosslessScaling capture/output window found
    bool active = false;          // Effective Lossless Sync engaged (Auto+scalingDetected OR Force2x/3x)
    int monitorHz = 60;
    int activeMultiplier = 2;
    float targetBaseFps = 30.0f;
};

class LosslessSync
{
  public:
    // Lightweight throttled poll (runs Win32 checks at most once per 1000ms; O(1) otherwise)
    static void Poll(bool forceNow = false);

    // Fast O(1) cached queries (safe to call every frame)
    static bool IsActive();
    static bool IsAppOrScalingDetected();
    static bool ShouldForceBorderless();
    static bool ShouldHideFpsOverlay();
    static float GetEffectiveFpsCap(float configuredFpsCap);
    static float GetEffectiveHeadroomMs(float baseHeadroomMs);
    static int GetMonitorRefreshRate();
    static int GetActiveMultiplier();
    static LosslessSyncState GetState();
    static std::string GetStatusString();
};
