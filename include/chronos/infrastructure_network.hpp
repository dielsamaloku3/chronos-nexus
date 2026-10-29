#pragma once

#include "chronos/galaxy.hpp"

#include <algorithm>
#include <numeric>
#include <unordered_map>

namespace chronos {

struct InfrastructureNetworkPlan {
    std::vector<Id> selectedRouteIds;
    double totalDistance{};
    std::size_t components{};
    bool connectsEveryPlanet{};
};

namespace detail {
class DisjointSets {
public:
    explicit DisjointSets(std::size_t count) : parent_(count), rank_(count, 0) {
        std::iota(parent_.begin(), parent_.end(), 0);
    }
    std::size_t find(std::size_t node) {
        if (parent_[node] != node) parent_[node] = find(parent_[node]);
        return parent_[node];
    }
    bool unite(std::size_t left, std::size_t right) {
        left = find(left);
        right = find(right);
        if (left == right) return false;
        if (rank_[left] < rank_[right]) std::swap(left, right);
        parent_[right] = left;
        if (rank_[left] == rank_[right]) ++rank_[left];
        return true;
    }
private:
    std::vector<std::size_t> parent_;
    std::vector<unsigned> rank_;
};
} // namespace detail

// Kruskal's algorithm proposes the lowest-distance undirected backbone from
// available routes. Direction is intentionally ignored for this construction
// estimate; operational routing still uses the directed graph.
[[nodiscard]] inline InfrastructureNetworkPlan planInfrastructureBackbone(
    const Galaxy& galaxy) {
    struct Candidate { Id routeId; std::size_t from; std::size_t to; double distance; };
    const auto planets = galaxy.planetIds();
    InfrastructureNetworkPlan result;
    if (planets.empty()) return result;

    std::unordered_map<Id, std::size_t> indexOf;
    indexOf.reserve(planets.size());
    for (std::size_t i = 0; i < planets.size(); ++i) indexOf.emplace(planets[i], i);

    std::vector<Candidate> candidates;
    for (const Id from : planets) {
        for (const Id routeId : galaxy.outgoingRoutes(from)) {
            const Route* route = galaxy.findRoute(routeId);
            if (!route || !route->available || route->from == route->to) continue;
            candidates.push_back({routeId, indexOf.at(route->from),
                                  indexOf.at(route->to), route->distance});
        }
    }
    std::sort(candidates.begin(), candidates.end(),
        [](const Candidate& a, const Candidate& b) {
            if (a.distance != b.distance) return a.distance < b.distance;
            return a.routeId < b.routeId;
        });

    detail::DisjointSets sets(planets.size());
    result.components = planets.size();
    for (const Candidate& candidate : candidates) {
        if (!sets.unite(candidate.from, candidate.to)) continue;
        result.selectedRouteIds.push_back(candidate.routeId);
        result.totalDistance += candidate.distance;
        --result.components;
        if (result.selectedRouteIds.size() + 1 == planets.size()) break;
    }
    result.connectsEveryPlanet = result.components <= 1;
    return result;
}

} // namespace chronos
