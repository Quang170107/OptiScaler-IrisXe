#include "pch.h"
#include "FrameLimit.h"
#include "LosslessSync.h"

#include "Config.h"
#include <immintrin.h>
// #include "hooks/D3D11Hooks.h"

uint64_t FrameLimit::get_timestamp()
{
    static const uint64_t freq = []() -> uint64_t
    {
        LARGE_INTEGER f {};
        QueryPerformanceFrequency(&f);
        return f.QuadPart > 0 ? static_cast<uint64_t>(f.QuadPart) : 10'000'000ULL;
    }();

    LARGE_INTEGER counter {};
    QueryPerformanceCounter(&counter);
    const uint64_t ticks = static_cast<uint64_t>(counter.QuadPart);
    return (ticks / freq) * 1'000'000'000ULL + ((ticks % freq) * 1'000'000'000ULL) / freq;
}

// https://learn.microsoft.com/en-us/windows/win32/sync/using-waitable-timer-objects
inline int FrameLimit::timer_sleep(int64_t hundred_ns)
{
    static HANDLE timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    LARGE_INTEGER due_time;

    due_time.QuadPart = -hundred_ns;

    if (!timer)
        return 1;

    if (!SetWaitableTimerEx(timer, &due_time, 0, NULL, NULL, NULL, 0))
        return 2;

    if (WaitForSingleObject(timer, INFINITE) != WAIT_OBJECT_0)
        return 3;

    return 0;
};

inline int FrameLimit::busywait_sleep(int64_t ns)
{
    auto current_time = get_timestamp();
    auto wait_until = current_time + ns;
    while (current_time < wait_until)
    {
        _mm_pause();
        current_time = get_timestamp();
    }
    return 0;
}

int FrameLimit::combined_sleep(int64_t ns)
{
    constexpr int64_t busywait_threshold = 500'000; // 0.5ms (tuned for laptop shared TDP)
    int status {};
    auto current_time = get_timestamp();
    if (ns <= busywait_threshold)
        status = busywait_sleep(ns);
    else
        status = timer_sleep((ns - busywait_threshold) / 100);

    // Busy wait also covers a failed timer
    if (int64_t sleep_deviation = ns - (get_timestamp() - current_time); sleep_deviation > 0)
        busywait_sleep(sleep_deviation);

    return status;
}

int64_t FrameLimit::compute_cap_sleep_ns(bool fgActive, uint64_t nowNs, uint32_t fgMultiplier)
{
    auto fpsCap = LosslessSync::GetEffectiveFpsCap(Config::Instance()->FramerateLimit.value_or_default());
    if (fpsCap <= 0.0f)
    {
        next_deadline_ns = 0;
        last_interval_ns = 0;
        return 0;
    }

    uint64_t interval_ns =
        static_cast<uint64_t>(std::clamp(1'000'000'000.0 / static_cast<double>(fpsCap), 1'000.0, 100'000'000'000.0));

    if (fgActive)
        interval_ns *= std::max(2u, fgMultiplier);

    last_interval_ns = interval_ns;

    if (next_deadline_ns == 0)
    {
        next_deadline_ns = nowNs;
        return 0;
    }

    const uint64_t target_ns = next_deadline_ns + interval_ns;
    if (nowNs < target_ns)
        return static_cast<int64_t>(target_ns - nowNs);

    return 0;
}

void FrameLimit::mark_frame_end(uint64_t nowNs)
{
    previous_frame_time = nowNs;

    if (next_deadline_ns == 0 || last_interval_ns == 0)
    {
        next_deadline_ns = nowNs;
        return;
    }

    next_deadline_ns += last_interval_ns;
    if (nowNs > next_deadline_ns + last_interval_ns || next_deadline_ns > nowNs + last_interval_ns)
        next_deadline_ns = nowNs;
}

void FrameLimit::sleep(bool fgActive)
{
    if (auto fpsCap = LosslessSync::GetEffectiveFpsCap(Config::Instance()->FramerateLimit.value_or_default());
        fpsCap > 0.0f)
    {
        uint64_t current_time = get_timestamp();
        int64_t sleepNs = compute_cap_sleep_ns(fgActive, current_time, 2);
        if (sleepNs > 0)
        {
            static bool errorLogged = false;

            if (auto res = combined_sleep(sleepNs); res && !errorLogged)
            {
                LOG_ERROR("Sleep command failed: {}", res);
                errorLogged = true;
            }
        }
        mark_frame_end(get_timestamp());
    }
}
