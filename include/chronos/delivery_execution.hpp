#pragma once
#include "chronos/mission_scheduler.hpp"
#include <unordered_set>

namespace chronos {
struct DeliveryResults {
    std::unordered_map<Id, std::unordered_map<ResourceType, ResourceStock>> stocks;
    std::size_t completed{};
    std::size_t failed{};
    double delivered{};
    double unmetConsumption{};
    double waste{};
    double elapsedHours{};
    double fuelConsumed{};
    std::unordered_map<Id, Spacecraft> spacecraft;
    std::unordered_map<Id, std::string> failureReasons;
};

// Deterministic inventory execution of a fixed schedule starting at time zero.
// Stocks evolve at each pickup/arrival; failed pickups never create cargo.
inline DeliveryResults executeDeliveries(const Galaxy& galaxy,
    const std::vector<Mission>& missions, const MissionSchedule& schedule,
    const std::vector<Spacecraft>* fleet = nullptr) {
    DeliveryResults result;
    for (const auto id : galaxy.planetIds())
        result.stocks.emplace(id, galaxy.findPlanet(id)->resources);
    std::unordered_map<Id, Mission> byId;
    for (const auto& mission : missions)
        if (!byId.emplace(mission.id, mission).second)
            throw std::invalid_argument("Duplicate mission ID");
    for (const auto& mission : missions) {
        if (!std::isfinite(mission.cargoAmount) || mission.cargoAmount < 0 ||
            !std::isfinite(mission.deadline) ||
            !galaxy.findPlanet(mission.origin) || !galaxy.findPlanet(mission.destination))
            throw std::invalid_argument("Invalid mission for inventory execution");
    }
    for (const auto& [id, resources] : result.stocks) {
        (void)id;
        for (const auto& [type, stock] : resources) {
            (void)type;
            for (const double value : {stock.stored, stock.capacity,
                stock.productionPerDay, stock.consumptionPerDay})
                if (!std::isfinite(value) || value < 0)
                    throw std::invalid_argument("Invalid resource stock");
            if (stock.stored > stock.capacity)
                throw std::invalid_argument("Stock exceeds storage capacity");
        }
    }
    if (fleet) {
        for (const auto& ship : *fleet) {
            if (!result.spacecraft.emplace(ship.id, ship).second ||
                !galaxy.findPlanet(ship.location) || !std::isfinite(ship.fuel) ||
                !std::isfinite(ship.fuelCapacity) || ship.fuel < 0 ||
                ship.fuel > ship.fuelCapacity || !std::isfinite(ship.speed) || ship.speed <= 0 || !std::isfinite(ship.availableAt) ||
                !std::isfinite(ship.cargoCapacity) || ship.cargoCapacity < 0)
                throw std::invalid_argument("Invalid fleet");
        }
    }
    struct Journey {
        Id start{};
        double approachFuel{};
        double deliveryFuel{};
        std::size_t order{};
        const ScheduledMission* assignment{};
    };
    std::unordered_map<Id, Journey> journeys;
    enum class Stage { Departure, Pickup, Arrival };
    struct Event { double time; Id id; Stage stage; std::size_t order; };
    std::vector<Event> events;
    std::unordered_set<Id> assigned;
    for (const auto& assignment : schedule.assignments) {
        if (!byId.contains(assignment.missionId) ||
            !assigned.insert(assignment.missionId).second ||
            assignment.cargoRouteIds.size() > assignment.routeIds.size())
            throw std::invalid_argument("Invalid delivery assignment");
        double speed = 1.0;
        if (fleet) {
            const auto ship = result.spacecraft.find(assignment.spacecraftId);
            if (ship == result.spacecraft.end())
                throw std::invalid_argument("Unknown spacecraft");
            speed = ship->second.speed;
        }
        double pickup = assignment.departure;
        const auto approachCount = assignment.routeIds.size() - assignment.cargoRouteIds.size();
        for (std::size_t index = 0; index < approachCount; ++index) {
            const auto* route = galaxy.findRoute(assignment.routeIds[index]);
            if (!route) throw std::invalid_argument("Unknown approach route");
            pickup += route->travelHours / speed;
        }
        if (!std::isfinite(pickup) || !std::isfinite(assignment.arrival) ||
            pickup < 0 || assignment.arrival < pickup)
            throw std::invalid_argument("Invalid delivery times");
        Journey journey;
        journey.order = journeys.size();
        journey.assignment = &assignment;
        if (fleet) {
            const auto& mission = byId.at(assignment.missionId);
            if (!result.spacecraft.contains(assignment.spacecraftId))
                throw std::invalid_argument("Unknown spacecraft");
            Id position = mission.origin;
            if (!assignment.routeIds.empty()) {
                const auto* first = galaxy.findRoute(assignment.routeIds.front());
                if (!first) throw std::invalid_argument("Unknown route");
                position = first->from;
            }
            journey.start = position;
            double duration = 0;
            for (std::size_t index = 0; index < assignment.routeIds.size(); ++index) {
                if (index == approachCount && position != mission.origin)
                    throw std::invalid_argument("Approach does not reach cargo origin");
                const auto* route = galaxy.findRoute(assignment.routeIds[index]);
                if (!route || route->from != position)
                    throw std::invalid_argument("Disconnected route");
                if (index >= approachCount &&
                    assignment.cargoRouteIds[index - approachCount] != route->id)
                    throw std::invalid_argument("Invalid cargo route suffix");
                position = route->to;
                duration += route->travelHours / speed;
                if (index < approachCount) journey.approachFuel += route->fuelCost;
                else journey.deliveryFuel += route->fuelCost;
            }
            if (position != mission.destination ||
                (approachCount == assignment.routeIds.size() && position != mission.origin) ||
                !std::isfinite(assignment.departure) || assignment.departure < 0 ||
                std::abs(assignment.departure + duration - assignment.arrival) > 1e-8)
                throw std::invalid_argument("Inconsistent route or timing");
            events.push_back({assignment.departure, assignment.missionId, Stage::Departure, journey.order});
        }
        journeys.emplace(assignment.missionId, journey);
        events.push_back({pickup, assignment.missionId, Stage::Pickup, journey.order});
        events.push_back({assignment.arrival, assignment.missionId, Stage::Arrival, journey.order});
    }
    std::sort(events.begin(), events.end(), [](const Event& a, const Event& b) {
        if (a.time != b.time) return a.time < b.time;
        if (a.order != b.order) return a.order < b.order;
        return a.stage < b.stage;
    });
    std::unordered_set<Id> loaded;
    std::unordered_set<Id> started;
    std::unordered_map<Id, Id> busy;
    for (const auto& event : events) {
        const double days = (event.time - result.elapsedHours) / 24.0;
        for (auto& [id, resources] : result.stocks) {
            (void)id;
            for (auto& [type, stock] : resources) {
                (void)type;
                const double projected = stock.stored +
                    (stock.productionPerDay - stock.consumptionPerDay) * days;
                result.unmetConsumption += std::max(0.0, -projected);
                result.waste += std::max(0.0, projected - stock.capacity);
                stock.stored = std::clamp(projected, 0.0, stock.capacity);
            }
        }
        result.elapsedHours = event.time;
        const auto& mission = byId.at(event.id);
        const auto& journey = journeys.at(event.id);
        Spacecraft* ship = fleet ? &result.spacecraft.at(journey.assignment->spacecraftId) : nullptr;
        if (event.stage == Stage::Departure) {
            std::string reason;
            if (busy.contains(ship->id) || ship->availableAt > event.time)
                reason = "Spacecraft unavailable";
            else if (ship->location != journey.start)
                reason = "Spacecraft at a different location";
            else if (ship->cargoCapacity < mission.cargoAmount)
                reason = "Cargo exceeds spacecraft capacity";
            else if (ship->fuel < journey.approachFuel + journey.deliveryFuel)
                reason = "Insufficient fuel";
            for (const auto routeId : journey.assignment->routeIds)
                if (!galaxy.findRoute(routeId)->available) reason = "Route unavailable";
            if (!reason.empty()) {
                ++result.failed;
                result.failureReasons.emplace(event.id, reason);
                continue;
            }
            started.insert(event.id);
            busy.emplace(ship->id, event.id);
            ship->fuel -= journey.approachFuel;
            result.fuelConsumed += journey.approachFuel;
            continue;
        }
        if (ship && !started.contains(event.id)) continue;
        if (event.stage == Stage::Pickup) {
            if (ship) {
                ship->location = mission.origin;
                ship->availableAt = event.time;
            }
            auto& source = result.stocks.at(mission.origin);
            const auto stock = source.find(mission.cargoType);
            if (stock == source.end() || stock->second.stored < mission.cargoAmount) {
                ++result.failed;
                result.failureReasons.emplace(event.id, "Insufficient source stock");
                if (ship) { busy.erase(ship->id); started.erase(event.id); }
                continue;
            }
            if (ship) {
                ship->fuel -= journey.deliveryFuel;
                result.fuelConsumed += journey.deliveryFuel;
                ship->availableAt = journey.assignment->arrival;
            }
            stock->second.stored -= mission.cargoAmount;
            loaded.insert(event.id);
        } else if (loaded.erase(event.id)) {
            if (ship) {
                ship->location = mission.destination;
                ship->availableAt = event.time;
                busy.erase(ship->id);
                started.erase(event.id);
            }
            auto& destination = result.stocks.at(mission.destination);
            const auto stock = destination.find(mission.cargoType);
            if (stock == destination.end()) {
                result.waste += mission.cargoAmount;
                ++result.failed;
                continue;
            }
            const double accepted = std::min(mission.cargoAmount,
                stock->second.capacity - stock->second.stored);
            stock->second.stored += accepted;
            result.delivered += accepted;
            result.waste += mission.cargoAmount - accepted;
            if (accepted == mission.cargoAmount && event.time <= mission.deadline)
                ++result.completed;
            else ++result.failed;
        }
    }
    return result;
}
} // namespace chronos
