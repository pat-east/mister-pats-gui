#pragma once

// CPU load and memory in use of the whole device, for the footer in developer mode. Reads /proc/stat and /proc/meminfo
// (both in memory, nothing on the SD card); the load is the change since the previous sample() call.

class ResourceUsage {
public:
    struct Sample {
        int cpuPercent = 0;                 // 0..100, all cores together
        int ramPercent = 0;                 // memory in use, 0..100
        long ramUsedMb = 0, ramTotalMb = 0;
    };
    // False when /proc cannot be read. The first call reports 0 % CPU (there is no earlier sample).
    bool sample(Sample &out);

private:
    unsigned long long lastTotal_ = 0, lastIdle_ = 0;
};
