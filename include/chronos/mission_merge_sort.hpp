#pragma once

#include "chronos/model.hpp"

namespace chronos {
namespace detail {
inline bool missionDeadlineBefore(const Mission& left, const Mission& right) {
    if (left.deadline != right.deadline) return left.deadline < right.deadline;
    return left.priority > right.priority;
}

inline void mergeMissionRange(std::vector<Mission>& missions,
                              std::vector<Mission>& temporary,
                              std::size_t first, std::size_t middle,
                              std::size_t last) {
    std::size_t left = first;
    std::size_t right = middle;
    std::size_t output = first;
    while (left < middle && right < last) {
        if (missionDeadlineBefore(missions[right], missions[left]))
            temporary[output++] = missions[right++];
        else
            temporary[output++] = missions[left++];
    }
    while (left < middle) temporary[output++] = missions[left++];
    while (right < last) temporary[output++] = missions[right++];
    for (std::size_t i = first; i < last; ++i) missions[i] = temporary[i];
}

inline void mergeSortMissionRange(std::vector<Mission>& missions,
                                  std::vector<Mission>& temporary,
                                  std::size_t first, std::size_t last) {
    if (last - first < 2) return;
    const std::size_t middle = first + (last - first) / 2;
    mergeSortMissionRange(missions, temporary, first, middle);
    mergeSortMissionRange(missions, temporary, middle, last);
    mergeMissionRange(missions, temporary, first, middle, last);
}
} // namespace detail

// Stable O(n log n) ordering for larger mission queues; uses O(n) temporary
// storage. The ordering matches insertionSortMissionsByDeadline.
inline void mergeSortMissionsByDeadline(std::vector<Mission>& missions) {
    std::vector<Mission> temporary(missions.size());
    detail::mergeSortMissionRange(missions, temporary, 0, missions.size());
}

} // namespace chronos
