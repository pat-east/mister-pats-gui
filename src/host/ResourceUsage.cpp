#include "ResourceUsage.h"

#include <cstdio>
#include <cstring>

bool ResourceUsage::sample(Sample &out) {
    unsigned long long user = 0, nice = 0, system = 0, idle = 0, iowait = 0, irq = 0, softirq = 0, steal = 0;
    if (FILE *f = std::fopen("/proc/stat", "r")) {
        const int n = std::fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &user, &nice, &system, &idle, &iowait, &irq, &softirq, &steal);
        std::fclose(f);
        if (n < 4) return false;
    } else {
        return false;
    }
    const unsigned long long idleAll = idle + iowait;
    const unsigned long long total = user + nice + system + idleAll + irq + softirq + steal;
    out.cpuPercent = 0;
    if (lastTotal_ != 0 && total > lastTotal_) {
        const unsigned long long dTotal = total - lastTotal_, dIdle = idleAll - lastIdle_;
        out.cpuPercent = int(100 * (dTotal - (dIdle > dTotal ? dTotal : dIdle)) / dTotal);
    }
    lastTotal_ = total;
    lastIdle_ = idleAll;

    long totalKb = 0, availableKb = -1, freeKb = 0, buffersKb = 0, cachedKb = 0;
    FILE *m = std::fopen("/proc/meminfo", "r");
    if (!m) return false;
    char line[128];
    while (std::fgets(line, sizeof(line), m)) {
        long v = 0;
        if (std::sscanf(line, "MemTotal: %ld", &v) == 1) totalKb = v;
        else if (std::sscanf(line, "MemAvailable: %ld", &v) == 1) availableKb = v;
        else if (std::sscanf(line, "MemFree: %ld", &v) == 1) freeKb = v;
        else if (std::sscanf(line, "Buffers: %ld", &v) == 1) buffersKb = v;
        else if (std::sscanf(line, "Cached: %ld", &v) == 1) cachedKb = v;
    }
    std::fclose(m);
    if (totalKb <= 0) return false;
    if (availableKb < 0) availableKb = freeKb + buffersKb + cachedKb;   // old kernels have no MemAvailable
    const long usedKb = totalKb - availableKb;
    out.ramTotalMb = totalKb / 1024;
    out.ramUsedMb = usedKb / 1024;
    out.ramPercent = int(100L * usedKb / totalKb);
    return true;
}
