#pragma once

#include "chronos/optimization.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace chronos {

// Greedy forecast dispatcher: protect the most strategically important
// destinations first, then use the cheapest currently feasible donor route.
// This is a practical heuristic and is not guaranteed to find a global optimum.
[[nodiscard]] inline ResourceAllocationResult allocateResourceGreedy(
    const Galaxy& galaxy, const ResourceAllocationInput& input) {
    if (!std::isfinite(input.shortagePenalty) || input.shortagePenalty < 0.0)
        throw std::invalid_argument("Shortage penalty must be finite and nonnegative");
    const double routeWeights[] = {input.routeWeights.distance, input.routeWeights.fuel,
        input.routeWeights.time, input.routeWeights.risk,
        input.routeWeights.unreliability};
    for (const double weight : routeWeights) {
        if (!std::isfinite(weight) || weight < 0.0)
            throw std::invalid_argument("Route weights must be finite and nonnegative");
    }
    for (const ResourceSupply& supply : input.supplies) {
        if (!std::isfinite(supply.amount) || supply.amount < 0.0 ||
            !galaxy.findPlanet(supply.planet))
            throw std::invalid_argument("Invalid resource supply");
    }
    for (const ResourceDemand& demand : input.demands) {
        if (!std::isfinite(demand.amount) || demand.amount < 0.0 ||
            !galaxy.findPlanet(demand.planet))
            throw std::invalid_argument("Invalid resource demand");
    }

    ResourceAllocationResult result;
    std::vector<ResourceSupply> supplyLeft = input.supplies;
    std::vector<ResourceDemand> demands = input.demands;
    std::sort(demands.begin(), demands.end(), [&](const auto& a, const auto& b) {
        const Planet* left = galaxy.findPlanet(a.planet);
        const Planet* right = galaxy.findPlanet(b.planet);
        const double leftImportance = left ? left->strategicImportance : 0.0;
        const double rightImportance = right ? right->strategicImportance : 0.0;
        if (leftImportance != rightImportance) return leftImportance > rightImportance;
        return a.planet < b.planet;
    });

    std::unordered_map<Id, double> capacityLeft;
    for (const Id planetId : galaxy.planetIds()) {
        for (const Id routeId : galaxy.outgoingRoutes(planetId)) {
            const Route* route = galaxy.findRoute(routeId);
            if (route && route->available) capacityLeft.emplace(routeId, route->capacity);
        }
    }

    for (const ResourceDemand& demand : demands) {
        if (!std::isfinite(demand.amount) || demand.amount < 0.0 ||
            !galaxy.findPlanet(demand.planet)) continue;
        result.requested += demand.amount;
        double needed = demand.amount;

        while (needed > 1e-10) {
            std::size_t bestSupplier = supplyLeft.size();
            RoutePlan bestPlan;
            double bestCost = std::numeric_limits<double>::infinity();

            for (std::size_t i = 0; i < supplyLeft.size(); ++i) {
                const ResourceSupply& supply = supplyLeft[i];
                if (supply.amount <= 1e-10 || !galaxy.findPlanet(supply.planet)) continue;
                const auto path = galaxy.shortestRoute(
                    supply.planet, demand.planet, input.routeWeights,
                    &capacityLeft, 1e-10);
                ++result.candidateRoutesEvaluated;
                if (!path.plan) continue;

                double bottleneck = std::numeric_limits<double>::infinity();
                bool capacityAvailable = true;
                for (const Id routeId : path.plan->routeIds) {
                    const auto it = capacityLeft.find(routeId);
                    if (it == capacityLeft.end() || it->second <= 1e-10) {
                        capacityAvailable = false;
                        break;
                    }
                    bottleneck = std::min(bottleneck, it->second);
                }
                if (!capacityAvailable || std::min({supply.amount, needed, bottleneck}) <= 1e-10)
                    continue;
                if (path.plan->weightedCost < bestCost) {
                    bestCost = path.plan->weightedCost;
                    bestSupplier = i;
                    bestPlan = *path.plan;
                }
            }

            if (bestSupplier == supplyLeft.size() ||
                bestCost > input.shortagePenalty) break;
            double amount = std::min(supplyLeft[bestSupplier].amount, needed);
            for (const Id routeId : bestPlan.routeIds)
                amount = std::min(amount, capacityLeft.at(routeId));
            if (amount <= 1e-10) break;

            supplyLeft[bestSupplier].amount -= amount;
            needed -= amount;
            result.delivered += amount;
            result.totalCost += amount * bestCost;
            for (const Id routeId : bestPlan.routeIds) {
                capacityLeft[routeId] -= amount;
                result.shipments.push_back({routeId, amount});
            }
        }
        result.shortage += needed;
    }

    result.totalCost += result.shortage * input.shortagePenalty;
    return result;
}

} // namespace chronos
