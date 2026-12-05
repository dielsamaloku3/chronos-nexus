#pragma once
#include "chronos/mission_scheduler.hpp"

namespace chronos {
struct RepairResult {
    MissionSchedule schedule;
    std::vector<Id> deferredMissionIds;
    std::vector<Id> consideredMissionIds;
};

// Stock is a snapshot at now. Restrict work to the most urgent affected missions.
// This bounds scheduler candidates, not wall-clock time or memory consumption.
inline RepairResult repairUrgentMissions(const Galaxy& galaxy,
    const std::vector<Spacecraft>& ships, std::vector<Mission> affected,
    TimePoint now, std::size_t maxMissions,
    const MissionRouteProfiles& profiles = {},
    const std::vector<ScheduledMission>& retained = {},
    std::size_t candidateShips = 0,
    std::unordered_map<Id, double>* reservedCapacity = nullptr) {
    if (!std::isfinite(now)) throw std::invalid_argument("Invalid repair time");
    struct Candidate { Mission mission; double urgency; };
    std::vector<Candidate> candidates;
    for (const auto& mission : affected) {
        const auto* planet = galaxy.findPlanet(mission.destination);
        if (!planet || !std::isfinite(mission.deadline) || !std::isfinite(mission.priority))
            throw std::invalid_argument("Invalid repair mission");
        double urgency = mission.deadline;
        const auto stock = planet->resources.find(mission.cargoType);
        if (stock != planet->resources.end()) {
            const auto& resource = stock->second;
            const double netConsumption = resource.consumptionPerDay - resource.productionPerDay;
            if (!std::isfinite(resource.stored) || resource.stored < 0 ||
                !std::isfinite(netConsumption))
                throw std::invalid_argument("Invalid repair stock");
            if (netConsumption > 0)
                urgency = std::min(urgency, now + 24.0 * resource.stored / netConsumption);
        }
        candidates.push_back({mission, urgency});
    }
    std::sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
        if (a.urgency != b.urgency) return a.urgency < b.urgency;
        if (a.mission.priority != b.mission.priority)
            return a.mission.priority > b.mission.priority;
        return a.mission.id < b.mission.id;
    });
    RepairResult result;
    std::vector<Mission> selected;
    for (const auto& candidate : candidates) {
        if (selected.size() < maxMissions) {
            selected.push_back(candidate.mission);
            result.consideredMissionIds.push_back(candidate.mission.id);
        } else result.deferredMissionIds.push_back(candidate.mission.id);
    }
    // candidateShips > 0: weighted reverse-Dijkstra nearby search (bounded per mission).
    result.schedule = candidateShips
        ? scheduleMissionsGreedy(galaxy, ships, selected, now, profiles, retained, true, true,
                                 nullptr, candidateShips, false, true, reservedCapacity)
        : scheduleMissionsGreedy(galaxy, ships, selected, now, profiles, retained, true, true,
                                 nullptr, 0, false, false, reservedCapacity);
    return result;
}
} // namespace chronos
