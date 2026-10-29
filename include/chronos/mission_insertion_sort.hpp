#pragma once

#include "chronos/model.hpp"

namespace chronos {

// Stable insertion sort for the small, urgent mission queue.
// Primary order is earliest deadline; equal deadlines use higher priority.
inline void insertionSortMissionsByDeadline(std::vector<Mission>& missions) {
    for (std::size_t i = 1; i < missions.size(); ++i) {
        Mission next = missions[i];
        std::size_t position = i;
        while (position > 0) {
            const Mission& previous = missions[position - 1];
            const bool nextComesFirst = next.deadline < previous.deadline ||
                (next.deadline == previous.deadline && next.priority > previous.priority);
            if (!nextComesFirst) break;
            missions[position] = previous;
            --position;
        }
        missions[position] = next;
    }
}

} // namespace chronos
