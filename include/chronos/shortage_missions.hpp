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
    const std::unordered_set<Id>& reservedIds = {}) {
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
    for (const auto& shortage : shortages) {
        const auto& recipient = *galaxy.findPlanet(shortage.planet);
        const auto& recipientStock = recipient.resources.at(shortage.resource);
        const double deadline = now + 24.0 * shortage.daysUntilShortage;
        const double requested = std::min({
            -shortage.projectedStock, recipientStock.capacity, maxCargo});
        double bestCost = std::numeric_limits<double>::infinity();
        double bestAmount = 0.0;
        Id bestDonor{};

        for (const Id donorId : planetIds) {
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
                RouteWeights{.time = 1.0}, nullptr, amount);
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
