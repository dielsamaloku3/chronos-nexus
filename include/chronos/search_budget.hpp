#pragma once
#include "chronos/process_metrics.hpp"
#include <chrono>
#include <limits>
#include <string>
namespace chronos {
struct SearchBudget {
    std::uint64_t maxNodes{std::numeric_limits<std::uint64_t>::max()};
    std::uint64_t maxCandidates{std::numeric_limits<std::uint64_t>::max()};
    std::uint64_t memoryBytes{std::numeric_limits<std::uint64_t>::max()};
    std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::time_point::max()};
    std::uint64_t nodes{};
    std::uint64_t candidates{};
    std::string stopReason;
    bool check() {
        if (!stopReason.empty()) return false;
        if (std::chrono::steady_clock::now() >= deadline) stopReason="time";
        else if (memoryBytes != std::numeric_limits<std::uint64_t>::max()) {
            const auto peak=peakResidentBytes();
            if (peak && peak >= memoryBytes) stopReason="memory";
        }
        return stopReason.empty();
    }
    bool node() {
        if (!stopReason.empty()) return false;
        if (nodes>=maxNodes) { stopReason="nodes"; return false; }
        if (nodes%256==0 && !check()) return false;
        ++nodes; return true;
    }
    bool candidate() {
        if (!check()) return false;
        if (candidates>=maxCandidates) { stopReason="candidates"; return false; }
        ++candidates; return true;
    }
};
} // namespace chronos
