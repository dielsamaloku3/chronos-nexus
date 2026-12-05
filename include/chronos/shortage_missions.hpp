#pragma once

#include "chronos/mission_scheduler.hpp"
#include "chronos/optimization.hpp"

#include <map>
#include <unordered_set>

namespace chronos {

// Generate one initial delivery per threatened stock. Use stock already on
// hand at the donor so the delivery does not depend on future production.
inline void appendShortageMissions(
    const Galaxy& galaxy, const std::vector<ResourceForecast>& forecasts,
    const std::vector<Spacecraft>& ships, TimePoint now, std::vector<Mission>& missions,
    const std::unordered_set<Id>& reservedIds = {},
    SearchBudget* budget = nullptr, std::size_t donorLimit = 0) {
    std::vector<ResourceForecast> shortages;
    for (const auto& forecast : forecasts) {
        if (forecast.projectedStock < 0 && std::isfinite(forecast.daysUntilShortage))
            shortages.push_back(forecast);
    }
    std::sort(shortages.begin(), shortages.end(), [&](const auto& left, const auto& right) {
        if (left.daysUntilShortage != right.daysUntilShortage)
            return left.daysUntilShortage < right.daysUntilShortage;
        if (left.planet != right.planet) return left.planet < right.planet;
        return left.resource < right.resource;
    });

    double maxCargo = 0.0;
    double maxSpeed = 0.0;
    for (const auto& ship : ships) {
        if (!std::isfinite(ship.speed) || ship.speed <= 0) continue;
        maxCargo = std::max(maxCargo, ship.cargoCapacity);
        maxSpeed = std::max(maxSpeed, ship.speed);
    }
    if (maxSpeed == 0) return;
    std::unordered_set<Id> missionIds = reservedIds;
    std::unordered_map<ResourceType, std::unordered_map<Id, double>> reserved;
    for (const auto& mission : missions) {
        missionIds.insert(mission.id);
        reserved[mission.cargoType][mission.origin] += mission.cargoAmount;
    }

    Id nextId = 1;
    std::unordered_map<Id,std::vector<Id>> incoming;
    if(donorLimit) for(auto id:galaxy.planetIds()) for(auto rid:galaxy.outgoingRoutes(id)) {
        const auto* route=galaxy.findRoute(rid);
        if(route && route->available) incoming[route->to].push_back(id);
    }
    for (const auto& shortage : shortages) {
        if(budget && !budget->check()) break;
        const auto& recipient = *galaxy.findPlanet(shortage.planet);
        const auto& recipientStock = recipient.resources.at(shortage.resource);
        const double deadline = now + 24.0 * shortage.daysUntilShortage;
        const double requested = std::min({
            -shortage.projectedStock, recipientStock.capacity, maxCargo});
        double bestCost = std::numeric_limits<double>::infinity();
        double bestAmount = 0.0;
        Id bestDonor{};

        std::vector<Id> nearbyDonors;
        if(donorLimit) {
            std::queue<Id> queue; queue.push(shortage.planet);
            std::unordered_set<Id> visited{shortage.planet};
            std::size_t expanded=0;
            while(!queue.empty() && nearbyDonors.size()<donorLimit && expanded<2048) {
                if(budget && !budget->node()) break;
                const auto id=queue.front();queue.pop();++expanded;
                const auto& stocks=galaxy.findPlanet(id)->resources;
                if(id!=shortage.planet) if(auto it=stocks.find(shortage.resource);it!=stocks.end()) {
                    const double reserve=std::max(0.0,it->second.consumptionPerDay-it->second.productionPerDay)*shortage.daysUntilShortage;
                    if(it->second.stored-reserve-reserved[shortage.resource][id]>0) nearbyDonors.push_back(id);
                }
                if(auto it=incoming.find(id);it!=incoming.end()) for(auto from:it->second)
                    if(visited.insert(from).second) queue.push(from);
            }
        }
        if(!donorLimit) {
            // Exhaustive mode via one reverse Dijkstra (time weights) from the
            // recipient instead of one forward Dijkstra per donor. Donors are
            // met in nondecreasing travel time, so the first donor that can
            // send the full requested amount over a capacity-feasible tree path
            // is the best choice under the rule "largest amount, then lowest
            // cost". Smaller offers seen before it are kept as fallbacks.
            // Locations beyond the deadline (at the fastest ship speed) are
            // pruned. When a tree path lacks capacity for a donor's amount,
            // that donor falls back to a capacity-filtered forward search.
            const double maxHours = std::max(0.0, (deadline - now) * maxSpeed);
            galaxy.reverseShortestTree(shortage.planet, RouteWeights{.time = 1.0}, maxHours, budget,
                [&](Id donorId, const ReverseRouteTree::Node& node) {
                    if (donorId == shortage.planet) return false;
                    if (budget && !budget->candidate()) return true;
                    const auto& stocks = galaxy.findPlanet(donorId)->resources;
                    const auto stock = stocks.find(shortage.resource);
                    if (stock == stocks.end()) return false;
                    const double reserve = std::max(0.0, stock->second.consumptionPerDay -
                        stock->second.productionPerDay) * shortage.daysUntilShortage;
                    const double amount = std::min(requested,
                        stock->second.stored - reserve - reserved[shortage.resource][donorId]);
                    if (amount <= 0.0) return false;
                    double cost = node.cost;
                    if (node.bottleneck + 1e-10 < amount) {
                        const auto route = galaxy.shortestRoute(donorId, shortage.planet,
                            RouteWeights{.time = 1.0}, nullptr, amount, budget);
                        if (!route.plan || now + route.plan->travelHours / maxSpeed > deadline) return false;
                        cost = route.plan->weightedCost;
                    } else if (now + node.hours / maxSpeed > deadline) return false;
                    if (amount > bestAmount || (amount == bestAmount &&
                        (cost < bestCost || (cost == bestCost && donorId < bestDonor)))) {
                        bestAmount = amount;
                        bestCost = cost;
                        bestDonor = donorId;
                    }
                    // A full offer on the cheapest feasible path cannot be beaten
                    // by any later (costlier) donor.
                    return bestAmount >= requested && node.bottleneck + 1e-10 >= amount;
                });
        }
        const auto& donors=donorLimit ? nearbyDonors : std::vector<Id>{};
        for (const Id donorId : donors) {
            if(budget && !budget->candidate()) break;
            if (donorId == shortage.planet) continue;
            const auto& stocks = galaxy.findPlanet(donorId)->resources;
            const auto stock = stocks.find(shortage.resource);
            if (stock == stocks.end()) continue;
            const auto& donorStock = stock->second;
            const double reserve = std::max(
                0.0, donorStock.consumptionPerDay - donorStock.productionPerDay)
                * shortage.daysUntilShortage;
            const double amount = std::min(requested,
                donorStock.stored - reserve - reserved[shortage.resource][donorId]);
            if (amount <= 0.0) continue;
            const auto route = galaxy.shortestRoute(donorId, shortage.planet,
                RouteWeights{.time = 1.0}, nullptr, amount, budget);
            if (!route.plan || now + route.plan->travelHours / maxSpeed > deadline) continue;
            const double cost = route.plan->weightedCost;
            if (amount > bestAmount || (amount == bestAmount &&
                (cost < bestCost || (cost == bestCost && donorId < bestDonor)))) {
                bestAmount = amount;
                bestCost = cost;
                bestDonor = donorId;
            }
        }
        if (bestAmount <= 0.0) continue;
        while (missionIds.contains(nextId)) {
            if(nextId == std::numeric_limits<Id>::max())
                throw std::overflow_error("Mission ID space exhausted");
            ++nextId;
        }
        missionIds.insert(nextId);
        missions.push_back({nextId, bestDonor, shortage.planet, shortage.resource,
            bestAmount, deadline, recipient.strategicImportance * recipientStock.importance,
            recipient.strategicImportance * recipientStock.importance, 0.0});
        reserved[shortage.resource][bestDonor] += bestAmount;
    }
}

struct ForecastFlowStats {
    double requested{};      // Units the forecast asks for.
    double planned{};        // Units the min-cost flow assigns to missions.
    double weightedCovered{};// Sum of importance * planned units.
    std::size_t donorArcs{};
    std::uint64_t augmentations{};
    std::size_t missions{};
};

// Proactive supply as one transportation problem per resource, solved with
// the project's min-cost flow (successive shortest paths):
//   source -> donor d            capacity: spare stock of d over the horizon
//   donor d -> shortage s        capacity: min(spare, path bottleneck),
//                                cost: weighted transport cost of the path
//                                (distance, fuel, time, risk, unreliability)
//   shortage s -> sink           capacity: units missing at s (at most its
//                                storage, so deliveries create no waste),
//                                cost: K * (maxImportance - importance(s))
// Donor arcs come from one reverse Dijkstra per shortage with the mission
// profile's weights (Medicine uses the emergency profile) and deadline
// pruning on raw hours, at most donorLimit donors each. Every unit crosses
// exactly one sink arc, so among maximum flows the solver minimizes
// transport cost + risk plus K times the importance lost. K exceeds every
// arc cost, so it delivers as much as possible and gives contested stock to
// the most important shortages. Unlike the greedy rule
// (one donor per shortage, first come first served), a shortage may be split
// across donors and a donor across shortages. Each arc flow becomes missions
// of at most the largest ship cargo. Spare stock keeps the donor's own net
// consumption for the whole forecast horizon, so no donor is pushed short.
inline ForecastFlowStats appendShortageMissionsFlow(
    const Galaxy& galaxy, const std::vector<ResourceForecast>& forecasts,
    const std::vector<Spacecraft>& ships, TimePoint now, double horizonDays,
    std::vector<Mission>& missions, const std::unordered_set<Id>& reservedIds = {},
    SearchBudget* budget = nullptr, std::size_t donorLimit = 16,
    const MissionRouteProfiles& profiles = {}) {
    ForecastFlowStats stats;
    double maxCargo = 0.0, maxSpeed = 0.0;
    for (const auto& ship : ships) {
        if (!std::isfinite(ship.speed) || ship.speed <= 0) continue;
        maxCargo = std::max(maxCargo, ship.cargoCapacity);
        maxSpeed = std::max(maxSpeed, ship.speed);
    }
    if (maxSpeed == 0 || maxCargo <= 0 || donorLimit == 0) return stats;
    std::unordered_set<Id> missionIds = reservedIds;
    std::unordered_map<ResourceType, std::unordered_map<Id, double>> reserved;
    for (const auto& mission : missions) {
        missionIds.insert(mission.id);
        reserved[mission.cargoType][mission.origin] += mission.cargoAmount;
    }
    std::map<ResourceType, std::vector<ResourceForecast>> byResource;
    for (const auto& forecast : forecasts)
        if (forecast.projectedStock < 0 && std::isfinite(forecast.daysUntilShortage))
            byResource[forecast.resource].push_back(forecast);
    Id nextId = 1;
    for (auto& [resource, shortages] : byResource) {
        std::sort(shortages.begin(), shortages.end(), [](const auto& a, const auto& b) {
            if (a.daysUntilShortage != b.daysUntilShortage) return a.daysUntilShortage < b.daysUntilShortage;
            return a.planet < b.planet;
        });
        auto spare = [&](Id donor) {
            const auto& stocks = galaxy.findPlanet(donor)->resources;
            const auto stock = stocks.find(resource);
            if (stock == stocks.end()) return 0.0;
            const double reserve = std::max(0.0, stock->second.consumptionPerDay -
                stock->second.productionPerDay) * horizonDays;
            return std::max(0.0, stock->second.stored - reserve - reserved[resource][donor]);
        };
        for (const auto& shortage : shortages) // Report demand of every shortage, searched or not.
            stats.requested += std::min(-shortage.projectedStock,
                galaxy.findPlanet(shortage.planet)->resources.at(resource).capacity);
        const RouteWeights weights = resource == ResourceType::Medicine
            ? profiles.emergencyMedical : profiles.standard;
        struct Arc { std::size_t shortage; Id donor; double capacity; double cost; };
        std::vector<Arc> arcs;
        std::vector<double> requested(shortages.size()), weight(shortages.size());
        for (std::size_t i = 0; i < shortages.size(); ++i) {
            if (budget && !budget->check()) break;
            const auto& shortage = shortages[i];
            const auto& recipient = *galaxy.findPlanet(shortage.planet);
            const auto& stock = recipient.resources.at(resource);
            requested[i] = std::min(-shortage.projectedStock, stock.capacity);
            weight[i] = recipient.strategicImportance * stock.importance;
            const double deadline = now + 24.0 * shortage.daysUntilShortage;
            std::size_t found = 0;
            galaxy.reverseShortestTree(shortage.planet, weights,
                std::max(0.0, (deadline - now) * maxSpeed), budget,
                [&](Id donor, const ReverseRouteTree::Node& node) {
                    if (donor == shortage.planet) return false;
                    if (budget && !budget->candidate()) return true;
                    const double capacity = std::min(spare(donor), node.bottleneck);
                    if (capacity <= 1e-9) return false;
                    arcs.push_back({i, donor, capacity, node.cost});
                    return ++found >= donorLimit;
                });
        }
        if (arcs.empty()) continue;
        std::unordered_map<Id, std::size_t> donorIndex;
        for (const auto& arc : arcs) donorIndex.try_emplace(arc.donor, donorIndex.size());
        const std::size_t source = 0, sink = 1, firstDonor = 2,
            firstShortage = firstDonor + donorIndex.size();
        MinCostFlow flow(firstShortage + shortages.size());
        double maxWeight = 0.0, maxCost = 0.0;
        for (const double w : weight) maxWeight = std::max(maxWeight, w);
        for (const auto& arc : arcs) maxCost = std::max(maxCost, arc.cost);
        // Arc costs are normalized into [0, 1) and the importance penalty per
        // unit is K = 1000, so covering a more important shortage beats any
        // cheaper path while all costs stay small: large magnitudes would let
        // rounding create tiny negative cycles in the residual graph.
        const double costScale = 1.0 + maxCost;
        constexpr double K = 1000.0;
        for (const auto& [donor, index] : donorIndex)
            (void)flow.addTrackedEdge(source, firstDonor + index, spare(donor), 0.0);
        std::vector<FlowEdgeHandle> handles;
        for (const auto& arc : arcs)
            handles.push_back(flow.addTrackedEdge(firstDonor + donorIndex.at(arc.donor),
                firstShortage + arc.shortage, arc.capacity, arc.cost / costScale));
        double total = 0.0;
        for (std::size_t i = 0; i < shortages.size(); ++i) {
            (void)flow.addTrackedEdge(firstShortage + i, sink, requested[i], K * (maxWeight - weight[i]));
            total += requested[i];
        }
        const auto solved = flow.solve(source, sink, total);
        stats.augmentations += solved.augmentations;
        stats.donorArcs += arcs.size();
        for (std::size_t a = 0; a < arcs.size(); ++a) {
            double amount = flow.edgeFlow(handles[a]);
            if (amount <= 1e-6) continue;
            const auto& shortage = shortages[arcs[a].shortage];
            const double importance = weight[arcs[a].shortage];
            stats.planned += amount;
            stats.weightedCovered += importance * amount;
            reserved[resource][arcs[a].donor] += amount;
            while (amount > 1e-6) {
                const double load = std::min(amount, maxCargo);
                amount -= load;
                while (missionIds.contains(nextId)) {
                    if (nextId == std::numeric_limits<Id>::max())
                        throw std::overflow_error("Mission ID space exhausted");
                    ++nextId;
                }
                missionIds.insert(nextId);
                missions.push_back({nextId, arcs[a].donor, shortage.planet, resource, load,
                    now + 24.0 * shortage.daysUntilShortage, importance, importance, 0.0});
                ++stats.missions;
            }
        }
    }
    return stats;
}

} // namespace chronos
