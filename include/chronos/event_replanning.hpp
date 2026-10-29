#pragma once

#include "chronos/galaxy.hpp"
#include "chronos/mission_scheduler.hpp"

#include <algorithm>
#include <unordered_set>

namespace chronos {

enum class RouteEventType { BlockRoute, RestoreRoute, ChangeRouteRisk };

struct RouteEvent {
    RouteEventType type{};
    Id routeId{};
    double newRisk{};
};

struct EventResponse {
    bool applied{};
    std::vector<Id> missionsToReplan;
};

// Stores which route versions each planned mission depends on, plus an inverse
// index so an event can find only the affected missions.
class RouteDecisionIndex {
public:
    void registerPlan(const Galaxy& galaxy, const ScheduledMission& plan) {
        removePlan(plan.missionId);
        auto& versions = routeVersions_[plan.missionId];
        for (const Id routeId : plan.routeIds) {
            const Route* route = galaxy.findRoute(routeId);
            if (!route) continue;
            if (versions.contains(routeId)) continue;
            versions.emplace(routeId, route->version);
            missionsByRoute_[routeId].insert(plan.missionId);
        }
    }

    [[nodiscard]] std::vector<Id> missionsDependingOn(Id routeId) const {
        std::vector<Id> result;
        const auto it = missionsByRoute_.find(routeId);
        if (it == missionsByRoute_.end()) return result;
        result.assign(it->second.begin(), it->second.end());
        std::sort(result.begin(), result.end());
        return result;
    }

    [[nodiscard]] bool planIsCurrent(const Galaxy& galaxy, Id missionId) const {
        const auto missionIt = routeVersions_.find(missionId);
        if (missionIt == routeVersions_.end()) return false;
        for (const auto& [routeId, expectedVersion] : missionIt->second) {
            const Route* route = galaxy.findRoute(routeId);
            if (!route || !route->available || route->version != expectedVersion)
                return false;
        }
        return true;
    }

    void removePlan(Id missionId) {
        const auto it = routeVersions_.find(missionId);
        if (it == routeVersions_.end()) return;
        for (const auto& [routeId, version] : it->second) {
            (void)version;
            auto routeIt = missionsByRoute_.find(routeId);
            if (routeIt == missionsByRoute_.end()) continue;
            routeIt->second.erase(missionId);
            if (routeIt->second.empty()) missionsByRoute_.erase(routeIt);
        }
        routeVersions_.erase(it);
    }

private:
    std::unordered_map<Id, std::unordered_map<Id, std::uint64_t>> routeVersions_;
    std::unordered_map<Id, std::unordered_set<Id>> missionsByRoute_;
};

// Applies a route event and reports plans that depend on the changed route.
// The caller can rerun the scheduler for just these mission IDs.
[[nodiscard]] inline EventResponse applyRouteEvent(
    Galaxy& galaxy, RouteDecisionIndex& decisions, const RouteEvent& event) {
    EventResponse response;
    const Route* current = galaxy.findRoute(event.routeId);
    if (!current) return response;
    response.missionsToReplan = decisions.missionsDependingOn(event.routeId);

    switch (event.type) {
    case RouteEventType::BlockRoute:
        response.applied = galaxy.setRouteAvailability(event.routeId, false);
        break;
    case RouteEventType::RestoreRoute:
        response.applied = galaxy.setRouteAvailability(event.routeId, true);
        break;
    case RouteEventType::ChangeRouteRisk:
        if (event.newRisk < 0.0 || event.newRisk > 1.0) return {};
        {
            Route replacement = *current;
            replacement.risk = event.newRisk;
            response.applied = galaxy.updateRoute(event.routeId, replacement);
        }
        break;
    }
    return response;
}

} // namespace chronos
