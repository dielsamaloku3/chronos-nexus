#pragma once

#include "chronos/model.hpp"
#include "chronos/search_budget.hpp"

#include <cstdint>
#include <deque>
#include <functional>
#include <queue>
#include <unordered_map>
#include <vector>

namespace chronos {

struct RouteSearchResult {
    std::optional<RoutePlan> plan;
    std::uint64_t nodesExplored{};
};

// Shortest-path tree toward one target, built by Dijkstra on reversed edges.
// For each reached location: weighted cost, raw hours, fuel and reliability
// of its path to the target, and nextRoute, the first route of that path.
struct ReverseRouteTree {
    struct Node {
        double cost{};
        double hours{};
        double fuel{};
        double reliability{1.0};
        double bottleneck{std::numeric_limits<double>::infinity()}; // Smallest route capacity.
        Id nextRoute{};
        bool settled{};
        double delayHours{}; // Worst-case extra raw hours of the tree path.
    };
    Id target{};
    std::unordered_map<Id, Node> nodes;
    std::uint64_t nodesExplored{};
};

// Point-to-point search: plain Dijkstra, A* with the Euclidean bound, or
// A* with landmark (ALT) bounds combined with the Euclidean bound.
enum class RouteSearch { Dijkstra, AStar, Landmarks };

// Planning settings carried by the network model (copies keep them).
struct PlanningOptions {
    RouteSearch routeSearch{RouteSearch::Dijkstra};
    std::size_t landmarks{8}; // Landmarks per weight vector for RouteSearch::Landmarks.
    // Deadline checks use hours + robustness * worst-case delay hours
    // (0 = expected travel time, 1 = full worst case of every route).
    double robustness{1.0};
    // Labels kept per location by the Pareto constrained search.
    std::size_t paretoLabels{32};
};

// Result of the resource-constrained Pareto search.
struct ParetoSearchResult {
    std::optional<RoutePlan> plan;
    std::uint64_t labelsCreated{};
    std::uint64_t labelsDominated{};
    std::uint64_t nodesExplored{};
    bool truncated{}; // A label cap was hit: optimality is no longer guaranteed.
};

class Galaxy {
public:
    void setPlanningOptions(const PlanningOptions& options) { planning_ = options; }
    [[nodiscard]] const PlanningOptions& planningOptions() const noexcept { return planning_; }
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
    [[nodiscard]] std::size_t routeCount() const noexcept { return routeStore_.size(); }

    // Dijkstra over a mission-specific weighted sum of route attributes.
    // Optional residual capacities let schedulers skip routes that cannot fit
    // a cargo load. Returns no plan when endpoints are unknown/disconnected.
    [[nodiscard]] RouteSearchResult shortestRoute(
        Id source, Id destination, const RouteWeights& weights,
        const std::unordered_map<Id, double>* remainingCapacity = nullptr,
        double requiredCapacity = 0.0, SearchBudget* budget = nullptr) const;

    // Reverse Dijkstra from target over available routes. Locations are
    // settled in nondecreasing weighted cost-to-target; onSettle is called for
    // each settled location (with its node: cost, raw hours, fuel, reliability
    // and bottleneck capacity of its tree path) and
    // returns true to stop. Locations whose tree
    // path needs more than maxHours raw travel hours are neither reported nor
    // expanded (hours only grow along a path, so this prunes whole subtrees).
    ReverseRouteTree reverseShortestTree(
        Id target, const RouteWeights& weights, double maxHours,
        SearchBudget* budget,
        const std::function<bool(Id, const ReverseRouteTree::Node&)>& onSettle) const;
    // Cheapest path (scalar weights) whose robust hours and reliability meet
    // the limits: label-setting over (cost, robust hours, reliability) with
    // dominance pruning. Exact when no location exceeds its label cap.
    [[nodiscard]] ParetoSearchResult constrainedRoute(
        Id source, Id destination, const RouteWeights& weights,
        double maxRobustHours, double minReliability,
        const std::unordered_map<Id, double>* remainingCapacity = nullptr,
        double requiredCapacity = 0.0, SearchBudget* budget = nullptr) const;

    // Smallest ratio edgeCost / straight-line length over all routes with a
    // positive length: the A* bound is ratio * straight-line distance.
    [[nodiscard]] double heuristicRatio(const RouteWeights& weights) const;
    // Lower bound on the weighted cost from `from` to `to` used by A*.
    [[nodiscard]] double costLowerBound(Id from, Id to, const RouteWeights& weights) const;
    // Landmark distance tables (built on first use per weight vector).
    [[nodiscard]] std::size_t landmarkTables() const noexcept { return landmarks_.size(); }

    // Path from a settled location to the tree target; nullopt if not settled.
    [[nodiscard]] std::optional<RoutePlan> planToTarget(
        const ReverseRouteTree& tree, Id from) const;

private:
    // Planets and routes get dense indices in insertion order. Searches run
    // on index-based adjacency lists and reusable scratch arrays, so the
    // inner loops do no hashing; the Id maps serve only the public lookups.
    std::unordered_map<Id, Planet> planets_;
    std::unordered_map<Id, std::uint32_t> planetIndex_;
    std::vector<Id> planetIdAt_;
    std::vector<double> planetX_, planetY_;
    std::deque<Route> routeStore_; // Stable addresses for findRoute.
    std::unordered_map<Id, std::uint32_t> routeIndex_;
    std::unordered_map<Id, std::vector<Id>> adjacency_; // For outgoingRoutes.
    struct Edge { std::uint32_t route; std::uint32_t other; };
    std::vector<std::vector<Edge>> out_, in_; // By planet index.
    PlanningOptions planning_;
    void lowerRatios(const Route& route);
    [[nodiscard]] double routeRatio(const Route& route, const RouteWeights& weights) const;
    // Cached A* ratios per weight vector; cleared when routes or coordinates change.
    mutable std::vector<std::pair<RouteWeights, double>> ratioCache_;
    struct LandmarkTable {
        RouteWeights weights;
        std::size_t size{};                            // Planets covered (by index).
        std::size_t count{};                           // Landmarks.
        // Per location v, for each landmark L: d(L, v) then d(v, L), over all
        // routes. One location's values are adjacent, so a bound reads one
        // or two cache lines per location instead of 2 * count arrays.
        std::vector<double> distances;
    };
    mutable std::vector<LandmarkTable> landmarks_;
    const LandmarkTable& landmarkTable(const RouteWeights& weights) const;
    std::vector<double> allDistances(std::uint32_t root, const RouteWeights& weights, bool reverse) const;
    void routeChanged(const Route* before, const Route& after);
    // Edge-cost tables: for a weight vector used by many searches, the cost of
    // every route (infinity when unavailable) in one dense array by route
    // index. The inner loops then read 8 bytes per edge instead of a whole
    // Route record, and touch the record only for edges that improve a
    // location. A table is built once a weight vector has been used by
    // kEdgeTableUses searches (a one-off search does not pay O(routes)), and
    // is kept up to date in place on every route change, block or restore.
    struct EdgeCostTable {
        RouteWeights weights;
        std::size_t uses{};
        std::vector<double> cost;
    };
    mutable std::vector<EdgeCostTable> edgeCosts_;
    [[nodiscard]] const double* edgeCostTable(const RouteWeights& weights) const;
    void refreshEdgeCost(std::uint32_t index);
    // Bound used inside searches: ratio and table resolved once per search.
    double indexBound(std::uint32_t from, std::uint32_t to, double ratio,
                      const LandmarkTable* table) const;

    // Per-location search state, valid where stamp == generation, so a new
    // search starts in O(1) instead of clearing arrays. Leases make nested
    // searches (a search started from a callback) use separate buffers.
    // Not thread-safe: a Galaxy must not be searched from two threads.
    struct Scratch {
        std::vector<std::uint32_t> stamp;
        std::uint32_t generation{};
        std::vector<double> cost;
        std::vector<std::uint32_t> via;
        std::vector<double> bound; // A* bound, computed once per location and search.
        std::vector<ReverseRouteTree::Node> node;
        std::vector<std::vector<std::uint32_t>> front;
    };
    struct ScratchPool {
        std::deque<Scratch> items;
        std::size_t inUse{};
        ScratchPool() = default;
        ScratchPool(const ScratchPool&) {}
        ScratchPool& operator=(const ScratchPool&) { return *this; }
    };
    mutable ScratchPool scratch_;
    class ScratchLease;
    template <class OnSettle>
    void reverseSearch(std::uint32_t target, const RouteWeights& weights, double maxHours,
                       SearchBudget* budget, Scratch& state, std::uint64_t& explored,
                       OnSettle&& onSettle) const;
};

} // namespace chronos
