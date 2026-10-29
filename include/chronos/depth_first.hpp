#pragma once

#include "chronos/galaxy.hpp"

#include <unordered_set>
#include <utility>

namespace chronos {

struct DepthFirstResult {
    std::vector<Id> visitOrder;
};

// Follows each open outgoing route as far as possible before backtracking.
// Unlike BFS, this reports a depth-first exploration order. An explicit stack
// keeps long chains from consuming the operating system's recursive call stack.
[[nodiscard]] inline DepthFirstResult depthFirstTraversal(
    const Galaxy& galaxy, Id start) {
    DepthFirstResult result;
    if (!galaxy.findPlanet(start)) return result;
    std::unordered_set<Id> visited;
    struct Frame { Id planet; std::size_t nextRoute; };
    std::vector<Frame> stack;
    visited.insert(start);
    result.visitOrder.push_back(start);
    stack.push_back({start, 0});

    while (!stack.empty()) {
        Frame& frame = stack.back();
        const auto& outgoing = galaxy.outgoingRoutes(frame.planet);
        if (frame.nextRoute == outgoing.size()) {
            stack.pop_back();
            continue;
        }
        const Id routeId = outgoing[frame.nextRoute++];
        const Route* route = galaxy.findRoute(routeId);
        if (!route || !route->available || !visited.insert(route->to).second)
            continue;
        result.visitOrder.push_back(route->to);
        stack.push_back({route->to, 0});
    }
    return result;
}

} // namespace chronos
