#include "chronos/galaxy.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace chronos {
bool Galaxy::setPlanetDetails(Id id,double x,double y,double technology,double defense,LocationKind kind) {
    auto it=planets_.find(id);
    if(it==planets_.end() || !std::isfinite(x) || !std::isfinite(y) ||
       !std::isfinite(technology) || technology<0 || !std::isfinite(defense) || defense<0) return false;
    it->second.x=x; it->second.y=y; it->second.technology=technology;
    it->second.defense=defense; it->second.kind=kind; return true;
}
namespace {

bool validProbability(double value) {
    return std::isfinite(value) && value >= 0.0 && value <= 1.0;
}

bool validRoute(const Route& route) {
    return std::isfinite(route.distance) && route.distance >= 0.0 &&
           std::isfinite(route.travelHours) && route.travelHours >= 0.0 &&
           std::isfinite(route.fuelCost) && route.fuelCost >= 0.0 &&
           std::isfinite(route.risk) && route.risk >= 0.0 &&
           std::isfinite(route.capacity) && route.capacity >= 0.0 &&
           validProbability(route.reliability);
}

double edgeCost(const Route& route, const RouteWeights& weights) {
    return weights.distance * route.distance + weights.fuel * route.fuelCost +
           weights.time * route.travelHours + weights.risk * route.risk +
           weights.unreliability * (1.0 - route.reliability);
}

} // namespace

bool Galaxy::addPlanet(Planet planet) {
    if (planets_.contains(planet.id)) return false;
    adjacency_.try_emplace(planet.id);
    planets_.emplace(planet.id, std::move(planet));
    return true;
}

bool Galaxy::setResourceStock(Id planet, ResourceType resource, ResourceStock stock) {
    const auto location = planets_.find(planet);
    if (location == planets_.end()) return false;
    for (const double value : {stock.stored, stock.capacity,
        stock.productionPerDay, stock.consumptionPerDay, stock.importance})
        if (!std::isfinite(value) || value < 0) return false;
    if (stock.stored > stock.capacity) return false;
    location->second.resources[resource] = stock;
    return true;
}

bool Galaxy::addRoute(Route route) {
    if (routes_.contains(route.id) || !planets_.contains(route.from) ||
        !planets_.contains(route.to) || !validRoute(route)) return false;
    adjacency_[route.from].push_back(route.id);
    routes_.emplace(route.id, std::move(route));
    return true;
}

bool Galaxy::setRouteAvailability(Id routeId, bool available) {
    auto it = routes_.find(routeId);
    if (it == routes_.end()) return false;
    if (it->second.available != available) {
        it->second.available = available;
        ++it->second.version;
    }
    return true;
}

bool Galaxy::updateRoute(Id routeId, const Route& replacement) {
    auto it = routes_.find(routeId);
    if (it == routes_.end() || replacement.id != routeId ||
        replacement.from != it->second.from || replacement.to != it->second.to ||
        !validRoute(replacement)) return false;
    Route updated = replacement;
    updated.version = it->second.version + 1;
    it->second = std::move(updated);
    return true;
}

const Planet* Galaxy::findPlanet(Id id) const {
    const auto it = planets_.find(id);
    return it == planets_.end() ? nullptr : &it->second;
}

const Route* Galaxy::findRoute(Id id) const {
    const auto it = routes_.find(id);
    return it == routes_.end() ? nullptr : &it->second;
}

const std::vector<Id>& Galaxy::outgoingRoutes(Id planetId) const {
    static const std::vector<Id> empty;
    const auto it = adjacency_.find(planetId);
    return it == adjacency_.end() ? empty : it->second;
}

std::vector<Id> Galaxy::planetIds() const {
    std::vector<Id> ids;
    ids.reserve(planets_.size());
    for (const auto& [id, planet] : planets_) {
        (void)planet;
        ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

RouteSearchResult Galaxy::shortestRoute(
    Id source, Id destination, const RouteWeights& weights,
    const std::unordered_map<Id, double>* remainingCapacity,
    double requiredCapacity, SearchBudget* budget) const {
    RouteSearchResult result;
    if (!std::isfinite(requiredCapacity) || requiredCapacity < 0.0) return result;
    const double weightValues[] = {weights.distance, weights.fuel, weights.time,
                                   weights.risk, weights.unreliability};
    for (const double weight : weightValues) {
        if (!std::isfinite(weight) || weight < 0.0) return result;
    }
    if (!planets_.contains(source) || !planets_.contains(destination)) return result;
    if (source == destination) {
        RoutePlan plan;
        plan.weightedCost = 0.0;
        result.plan = plan;
        return result;
    }

    struct QueueItem { double cost; Id planet; };
    struct Greater { bool operator()(const QueueItem& a, const QueueItem& b) const {
        return a.cost > b.cost;
    }};
    std::priority_queue<QueueItem, std::vector<QueueItem>, Greater> queue;
    std::unordered_map<Id, double> distance;
    std::unordered_map<Id, Id> previousRoute;
    distance[source] = 0.0;
    queue.push({0.0, source});

    while (!queue.empty()) {
        if (budget && !budget->node()) return result;
        const auto [cost, current] = queue.top();
        queue.pop();
        const auto known = distance.find(current);
        if (known == distance.end() || cost > known->second) continue;
        ++result.nodesExplored;
        if (current == destination) break;
        for (const Id routeId : outgoingRoutes(current)) {
            const Route& route = routes_.at(routeId);
            if (!route.available) continue;
            double routeCapacity = route.capacity;
            if (remainingCapacity) {
                const auto capacity = remainingCapacity->find(route.id);
                if (capacity != remainingCapacity->end()) routeCapacity = capacity->second;
            }
            if (!std::isfinite(routeCapacity) ||
                routeCapacity + 1e-10 < requiredCapacity) continue;
            const double weight = edgeCost(route, weights);
            if (!std::isfinite(weight) || weight < 0.0) continue;
            const double candidate = cost + weight;
            const auto old = distance.find(route.to);
            if (old == distance.end() || candidate < old->second) {
                distance[route.to] = candidate;
                previousRoute[route.to] = routeId;
                queue.push({candidate, route.to});
            }
        }
    }

    if (!distance.contains(destination)) return result;
    RoutePlan plan;
    plan.weightedCost = distance.at(destination);
    plan.nodesExplored = result.nodesExplored;
    Id current = destination;
    while (current != source) {
        const auto prev = previousRoute.find(current);
        if (prev == previousRoute.end()) return result;
        const Route& route = routes_.at(prev->second);
        plan.routeIds.push_back(route.id);
        plan.distance += route.distance;
        plan.travelHours += route.travelHours;
        plan.fuel += route.fuelCost;
        plan.risk += route.risk;
        plan.reliability *= route.reliability;
        current = route.from;
    }
    std::reverse(plan.routeIds.begin(), plan.routeIds.end());
    result.plan = std::move(plan);
    return result;
}

} // namespace chronos
