#include "chronos/optimization.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <stdexcept>

namespace chronos {

MinCostFlow::MinCostFlow(std::size_t nodeCount) : graph_(nodeCount) {}

bool MinCostFlow::addEdge(std::size_t from, std::size_t to,
                          double capacity, double cost) {
    if (from >= graph_.size() || to >= graph_.size() || from == to ||
        !std::isfinite(capacity) || capacity < 0.0 ||
        !std::isfinite(cost) || cost < 0.0) return false;
    (void)addTrackedEdge(from, to, capacity, cost);
    return true;
}

FlowEdgeHandle MinCostFlow::addTrackedEdge(std::size_t from, std::size_t to,
                                           double capacity, double cost) {
    if (from >= graph_.size() || to >= graph_.size() || from == to ||
        !std::isfinite(capacity) || capacity < 0.0 ||
        !std::isfinite(cost) || cost < 0.0)
        throw std::invalid_argument("Invalid min-cost flow edge");
    const FlowEdgeHandle handle{from, graph_[from].size()};
    const std::size_t forwardReverse = graph_[to].size();
    const std::size_t backwardReverse = graph_[from].size();
    graph_[from].push_back({to, forwardReverse, capacity, capacity, cost});
    graph_[to].push_back({from, backwardReverse, 0.0, 0.0, -cost});
    return handle;
}

double MinCostFlow::edgeFlow(FlowEdgeHandle handle) const {
    if (handle.from >= graph_.size() || handle.index >= graph_[handle.from].size())
        throw std::out_of_range("Invalid min-cost flow edge handle");
    const Edge& edge = graph_[handle.from][handle.index];
    return edge.initialCapacity - edge.capacity;
}

FlowResult MinCostFlow::solve(std::size_t source, std::size_t sink,
                              double flowLimit) {
    if (source >= graph_.size() || sink >= graph_.size() || source == sink ||
        !std::isfinite(flowLimit) || flowLimit < 0.0)
        throw std::invalid_argument("Invalid min-cost flow request");

    FlowResult result;
    const std::size_t n = graph_.size();
    constexpr double eps = 1e-10; // Capacity tolerance.
    // Distance tolerance relative to the cost magnitude: with large costs an
    // absolute 1e-10 lets rounding form tiny negative cycles and SPFA loops.
    double costMagnitude = 1.0;
    for (const auto& edges : graph_)
        for (const auto& edge : edges) costMagnitude = std::max(costMagnitude, std::abs(edge.cost));
    const double costEps = 1e-12 * costMagnitude * static_cast<double>(std::max<std::size_t>(n, 1));
    while (result.flow + eps < flowLimit) {
        std::vector<double> dist(n, std::numeric_limits<double>::infinity());
        std::vector<std::size_t> parentNode(n, n), parentEdge(n, 0);
        std::vector<bool> inQueue(n, false);
        std::vector<std::size_t> relaxations(n, 0);
        std::queue<std::size_t> queue;
        dist[source] = 0.0;
        queue.push(source);
        inQueue[source] = true;

        // SPFA handles negative reverse-edge costs in the residual graph.
        while (!queue.empty()) {
            const auto u = queue.front();
            queue.pop();
            inQueue[u] = false;
            for (std::size_t i = 0; i < graph_[u].size(); ++i) {
                const Edge& edge = graph_[u][i];
                if (edge.capacity <= eps || dist[u] + edge.cost >= dist[edge.to] - costEps)
                    continue;
                // A node improved n times lies on a negative cycle, which the
                // successive-shortest-path invariant rules out except through
                // rounding: stop relaxing it instead of looping forever.
                if (++relaxations[edge.to] > n) continue;
                dist[edge.to] = dist[u] + edge.cost;
                parentNode[edge.to] = u;
                parentEdge[edge.to] = i;
                if (!inQueue[edge.to]) {
                    queue.push(edge.to);
                    inQueue[edge.to] = true;
                }
            }
        }
        if (!std::isfinite(dist[sink])) break;

        double pushed = flowLimit - result.flow;
        for (std::size_t v = sink; v != source; v = parentNode[v]) {
            if (parentNode[v] == n) { pushed = 0.0; break; }
            pushed = std::min(pushed, graph_[parentNode[v]][parentEdge[v]].capacity);
        }
        if (pushed <= eps) break;
        for (std::size_t v = sink; v != source; v = parentNode[v]) {
            Edge& edge = graph_[parentNode[v]][parentEdge[v]];
            edge.capacity -= pushed;
            graph_[v][edge.reverse].capacity += pushed;
        }
        result.flow += pushed;
        result.cost += pushed * dist[sink];
        ++result.augmentations;
    }
    return result;
}

FacilitySelection chooseFacilities(const std::vector<FacilityOption>& facilities,
                                   const std::vector<double>& values,
                                   std::uint64_t budget) {
    if (facilities.size() != values.size())
        throw std::invalid_argument("Each facility needs one value");
    std::uint64_t usefulBudget=0;
    for(const auto& facility:facilities)
        if(facility.constructionCost<=budget)
            usefulBudget+=std::min(facility.constructionCost,budget-usefulBudget);
    budget=std::min(budget,usefulBudget);
    if (budget > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max() - 1))
        throw std::length_error("Budget exceeds addressable DP table");

    const std::size_t capacity = static_cast<std::size_t>(budget);
    // Refuse an impractical exact table before allocating it. The adaptive
    // planner can instead use the bounded-space density heuristic.
    const long double bytes=(static_cast<long double>(capacity)+1)*sizeof(double)+
        static_cast<long double>(facilities.size())*((capacity/8)+1+sizeof(std::vector<bool>));
    if(bytes>256.0L*1024*1024) throw std::length_error("Exact knapsack exceeds 256 MiB table budget");
    std::vector<double> best(capacity + 1, 0.0);
    std::vector<std::vector<bool>> take(facilities.size(),
                                       std::vector<bool>(capacity + 1, false));
    for (std::size_t i = 0; i < facilities.size(); ++i) {
        if (!std::isfinite(values[i]) || values[i] < 0.0)
            throw std::invalid_argument("Facility values must be finite and nonnegative");
        if (facilities[i].constructionCost > budget) continue;
        const auto cost = static_cast<std::size_t>(facilities[i].constructionCost);
        for (std::size_t b = capacity + 1; b-- > cost;) {
            const double candidate = best[b - cost] + values[i];
            if (candidate > best[b]) {
                best[b] = candidate;
                take[i][b] = true;
            }
        }
    }

    FacilitySelection result;
    result.totalValue = best[capacity];
    std::size_t remaining = capacity;
    for (std::size_t i = facilities.size(); i-- > 0;) {
        if (take[i][remaining]) {
            result.facilityIds.push_back(facilities[i].id);
            remaining -= static_cast<std::size_t>(facilities[i].constructionCost);
            result.totalCost += facilities[i].constructionCost;
        }
    }
    std::reverse(result.facilityIds.begin(), result.facilityIds.end());
    return result;
}

ResourceAllocationResult allocateResource(
    const Galaxy& galaxy, const ResourceAllocationInput& input) {
    if (!std::isfinite(input.shortagePenalty) || input.shortagePenalty < 0.0)
        throw std::invalid_argument("Shortage penalty must be finite and nonnegative");
    const double weights[] = {input.routeWeights.distance, input.routeWeights.fuel,
        input.routeWeights.time, input.routeWeights.risk,
        input.routeWeights.unreliability};
    for (const double weight : weights) {
        if (!std::isfinite(weight) || weight < 0.0)
            throw std::invalid_argument("Route weights must be finite and nonnegative");
    }

    ResourceAllocationResult result;
    for (const auto& demand : input.demands) {
        if (!std::isfinite(demand.amount) || demand.amount < 0.0 ||
            !galaxy.findPlanet(demand.planet))
            throw std::invalid_argument("Invalid resource demand");
        result.requested += demand.amount;
    }
    for (const auto& supply : input.supplies) {
        if (!std::isfinite(supply.amount) || supply.amount < 0.0 ||
            !galaxy.findPlanet(supply.planet))
            throw std::invalid_argument("Invalid resource supply");
    }
    if (result.requested == 0.0) return result;

    const auto planets = galaxy.planetIds();
    std::unordered_map<Id, std::size_t> nodeOf;
    nodeOf.reserve(planets.size());
    for (std::size_t i = 0; i < planets.size(); ++i) nodeOf.emplace(planets[i], i + 1);
    const std::size_t source = 0;
    const std::size_t sink = planets.size() + 1;
    MinCostFlow network(sink + 1);

    for (const auto& supply : input.supplies)
        network.addEdge(source, nodeOf.at(supply.planet), supply.amount, 0.0);

    std::vector<std::pair<Id, FlowEdgeHandle>> routeHandles;
    for (const Id from : planets) {
        for (const Id routeId : galaxy.outgoingRoutes(from)) {
            const Route* route = galaxy.findRoute(routeId);
            if (!route || !route->available || route->from == route->to) continue;
            const double routeCost = input.routeWeights.distance * route->distance +
                input.routeWeights.fuel * route->fuelCost +
                input.routeWeights.time * route->travelHours +
                input.routeWeights.risk * route->risk +
                input.routeWeights.unreliability * (1.0 - route->reliability);
            const auto handle = network.addTrackedEdge(
                nodeOf.at(route->from), nodeOf.at(route->to), route->capacity, routeCost);
            routeHandles.emplace_back(routeId, handle);
        }
    }

    std::vector<FlowEdgeHandle> shortageHandles;
    shortageHandles.reserve(input.demands.size());
    for (const auto& demand : input.demands) {
        const auto node = nodeOf.at(demand.planet);
        network.addEdge(node, sink, demand.amount, 0.0);
        shortageHandles.push_back(network.addTrackedEdge(
            source, node, demand.amount, input.shortagePenalty));
    }

    result.flowStats = network.solve(source, sink, result.requested);
    for (const auto handle : shortageHandles) result.shortage += network.edgeFlow(handle);
    result.delivered = std::max(0.0, result.requested - result.shortage);
    result.totalCost = result.flowStats.cost;
    for (const auto& [routeId, handle] : routeHandles) {
        const double amount = network.edgeFlow(handle);
        if (amount > 1e-10) result.shipments.push_back({routeId, amount});
    }
    return result;
}

std::vector<ResourceForecast> forecastResources(const Galaxy& galaxy,
                                                double horizonDays) {
    if (!std::isfinite(horizonDays) || horizonDays < 0.0)
        throw std::invalid_argument("Forecast horizon must be finite and nonnegative");
    std::vector<ResourceForecast> forecasts;
    for (const Id planetId : galaxy.planetIds()) {
        const Planet* planet = galaxy.findPlanet(planetId);
        for (const auto& [resource, stock] : planet->resources) {
            const double values[] = {stock.stored, stock.capacity,
                stock.productionPerDay, stock.consumptionPerDay};
            for (const double value : values) {
                if (!std::isfinite(value) || value < 0.0)
                    throw std::invalid_argument("Planet resource values must be finite and nonnegative");
            }
            const double dailyNet = stock.productionPerDay - stock.consumptionPerDay;
            const double projected = stock.stored + dailyNet * horizonDays;
            ResourceForecast forecast;
            forecast.planet = planetId;
            forecast.resource = resource;
            forecast.projectedStock = projected;
            forecast.predictedWaste = std::max(0.0, projected - stock.capacity);
            if (dailyNet < 0.0) {
                forecast.daysUntilShortage = stock.stored / -dailyNet;
            }
            forecasts.push_back(forecast);
        }
    }
    return forecasts;
}

ResourceAllocationInput makeForecastAllocation(
    const Galaxy& galaxy, ResourceType resource, double horizonDays,
    double shortagePenalty, RouteWeights routeWeights) {
    if (!std::isfinite(horizonDays) || horizonDays < 0.0)
        throw std::invalid_argument("Forecast horizon must be finite and nonnegative");
    ResourceAllocationInput input;
    input.resource = resource;
    input.shortagePenalty = shortagePenalty;
    input.routeWeights = routeWeights;
    for (const Id planetId : galaxy.planetIds()) {
        const Planet* planet = galaxy.findPlanet(planetId);
        const auto stockIt = planet->resources.find(resource);
        if (stockIt == planet->resources.end()) continue;
        const ResourceStock& stock = stockIt->second;
        const double net = stock.stored +
            (stock.productionPerDay - stock.consumptionPerDay) * horizonDays;
        if (!std::isfinite(net) || !std::isfinite(stock.stored) ||
            !std::isfinite(stock.capacity) || !std::isfinite(stock.productionPerDay) ||
            !std::isfinite(stock.consumptionPerDay) || stock.stored < 0.0 ||
            stock.capacity < 0.0 || stock.productionPerDay < 0.0 ||
            stock.consumptionPerDay < 0.0)
            throw std::invalid_argument("Planet resource values must be finite and nonnegative");
        const double reserve = stock.consumptionPerDay * horizonDays;
        const double availableSurplus = std::max(0.0, net - reserve);
        if (availableSurplus > 0.0)
            input.supplies.push_back({planetId, availableSurplus});
        else if (net < 0.0) input.demands.push_back({planetId, -net});
    }
    return input;
}

} // namespace chronos
