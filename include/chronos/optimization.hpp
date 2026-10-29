#pragma once

#include "chronos/model.hpp"
#include "chronos/galaxy.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace chronos {

struct FlowResult {
    double flow{};
    double cost{};
    std::uint64_t augmentations{};
};

struct FlowEdgeHandle { std::size_t from{}; std::size_t index{}; };

// Residual network for minimum-cost flow. Build the super-source/sink network
// from current supplies, route capacities/costs, and demand penalties.
class MinCostFlow {
public:
    explicit MinCostFlow(std::size_t nodeCount);
    bool addEdge(std::size_t from, std::size_t to, double capacity, double cost);
    [[nodiscard]] FlowEdgeHandle addTrackedEdge(
        std::size_t from, std::size_t to, double capacity, double cost);
    [[nodiscard]] double edgeFlow(FlowEdgeHandle handle) const;
    [[nodiscard]] FlowResult solve(std::size_t source, std::size_t sink,
                                   double flowLimit);
private:
    struct Edge {
        std::size_t to;
        std::size_t reverse;
        double capacity;
        double initialCapacity;
        double cost;
    };
    std::vector<std::vector<Edge>> graph_;
};

struct FacilitySelection {
    std::vector<Id> facilityIds;
    std::uint64_t totalCost{};
    double totalValue{};
};

// 0/1 knapsack. The value passed for each facility is the documented
// weighted estimate of its development effects.
[[nodiscard]] FacilitySelection chooseFacilities(
    const std::vector<FacilityOption>& facilities,
    const std::vector<double>& values,
    std::uint64_t budget);

struct ResourceSupply { Id planet{}; double amount{}; };
struct ResourceDemand { Id planet{}; double amount{}; };
struct ResourceShipment { Id route{}; double amount{}; };
struct ResourceAllocationInput {
    ResourceType resource{ResourceType::Food};
    std::vector<ResourceSupply> supplies;
    std::vector<ResourceDemand> demands;
    double shortagePenalty{1000.0};
    RouteWeights routeWeights{.distance = 1.0, .fuel = 1.0,
                              .time = 0.0, .risk = 10.0,
                              .unreliability = 10.0};
};
struct ResourceAllocationResult {
    double requested{};
    double delivered{};
    double shortage{};
    double totalCost{};
    std::vector<ResourceShipment> shipments;
    FlowResult flowStats;
    std::uint64_t candidateRoutesEvaluated{};
};

struct ResourceForecast {
    Id planet{};
    ResourceType resource{ResourceType::Food};
    double projectedStock{};
    double daysUntilShortage{std::numeric_limits<double>::infinity()};
    double predictedWaste{};
};

[[nodiscard]] std::vector<ResourceForecast> forecastResources(
    const Galaxy& galaxy, double horizonDays);
[[nodiscard]] ResourceAllocationInput makeForecastAllocation(
    const Galaxy& galaxy, ResourceType resource, double horizonDays,
    double shortagePenalty, RouteWeights routeWeights);

// Builds and solves a single-resource network. A shortage arc to each
// destination carries a penalty, keeping the optimization feasible.
[[nodiscard]] ResourceAllocationResult allocateResource(
    const Galaxy& galaxy, const ResourceAllocationInput& input);

} // namespace chronos
