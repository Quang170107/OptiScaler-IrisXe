#pragma once
#include "SysUtils.h"

class FrameLimit
{
    static int timer_sleep(int64_t hundred_ns);
    static int busywait_sleep(int64_t ns);

    inline static uint64_t previous_frame_time = 0;
    inline static uint64_t next_deadline_ns = 0;
    inline static uint64_t last_interval_ns = 0;

  public:
    static uint64_t get_timestamp();
    static int combined_sleep(int64_t ns);
    static int64_t compute_cap_sleep_ns(bool fgActive, uint64_t nowNs, uint32_t fgMultiplier = 2);
    static void mark_frame_end(uint64_t nowNs);
    static void sleep(bool fgActive);
};
