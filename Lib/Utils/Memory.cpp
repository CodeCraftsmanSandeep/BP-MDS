#include <fstream>
#include <string>
#include <cstring>

#include "Utils.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

double get_curr_rss_mb()
{
    PROCESS_MEMORY_COUNTERS pmc;
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
    {
        return -1.0;
    }
    return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
}

double get_peak_rss_mb()
{
    PROCESS_MEMORY_COUNTERS pmc;
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
    {
        return -1.0;
    }
    return static_cast<double>(pmc.PeakWorkingSetSize) / (1024.0 * 1024.0);
}
#else
#include <sys/resource.h>

double get_curr_rss_mb() {
    char line[256];
    FILE *status_file = fopen("/proc/self/status", "r");

    if (!status_file) {
        perror("Error opening /proc/self/status");
        return -1.0;
    }

    while (fgets(line, sizeof(line), status_file)) {
        if (strncmp(line, "VmRSS:", 6) == 0) {
            long kb_value = 0;
            sscanf(line, "VmRSS:%ld", &kb_value);
            fclose(status_file);
            return kb_value / 1024.0;
        }
    }

    fclose(status_file);
    return -1.0;
}

double get_peak_rss_mb()
{
    struct rusage u;
    getrusage(RUSAGE_SELF, &u);
    return u.ru_maxrss / 1024.0;
}
#endif
