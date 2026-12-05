#pragma once
#include <optional>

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
    // Loaded legs whose scalar-cheapest path broke the robust deadline or the
    // reliability floor, and how many the Pareto constrained search repaired.
    std::uint64_t paretoSearches{};
    std::uint64_t paretoRepairs{};
    std::uint64_t paretoAbandoned{}; // Stopped by its node sub-budget.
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

// Residual route capacities are stored lazily: a route without an entry still
// has its full capacity. Galaxy::shortestRoute applies the same rule, so the
// scheduler no longer pays O(E) setup per call (important for event responses
// that schedule one trial mission at a time on large graphs).
inline bool routeHasCapacity(const Galaxy& galaxy,
                             const std::unordered_map<Id, double>& remaining,
                             const RoutePlan& plan, double cargo) {
    for (const Id routeId : plan.routeIds) {
        const Route* route = galaxy.findRoute(routeId);
        if (!route || !route->available) return false;
        const auto it = remaining.find(routeId);
        const double left = it == remaining.end() ? route->capacity : it->second;
        if (left + 1e-10 < cargo) return false;
    }
    return true;
}

inline void reserveRouteCapacity(const Galaxy& galaxy, std::unordered_map<Id, double>& remaining,
                                 const std::vector<Id>& routeIds, double cargo) {
    for (const Id routeId : routeIds) {
        const Route* route = galaxy.findRoute(routeId);
        if (!route || !route->available) continue;
        remaining.try_emplace(routeId, route->capacity).first->second -= cargo;
    }
}

// Conservative inventory ledger used by stock-aware scheduling. Stocks evolve
// linearly between events and are clamped to [0, capacity] by execution.
// Source check: a lower bound on stock is g(t)-sum(earlier pickups), where
// g(t)=min(capacity, stored+net*t) for net>=0 and stored+net*t otherwise;
// deliveries are ignored. Destination check: an upper bound before arrival is
// min(capacity, max(0,stored+net*t)+sum(earlier deliveries)); pickups are
// ignored. Every committed pickup/delivery at or after the new time is
// rechecked, so a new commitment cannot invalidate an earlier one. Passing
// both checks therefore implies execution succeeds when no unforeseen event
// changes the rates.
class StockLedger {
public:
    struct Entry { double time; double amount; };
    // Required slack: execution advances stocks in several floating-point
    // steps, so an exact-equality plan can fall short by rounding.
    static constexpr double kSafety = 1e-6;

    StockLedger(const Galaxy& galaxy, TimePoint now) : galaxy_(galaxy), now_(now) {}

    [[nodiscard]] bool canPickup(Id planet, ResourceType type, double time, double amount) const {
        const ResourceStock* stock = find(planet, type);
        if (!stock) return false;
        auto entries = copyWith(pickups_, planet, type, time, amount);
        double taken = 0.0;
        for (const auto& entry : entries) {
            taken += entry.amount;
            if (entry.time + 1e-9 < time) continue;
            if (lower(*stock, entry.time) - taken < kSafety) return false;
        }
        return true;
    }

    [[nodiscard]] bool canDeliver(Id planet, ResourceType type, double time, double amount) const {
        const ResourceStock* stock = find(planet, type);
        if (!stock) return false;
        auto entries = copyWith(deliveries_, planet, type, time, amount);
        double added = 0.0;
        for (const auto& entry : entries) {
            if (entry.time + 1e-9 >= time &&
                upper(*stock, entry.time, added) + entry.amount > stock->capacity - kSafety)
                return false;
            added += entry.amount;
        }
        return true;
    }

    void reserve(Id origin, Id destination, ResourceType type,
                 double pickupTime, double arrival, double amount) {
        insert(pickups_[origin][type], {pickupTime, amount});
        insert(deliveries_[destination][type], {arrival, amount});
    }

private:
    using Book = std::unordered_map<Id, std::unordered_map<ResourceType, std::vector<Entry>>>;

    [[nodiscard]] const ResourceStock* find(Id planet, ResourceType type) const {
        const Planet* p = galaxy_.findPlanet(planet);
        if (!p) return nullptr;
        const auto it = p->resources.find(type);
        return it == p->resources.end() ? nullptr : &it->second;
    }
    [[nodiscard]] double net(const ResourceStock& s, double time) const {
        return (s.productionPerDay - s.consumptionPerDay) * std::max(0.0, time - now_) / 24.0;
    }
    [[nodiscard]] double lower(const ResourceStock& s, double time) const {
        const double linear = s.stored + net(s, time);
        return s.productionPerDay >= s.consumptionPerDay ? std::min(s.capacity, linear) : linear;
    }
    [[nodiscard]] double upper(const ResourceStock& s, double time, double added) const {
        return std::min(s.capacity, std::max(0.0, s.stored + net(s, time)) + added);
    }
    static void insert(std::vector<Entry>& entries, Entry entry) {
        const auto at = std::upper_bound(entries.begin(), entries.end(), entry.time,
            [](double t, const Entry& e) { return t < e.time; });
        entries.insert(at, entry);
    }
    [[nodiscard]] static std::vector<Entry> copyWith(const Book& book, Id planet, ResourceType type,
                                                     double time, double amount) {
        std::vector<Entry> entries;
        if (const auto p = book.find(planet); p != book.end())
            if (const auto r = p->second.find(type); r != p->second.end()) entries = r->second;
        insert(entries, {time, amount});
        return entries;
    }

    const Galaxy& galaxy_;
    TimePoint now_;
    Book pickups_;
    Book deliveries_;
};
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
    std::size_t candidateShips = 0, bool stockAware = false,
    bool weightedNearby = false,
    std::unordered_map<Id, double>* sharedCapacity = nullptr) {
    MissionSchedule result;
    detail::StockLedger ledger(galaxy, now);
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

    // sharedCapacity: the caller has already subtracted its reservations, so
    // repeated calls skip that O(retained routes) pass. Entries this call
    // reserves are restored on return, leaving the caller's map unchanged.
    std::unordered_map<Id, double> localCapacity;
    auto& remainingRouteCapacity = sharedCapacity ? *sharedCapacity : localCapacity;
    std::vector<std::pair<Id, std::optional<double>>> capacityUndo;
    struct RestoreCapacity {
        std::unordered_map<Id, double>* map;
        std::vector<std::pair<Id, std::optional<double>>>& undo;
        ~RestoreCapacity() {
            if (!map) return;
            for (auto it = undo.rbegin(); it != undo.rend(); ++it) {
                if (it->second) (*map)[it->first] = *it->second;
                else map->erase(it->first);
            }
        }
    } restoreCapacity{sharedCapacity, capacityUndo};
    std::unordered_map<Id,std::vector<Id>> incoming;
    std::unordered_map<Id,std::vector<std::size_t>> shipsAt;
    double maxFleetSpeed = 0.0;
    const double robustness = galaxy.planningOptions().robustness;
    for (const auto& ship : spacecraft) {
        if (std::isfinite(ship.speed) && ship.speed > maxFleetSpeed) maxFleetSpeed = ship.speed;
    }
    if(candidateShips) for(std::size_t i=0;i<spacecraft.size();++i) shipsAt[spacecraft[i].location].push_back(i);
    // Only the hop-count BFS variant needs its own reverse adjacency; the
    // weighted variant uses the galaxy's incoming index.
    if (candidateShips && !weightedNearby)
        for (const Id planetId : galaxy.planetIds())
            for (const Id routeId : galaxy.outgoingRoutes(planetId)) {
                const Route* route = galaxy.findRoute(routeId);
                if (route && route->available) incoming[route->to].push_back(route->from);
            }

    if (!sharedCapacity) for (const auto& assignment : retained)
        detail::reserveRouteCapacity(galaxy, remainingRouteCapacity,
                                     assignment.cargoRouteIds, assignment.cargoAmount);

    for (std::size_t missionIndex = 0; missionIndex < missions.size(); ++missionIndex) {
        const Mission& mission = missions[missionIndex];
        std::size_t chosenShip = spacecraft.size();
        RoutePlan chosenApproach;
        RoutePlan chosenDelivery;
        TimePoint chosenDeparture{};
        TimePoint chosenArrival{};
        double chosenReliability{};
        TimePoint chosenPickup{};
        double bestCost = std::numeric_limits<double>::infinity();
        // Capacity and mission weights stay fixed while considering this mission.
        // Clear the cache before the next mission reserves any additional cargo.
        std::unordered_map<double, RouteSearchResult> deliveryRoutesBySpeed;
        std::vector<std::size_t> candidates;
        // Approach plans found by the reverse search, valid for ships whose
        // speed equals the reference speed used for its edge weights.
        std::unordered_map<std::size_t, RoutePlan> reverseApproach;
        constexpr double referenceSpeed = 1.0;
        bool weightedSearched = false;
        // Edge cost is linear in raw hours (weights.time * hours / speed), so a
        // plan found at the reference speed is re-costed exactly for speed s.
        // The path stays the one that is cheapest at the reference speed: for
        // other speeds it is feasible but may not be their cheapest path.
        auto atSpeed = [&](RoutePlan plan, double baseTime, double speed) {
            plan.weightedCost += baseTime * plan.travelHours * (1.0 / speed - 1.0 / referenceSpeed);
            return plan;
        };
        auto eligible=[&](const Spacecraft& s){
            return !s.destroyed && s.cargoCapacity>=mission.cargoAmount &&
                (s.capabilities&mission.requiredCapabilities)==mission.requiredCapabilities &&
                std::max(now,s.availableAt)<=mission.deadline;
        };
        if(candidateShips && weightedNearby && !spacecraft.empty() && (!budget || budget->check())) {
            // Modified nearby selection: one reverse Dijkstra from the cargo
            // origin replaces one forward Dijkstra per candidate ship. Ships are
            // met in nondecreasing weighted approach cost, so the K kept are the
            // K cheapest eligible ships (for the reference speed), and their
            // approach paths come for free from the same tree. Subtrees whose
            // raw travel hours cannot meet the deadline even at the fleet's top
            // speed are pruned.
            RouteWeights weights = mission.cargoType == ResourceType::Medicine
                ? profiles.emergencyMedical : profiles.standard;
            const double baseTime = weights.time;
            weights.time /= referenceSpeed;
            weightedSearched = true;
            // The loaded leg is shared by every ship of the reference speed:
            // compute it once first. Capacity filtering does not depend on the
            // weights, so no capacity-feasible path means no ship can serve it.
            auto delivery = galaxy.shortestRoute(mission.origin, mission.destination, weights,
                &remainingRouteCapacity, mission.cargoAmount, budget);
            result.routeNodesExplored += delivery.nodesExplored;
            if(!delivery.plan) {
                result.unscheduledMissionIds.push_back(mission.id);
                continue;
            }
            // Constraint repair: if even the fastest, fully reliable ship
            // starting at the origin could not use the cheapest loaded path
            // (robust hours or reliability), look for the cheapest path that
            // meets both limits with the Pareto label search.
            const double window = (mission.deadline - now) * maxFleetSpeed;
            if (delivery.plan->travelHours + robustness * delivery.plan->delayHours > window ||
                delivery.plan->reliability < mission.requiredReliability) {
                ++result.paretoSearches;
                // A Pareto search needs two reverse Dijkstras plus labels, so on
                // a large graph one search can eat a large part of the shared
                // node budget. It gets its own sub-budget of at most 8 fair
                // shares (remaining pops / remaining missions); if that runs
                // out the repair simply fails, and only the pops spent are
                // charged to the shared budget.
                SearchBudget local;
                SearchBudget* paretoBudget = budget;
                if (budget && budget->maxNodes != std::numeric_limits<std::uint64_t>::max()) {
                    const auto left = budget->maxNodes - std::min(budget->maxNodes, budget->nodes);
                    local.maxNodes = std::min<std::uint64_t>(left,
                        8 * (left / std::max<std::size_t>(1, missions.size() - missionIndex)));
                    local.deadline = budget->deadline;
                    local.memoryBytes = budget->memoryBytes;
                    paretoBudget = &local;
                }
                auto repaired = galaxy.constrainedRoute(mission.origin, mission.destination, weights,
                    window, mission.requiredReliability, &remainingRouteCapacity,
                    mission.cargoAmount, paretoBudget);
                if (paretoBudget == &local) {
                    budget->nodes += local.nodes;
                    if (local.stopReason == "time" || local.stopReason == "memory") budget->stopReason = local.stopReason;
                    if (local.stopReason == "nodes") ++result.paretoAbandoned;
                }
                result.routeNodesExplored += repaired.nodesExplored;
                if (repaired.plan) { ++result.paretoRepairs; delivery.plan = std::move(repaired.plan); }
            }
            const RoutePlan loaded = *delivery.plan;
            deliveryRoutesBySpeed.insert_or_assign(referenceSpeed, std::move(delivery));
            const double loadedRobust = loaded.travelHours + robustness * loaded.delayHours;
            // Raw-hour pruning bound: every ship carries the cargo on this
            // loaded path, so approach + loaded hours (robust, hence also
            // expected) must fit within (deadline - now) * fastest speed.
            const double maxHours = std::max(0.0, window - loadedRobust);
            // Fair share of the remaining node budget for this mission. Once one
            // usable ship is known, stop looking for alternatives beyond the
            // share; without any, give up after two shares so a single
            // hopeless mission cannot starve the rest of the queue.
            const std::size_t remainingMissions = missions.size() - missionIndex;
            const double share = budget && budget->maxNodes != std::numeric_limits<std::uint64_t>::max()
                ? std::max(64.0, double(budget->maxNodes - std::min(budget->maxNodes, budget->nodes)) /
                      double(std::max<std::size_t>(1, remainingMissions)))
                : std::numeric_limits<double>::infinity();
            // Likewise spread the candidate-check budget: when it cannot pay for
            // K checks per remaining mission, keep fewer (at least one) ships.
            std::size_t keep = candidateShips;
            if (budget && budget->maxCandidates != std::numeric_limits<std::uint64_t>::max()) {
                const auto left = budget->maxCandidates - std::min(budget->maxCandidates, budget->candidates);
                keep = std::clamp<std::size_t>(left / std::max<std::size_t>(1, remainingMissions), 1, candidateShips);
            }
            // Count every queue pop charged to the budget (stale entries too).
            const std::uint64_t startNodes = budget ? budget->nodes : 0;
            std::uint64_t settled = 0;
            const auto tree = galaxy.reverseShortestTree(mission.origin, weights, maxHours, budget,
                [&](Id node, const ReverseRouteTree::Node& reached) {
                    const double hours = reached.hours, fuel = reached.fuel, reliability = reached.reliability;
                    const double used = budget ? double(budget->nodes - startNodes) : double(++settled);
                    if((!candidates.empty() && used > share) || used > 2.0 * share) return true;
                    const auto at=shipsAt.find(node);
                    if(at==shipsAt.end()) return false;
                    for(auto i:at->second) {
                        const Spacecraft& s=spacecraft[i];
                        if(!eligible(s) || fuel>s.fuel || !(s.speed>0) || !std::isfinite(s.speed)) continue;
                        // Full feasibility here, so K counts usable ships.
                        const TimePoint departure=std::max(now,s.availableAt);
                        const TimePoint pickup=departure+hours/s.speed;
                        const TimePoint arrival=pickup+loaded.travelHours/s.speed;
                        const TimePoint latest=departure+
                            (hours+robustness*reached.delayHours+loadedRobust)/s.speed;
                        if(latest>mission.deadline || fuel+loaded.fuel>s.fuel ||
                           s.reliability*reliability*loaded.reliability<mission.requiredReliability) continue;
                        if(stockAware &&
                           (!ledger.canPickup(mission.origin,mission.cargoType,pickup,mission.cargoAmount) ||
                            !ledger.canDeliver(mission.destination,mission.cargoType,arrival,mission.cargoAmount)))
                            continue;
                        candidates.push_back(i);
                        if(candidates.size()==keep) return true;
                    }
                    return false;
                });
            result.routeNodesExplored += tree.nodesExplored;
            for(const auto i:candidates) {
                const double speed=spacecraft[i].speed;
                if(auto plan=galaxy.planToTarget(tree,spacecraft[i].location))
                    reverseApproach.emplace(i,atSpeed(std::move(*plan),baseTime,speed));
                if(!deliveryRoutesBySpeed.contains(speed)) {
                    RouteSearchResult adjusted;
                    adjusted.plan=atSpeed(loaded,baseTime,speed);
                    deliveryRoutesBySpeed.emplace(speed,std::move(adjusted));
                }
            }
        } else if(candidateShips && !spacecraft.empty() && (!budget || budget->check())) {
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
                        // Do not spend the K nearby slots on ships that can never
                        // serve this mission (destroyed, too small, missing
                        // capabilities or busy until after the deadline).
                        if(!eligible(spacecraft[i])) continue;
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
            // The loaded leg depends only on the speed: find it first, so a
            // ship that fails on it alone (fuel, robust deadline, reliability,
            // capacity) costs no approach search. Every check below is
            // necessary for the full check after the approach, so the chosen
            // ship is the same.
            auto cached = deliveryRoutesBySpeed.find(ship.speed);
            if ((!cacheDeliveryRoutes && !weightedSearched) || cached == deliveryRoutesBySpeed.end()) {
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
            const RoutePlan& delivery = *deliveryResult.plan;
            if (!detail::routeHasCapacity(galaxy, remainingRouteCapacity,
                                          delivery, mission.cargoAmount)) continue;
            if (delivery.fuel > ship.fuel ||
                std::max(now, ship.availableAt) +
                    (delivery.travelHours + robustness * delivery.delayHours) / ship.speed > mission.deadline ||
                ship.reliability * delivery.reliability < mission.requiredReliability) continue;

            RouteSearchResult approachResult;
            if (const auto known = reverseApproach.find(i); known != reverseApproach.end()) {
                approachResult.plan = known->second;
            } else {
                approachResult = galaxy.shortestRoute(
                    ship.location, mission.origin, weights, nullptr, 0, budget);
                result.routeNodesExplored += approachResult.nodesExplored;
            }
            if (!approachResult.plan) continue;
            const RoutePlan& approach = *approachResult.plan;

            const double fuelNeeded = approach.fuel + delivery.fuel;
            const double travelHours = (approach.travelHours + delivery.travelHours) / ship.speed;
            const TimePoint departure = std::max(now, ship.availableAt);
            const TimePoint arrival = departure + travelHours;
            const double reliability = ship.reliability * approach.reliability *
                                      delivery.reliability;
            // Robust arrival: every route may run up to its own delay range.
            const TimePoint latest = arrival +
                robustness * (approach.delayHours + delivery.delayHours) / ship.speed;
            if (!std::isfinite(arrival) || fuelNeeded > ship.fuel || latest > mission.deadline ||
                reliability < mission.requiredReliability) continue;
            const TimePoint pickup = departure + approach.travelHours / ship.speed;
            if (stockAware &&
                (!ledger.canPickup(mission.origin, mission.cargoType, pickup, mission.cargoAmount) ||
                 !ledger.canDeliver(mission.destination, mission.cargoType, arrival, mission.cargoAmount)))
                continue;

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
                chosenPickup = pickup;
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
        if (sharedCapacity)
            for (const Id routeId : chosenDelivery.routeIds) {
                const auto found = remainingRouteCapacity.find(routeId);
                capacityUndo.emplace_back(routeId, found == remainingRouteCapacity.end()
                    ? std::nullopt : std::optional<double>(found->second));
            }
        detail::reserveRouteCapacity(galaxy, remainingRouteCapacity, chosenDelivery.routeIds,
                                     mission.cargoAmount);
        if (stockAware)
            ledger.reserve(mission.origin, mission.destination, mission.cargoType,
                           chosenPickup, chosenArrival, mission.cargoAmount);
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
