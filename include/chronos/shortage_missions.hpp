#pragma once

#include "chronos/mission_scheduler.hpp"
#include "chronos/optimization.hpp"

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
    const auto planetIds = galaxy.planetIds();
    std::unordered_map<Id,std::vector<Id>> incoming;
    if(donorLimit) for(auto id:planetIds) for(auto rid:galaxy.outgoingRoutes(id)) {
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
        const auto& donors=donorLimit ? nearbyDonors : planetIds;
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

} // namespace chronos
