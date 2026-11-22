#pragma once
#include <cstdint>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#elif defined(__linux__) || defined(__APPLE__)
#include <sys/resource.h>
#endif
namespace chronos {
// Process-lifetime peak resident memory; zero explicitly means unavailable.
inline std::uint64_t peakResidentBytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS info{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(),&info,sizeof(info)))
        return static_cast<std::uint64_t>(info.PeakWorkingSetSize);
#elif defined(__linux__) || defined(__APPLE__)
    rusage usage{};
    if (getrusage(RUSAGE_SELF,&usage)==0) {
#ifdef __APPLE__
        return static_cast<std::uint64_t>(usage.ru_maxrss);
#else
        return static_cast<std::uint64_t>(usage.ru_maxrss)*1024;
#endif
    }
#endif
    return 0;
}
} // namespace chronos
