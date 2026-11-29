#pragma once

#include "chronos/galaxy.hpp"
#include "chronos/mission_insertion_sort.hpp"
#include "chronos/mission_merge_sort.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace chronos {

struct ScheduledMission {
    Id missionId{};
    Id spacecraftId{};
    TimePoint departure{};
    TimePoint arrival{};
    std::vector<Id> routeIds;
    double routeCost{};
    double achievedReliability{};
    std::vector<Id> cargoRouteIds;
    double cargoAmount{};
};

struct MissionSchedule {
    std::vector<ScheduledMission> assignments;
    std::vector<Id> unscheduledMissionIds;
    std::uint64_t candidateAssignmentsChecked{};
    std::uint64_t routeNodesExplored{};
    std::uint64_t routeCacheHits{};
};

struct MissionRouteProfiles {
    RouteWeights standard{.distance = 0.2, .fuel = 1.0, .time = 0.5,
                          .risk = 2.0, .unreliability = 2.0};
    RouteWeights emergencyMedical{.distance = 0.1, .fuel = 0.1, .time = 3.0,
                                  .risk = 3.0, .unreliability = 5.0};
};

namespace detail {
inline void appendRouteIds(std::vector<Id>& output, const RoutePlan& plan) {
    output.insert(output.end(), plan.routeIds.begin(), plan.routeIds.end());
}

inline bool routeHasCapacity(const Galaxy& galaxy,
                             const std::unordered_map<Id, double>& remaining,
                             const RoutePlan& plan, double cargo) {
    for (const Id routeId : plan.routeIds) {
        const auto it = remaining.find(routeId);
        if (it == remaining.end() || it->second + 1e-10 < cargo) return false;
        const Route* route = galaxy.findRoute(routeId);
        if (!route || !route->available) return false;
    }
    return true;
}

inline void reserveRouteCapacity(std::unordered_map<Id, double>& remaining,
                                 const RoutePlan& plan, double cargo) {
    for (const Id routeId : plan.routeIds) remaining[routeId] -= cargo;
}
} // namespace detail

// Earliest-deadline-first greedy scheduler. For each mission, select the
// currently available spacecraft with a feasible approach and delivery route
// and the lowest weighted travel/operating cost. This is a heuristic; it does
// not guarantee a globally optimal schedule.
[[nodiscard]] inline MissionSchedule scheduleMissionsGreedy(
    const Galaxy& galaxy, std::vector<Spacecraft> spacecraft,
    std::vector<Mission> missions, TimePoint now,
    const MissionRouteProfiles& profiles = {},
    const std::vector<ScheduledMission>& retained = {}, bool preserveMissionOrder = false,
    bool cacheDeliveryRoutes = true, SearchBudget* budget = nullptr,
    std::size_t candidateShips = 0) {
    MissionSchedule result;
    if (!std::isfinite(now))
        throw std::invalid_argument("Current time must be finite");
    std::vector<Mission> validMissions;
    validMissions.reserve(missions.size());
    for (const Mission& mission : missions) {
        if (std::isfinite(mission.cargoAmount) && mission.cargoAmount >= 0.0 &&
            std::isfinite(mission.deadline) && std::isfinite(mission.priority) &&
            std::isfinite(mission.requiredReliability) &&
            mission.requiredReliability >= 0.0 && mission.requiredReliability <= 1.0 &&
            galaxy.findPlanet(mission.origin) && galaxy.findPlanet(mission.destination)) {
            validMissions.push_back(mission);
        } else {
            result.unscheduledMissionIds.push_back(mission.id);
        }
    }
    missions = std::move(validMissions);
    if (!preserveMissionOrder) {
        if (missions.size() <= 32)
            insertionSortMissionsByDeadline(missions);
        else
            mergeSortMissionsByDeadline(missions);
    }

    std::unordered_map<Id, double> remainingRouteCapacity;
    std::unordered_map<Id,std::vector<Id>> incoming;
    std::unordered_map<Id,std::vector<std::size_t>> shipsAt;
    if(candidateShips) for(std::size_t i=0;i<spacecraft.size();++i) shipsAt[spacecraft[i].location].push_back(i);
    for (const Id planetId : galaxy.planetIds()) {
        for (const Id routeId : galaxy.outgoingRoutes(planetId)) {
            const Route* route = galaxy.findRoute(routeId);
            if (route && route->available) {
                remainingRouteCapacity.emplace(routeId, route->capacity);
                if(candidateShips) incoming[route->to].push_back(route->from);
            }
        }
    }

    for (const auto& assignment : retained) {
        for (const Id routeId : assignment.cargoRouteIds) {
            const auto route = remainingRouteCapacity.find(routeId);
            if (route != remainingRouteCapacity.end())
                route->second -= assignment.cargoAmount;
        }
    }

    for (const Mission& mission : missions) {
        std::size_t chosenShip = spacecraft.size();
        RoutePlan chosenApproach;
        RoutePlan chosenDelivery;
        TimePoint chosenDeparture{};
        TimePoint chosenArrival{};
        double chosenReliability{};
        double bestCost = std::numeric_limits<double>::infinity();
        // Capacity and mission weights stay fixed while considering this mission.
        // Clear the cache before the next mission reserves any additional cargo.
        std::unordered_map<double, RouteSearchResult> deliveryRoutesBySpeed;
        std::vector<std::size_t> candidates;
        if(candidateShips && !spacecraft.empty() && (!budget || budget->check())) {
            std::queue<Id> nearby;
            std::unordered_set<Id> visited{mission.origin};
            nearby.push(mission.origin);
            std::size_t expanded=0;
            while(!nearby.empty() && candidates.size()<candidateShips && expanded<4096) {
                if(budget && !budget->node()) break;
                const auto node=nearby.front(); nearby.pop(); ++expanded;
                ++result.routeNodesExplored;
                if(const auto at=shipsAt.find(node);at!=shipsAt.end()) {
                    for(auto i:at->second) {
                        candidates.push_back(i);
                        if(candidates.size()==candidateShips) break;
                    }
                }
                if(candidates.size()==candidateShips) break;
                if(const auto edges=incoming.find(node);edges!=incoming.end())
                    for(auto predecessor:edges->second) if(visited.insert(predecessor).second) nearby.push(predecessor);
            }
        } else if(!candidateShips) {
            candidates.resize(spacecraft.size());
            for(std::size_t i=0;i<spacecraft.size();++i) candidates[i]=i;
        }
        for (const auto i : candidates) {
            if (budget && !budget->candidate()) break;
            ++result.candidateAssignmentsChecked;
            const Spacecraft& ship = spacecraft[i];
            if (ship.destroyed ||
                (ship.capabilities & mission.requiredCapabilities) != mission.requiredCapabilities) continue;
            if (!std::isfinite(ship.speed) || ship.speed <= 0.0 || !std::isfinite(ship.cargoCapacity) || ship.cargoCapacity < 0.0 ||
                ship.cargoCapacity < mission.cargoAmount || ship.fuel < 0.0 ||
                !std::isfinite(ship.fuel) || !std::isfinite(ship.fuelCapacity) ||
                ship.fuel > ship.fuelCapacity || !std::isfinite(ship.reliability) ||
                ship.reliability < 0.0 || ship.reliability > 1.0 ||
                !std::isfinite(ship.availableAt) ||
                !std::isfinite(ship.operatingCostPerHour) ||
                ship.operatingCostPerHour < 0.0 ||
                !galaxy.findPlanet(ship.location)) continue;

            RouteWeights weights = mission.cargoType == ResourceType::Medicine
                ? profiles.emergencyMedical : profiles.standard;
            weights.time /= ship.speed;
            const auto approachResult = galaxy.shortestRoute(
                ship.location, mission.origin, weights, nullptr, 0, budget);
            result.routeNodesExplored += approachResult.nodesExplored;
            if (!approachResult.plan) continue;
            auto cached = deliveryRoutesBySpeed.find(ship.speed);
            if (!cacheDeliveryRoutes || cached == deliveryRoutesBySpeed.end()) {
                auto route = galaxy.shortestRoute(
                    mission.origin, mission.destination, weights,
                    &remainingRouteCapacity, mission.cargoAmount, budget);
                result.routeNodesExplored += route.nodesExplored;
                cached = deliveryRoutesBySpeed.insert_or_assign(ship.speed, std::move(route)).first;
            } else {
                ++result.routeCacheHits;
            }
            const auto& deliveryResult = cached->second;
            if (!deliveryResult.plan) continue;

            const RoutePlan& approach = *approachResult.plan;
            const RoutePlan& delivery = *deliveryResult.plan;
            if (!detail::routeHasCapacity(galaxy, remainingRouteCapacity,
                                          delivery, mission.cargoAmount)) continue;

            const double fuelNeeded = approach.fuel + delivery.fuel;
            const double travelHours = (approach.travelHours + delivery.travelHours) / ship.speed;
            const TimePoint departure = std::max(now, ship.availableAt);
            const TimePoint arrival = departure + travelHours;
            const double reliability = ship.reliability * approach.reliability *
                                      delivery.reliability;
            if (!std::isfinite(arrival) || fuelNeeded > ship.fuel || arrival > mission.deadline ||
                reliability < mission.requiredReliability) continue;

            const double cost = approach.weightedCost + delivery.weightedCost +
                ship.operatingCostPerHour * travelHours;
            if (cost < bestCost) {
                bestCost = cost;
                chosenShip = i;
                chosenApproach = approach;
                chosenDelivery = delivery;
                chosenDeparture = departure;
                chosenArrival = arrival;
                chosenReliability = reliability;
            }
        }

        if (chosenShip == spacecraft.size()) {
            result.unscheduledMissionIds.push_back(mission.id);
            continue;
        }

        Spacecraft& ship = spacecraft[chosenShip];
        ScheduledMission assignment;
        assignment.missionId = mission.id;
        assignment.spacecraftId = ship.id;
        assignment.departure = chosenDeparture;
        assignment.arrival = chosenArrival;
        assignment.routeCost = bestCost;
        assignment.achievedReliability = chosenReliability;
        detail::appendRouteIds(assignment.routeIds, chosenApproach);
        detail::appendRouteIds(assignment.routeIds, chosenDelivery);
        assignment.cargoRouteIds = chosenDelivery.routeIds;
        assignment.cargoAmount = mission.cargoAmount;
        detail::reserveRouteCapacity(remainingRouteCapacity, chosenDelivery,
                                     mission.cargoAmount);
        if(candidateShips) {
            auto& old=shipsAt[ship.location];
            old.erase(std::remove(old.begin(),old.end(),chosenShip),old.end());
            shipsAt[mission.destination].push_back(chosenShip);
        }
        ship.location = mission.destination;
        ship.availableAt = chosenArrival;
        ship.fuel -= chosenApproach.fuel + chosenDelivery.fuel;
        result.assignments.push_back(std::move(assignment));
    }
    return result;
}

} // namespace chronos
