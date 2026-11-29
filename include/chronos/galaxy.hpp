#pragma once

#include "chronos/model.hpp"
#include "chronos/search_budget.hpp"

#include <functional>
#include <queue>
#include <unordered_map>
#include <vector>

namespace chronos {

struct RouteSearchResult {
    std::optional<RoutePlan> plan;
    std::uint64_t nodesExplored{};
};

class Galaxy {
public:
    bool addPlanet(Planet planet);
    bool addRoute(Route route);
    bool setResourceStock(Id planet, ResourceType resource, ResourceStock stock);
    bool setPlanetDetails(Id planet, double x, double y, double technology,
                          double defense, LocationKind kind);
    bool setRouteAvailability(Id routeId, bool available);
    bool updateRoute(Id routeId, const Route& replacement);

    [[nodiscard]] const Planet* findPlanet(Id id) const;
    [[nodiscard]] const Route* findRoute(Id id) const;
    [[nodiscard]] const std::vector<Id>& outgoingRoutes(Id planetId) const;
    [[nodiscard]] std::vector<Id> planetIds() const;
    [[nodiscard]] std::size_t planetCount() const noexcept { return planets_.size(); }
    [[nodiscard]] std::size_t routeCount() const noexcept { return routes_.size(); }

    // Dijkstra over a mission-specific weighted sum of route attributes.
    // Optional residual capacities let schedulers skip routes that cannot fit
    // a cargo load. Returns no plan when endpoints are unknown/disconnected.
    [[nodiscard]] RouteSearchResult shortestRoute(
        Id source, Id destination, const RouteWeights& weights,
        const std::unordered_map<Id, double>* remainingCapacity = nullptr,
        double requiredCapacity = 0.0, SearchBudget* budget = nullptr) const;

private:
    std::unordered_map<Id, Planet> planets_;
    std::unordered_map<Id, Route> routes_;
    std::unordered_map<Id, std::vector<Id>> adjacency_;
};

} // namespace chronos
