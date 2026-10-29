#pragma once

#include "chronos/galaxy.hpp"

#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace chronos {

struct BreadthFirstResult {
    std::vector<Id> visitOrder;
    std::unordered_map<Id, std::size_t> hopsFromStart;
};

// Finds every location reachable by currently open routes, one hop-layer at
// a time. This is useful for quickly checking which colonies can be reached.
[[nodiscard]] inline BreadthFirstResult breadthFirstTraversal(
    const Galaxy& galaxy, Id start) {
    BreadthFirstResult result;
    if (!galaxy.findPlanet(start)) return result;

    std::queue<Id> waiting;
    std::unordered_set<Id> visited;
    visited.insert(start);
    result.hopsFromStart[start] = 0;
    waiting.push(start);

    while (!waiting.empty()) {
        const Id current = waiting.front();
        waiting.pop();
        result.visitOrder.push_back(current);

        for (const Id routeId : galaxy.outgoingRoutes(current)) {
            const Route* route = galaxy.findRoute(routeId);
            if (!route || !route->available || !visited.insert(route->to).second)
                continue;
            result.hopsFromStart[route->to] = result.hopsFromStart.at(current) + 1;
            waiting.push(route->to);
        }
    }
    return result;
}

} // namespace chronos
