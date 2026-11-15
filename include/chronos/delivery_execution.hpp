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
};

// Deterministic inventory execution of a fixed schedule starting at time zero.
// Stocks evolve at each pickup/arrival; failed pickups never create cargo.
inline DeliveryResults executeDeliveries(const Galaxy& galaxy,
    const std::vector<Mission>& missions, const MissionSchedule& schedule) {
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
    struct Event { double time; Id id; bool arrival; };
    std::vector<Event> events;
    std::unordered_set<Id> assigned;
    for (const auto& assignment : schedule.assignments) {
        if (!byId.contains(assignment.missionId) ||
            !assigned.insert(assignment.missionId).second ||
            assignment.cargoRouteIds.size() > assignment.routeIds.size())
            throw std::invalid_argument("Invalid delivery assignment");
        double pickup = assignment.departure;
        const auto approachCount = assignment.routeIds.size() - assignment.cargoRouteIds.size();
        for (std::size_t index = 0; index < approachCount; ++index) {
            const auto* route = galaxy.findRoute(assignment.routeIds[index]);
            if (!route) throw std::invalid_argument("Unknown approach route");
            pickup += route->travelHours;
        }
        if (!std::isfinite(pickup) || !std::isfinite(assignment.arrival) ||
            pickup < 0 || assignment.arrival < pickup)
            throw std::invalid_argument("Invalid delivery times");
        events.push_back({pickup, assignment.missionId, false});
        events.push_back({assignment.arrival, assignment.missionId, true});
    }
    std::sort(events.begin(), events.end(), [](const Event& a, const Event& b) {
        if (a.time != b.time) return a.time < b.time;
        // At equal times execute mission IDs in order, pickup before own arrival.
        if (a.id != b.id) return a.id < b.id;
        return a.arrival < b.arrival;
    });
    std::unordered_set<Id> loaded;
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
        if (!event.arrival) {
            auto& source = result.stocks.at(mission.origin);
            const auto stock = source.find(mission.cargoType);
            if (stock == source.end() || stock->second.stored < mission.cargoAmount) {
                ++result.failed;
                continue;
            }
            stock->second.stored -= mission.cargoAmount;
            loaded.insert(event.id);
        } else if (loaded.erase(event.id)) {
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
