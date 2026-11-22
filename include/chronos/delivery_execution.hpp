#pragma once
#include "chronos/mission_scheduler.hpp"
#include "chronos/resource_event.hpp"
#include "chronos/resource_response.hpp"
#include "chronos/timed_route_event.hpp"
#include "chronos/urgent_replanning.hpp"
#include <chrono>
#include <unordered_set>

namespace chronos {
struct ResponseOptions {
    bool enabled{};
    double horizonDays{5};
    MissionRouteProfiles profiles;
};
struct DeliveryResults {
    std::vector<Mission> responseMissions;
    std::vector<ScheduledMission> responseAssignments;
    std::size_t responseAttempts{};
    double responseMilliseconds{};
    std::uint64_t responseNodes{};
    std::uint64_t responseCandidates{};
    std::unordered_map<Id, std::unordered_map<ResourceType, ResourceStock>> stocks;
    std::size_t completed{};
    std::vector<Id> completedMissionIds;
    std::size_t failed{};
    double delivered{};
    double unmetConsumption{};
    double waste{};
    double elapsedHours{};
    std::size_t eventsHandled{};
    std::size_t stockUpdates{};
    double fuelConsumed{};
    double distanceTravelled{};
    double transportationCost{};
    double accumulatedRisk{};
    double flightHours{};
    std::vector<ScheduledMission> repairedAssignments;
    std::size_t invalidatedPlans{};
    double repairMilliseconds{};
    std::uint64_t repairNodes{};
    std::vector<Id> completedFacilities;
    std::unordered_map<Id,std::uint64_t> population;
    std::unordered_map<Id,double> strategicImportance;
    std::unordered_map<Id, Spacecraft> spacecraft;
    std::unordered_map<Id, std::string> failureReasons;
};

// Deterministic execution from time zero, with optional event-driven supply responses.
// Stocks evolve at each pickup/arrival; failed pickups never create cargo.
inline DeliveryResults executeDeliveries(const Galaxy& originalGalaxy,
    const std::vector<Mission>& missions, const MissionSchedule& schedule,
    const std::vector<Spacecraft>* fleet = nullptr,
    const std::vector<ResourceEvent>& resourceEvents = {},
    std::optional<double> untilHours = std::nullopt,
    const ResponseOptions& responseOptions = {},
    const std::vector<FacilityOption>& construction = {},
    const std::vector<TimedRouteEvent>& routeEvents = {}) {
    if(!routeEvents.empty() && (!fleet || !untilHours))
        throw std::invalid_argument("Route event execution requires fleet and explicit horizon");
    std::optional<Galaxy> mutableGalaxy;
    if(!routeEvents.empty()) mutableGalaxy=originalGalaxy;
    const Galaxy& galaxy=mutableGalaxy ? *mutableGalaxy : originalGalaxy;
    if (untilHours && (!std::isfinite(*untilHours) || *untilHours < 0))
        throw std::invalid_argument("Simulation horizon must be finite and nonnegative");
    if (responseOptions.enabled && (!fleet || !untilHours ||
        !std::isfinite(responseOptions.horizonDays) || responseOptions.horizonDays <= 0 ||
        !std::isfinite(responseOptions.horizonDays * 24)))
        throw std::invalid_argument("Reactive execution requires fleet, end time, and positive forecast horizon");
    DeliveryResults result;
    std::optional<Galaxy> planningSnapshot;
    if (responseOptions.enabled) planningSnapshot = galaxy;
    for (const auto id : galaxy.planetIds()) {
        const auto* planet = galaxy.findPlanet(id);
        result.stocks.emplace(id,planet->resources);
        result.population.emplace(id,planet->population);
        result.strategicImportance.emplace(id,planet->strategicImportance);
    }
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
                !std::isfinite(ship.cargoCapacity) || ship.cargoCapacity < 0 || !std::isfinite(ship.operatingCostPerHour) || ship.operatingCostPerHour < 0)
                throw std::invalid_argument("Invalid fleet");
        }
    }
    struct Journey {
        Id start{};
        double approachFuel{};
        double deliveryFuel{};
        std::size_t order{};
        ScheduledMission assignment;
    };
    std::unordered_map<Id, Journey> journeys;
    RouteDecisionIndex routeIndex;
    std::size_t nextOrder=0;
    enum class Stage { NetworkChange, ResourceChange, Construction, Departure, Pickup, Arrival, Response };
    struct Event { double time; Id id; Stage stage; std::size_t order; };
    std::vector<Event> events;
    std::unordered_set<Id> assigned;
    auto addAssignment = [&](const ScheduledMission& assignment) {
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
        journey.order = nextOrder++;
        journey.assignment = assignment;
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
        if(!routeEvents.empty()) routeIndex.registerPlan(galaxy,assignment);
        events.push_back({pickup, assignment.missionId, Stage::Pickup, journey.order});
        events.push_back({assignment.arrival, assignment.missionId, Stage::Arrival, journey.order});
    };
    for (const auto& assignment : schedule.assignments) addAssignment(assignment);
    for(std::size_t i=0;i<routeEvents.size();++i) {
        const auto& event=routeEvents[i];
        if(!std::isfinite(event.time) || event.time<0 || !galaxy.findRoute(event.change.routeId) ||
           !std::isfinite(event.change.newRisk) || event.change.newRisk<0 || event.change.newRisk>1)
            throw std::invalid_argument("Invalid timed route event");
        events.push_back({event.time,0,Stage::NetworkChange,i});
    }
    for (std::size_t index = 0; index < resourceEvents.size(); ++index) {
        const auto& change = resourceEvents[index];
        const auto planet = result.stocks.find(change.planet);
        if (!std::isfinite(change.time) || change.time < 0 ||
            !std::isfinite(change.value) || change.value < 0 ||
            planet == result.stocks.end() || !planet->second.contains(change.resource))
            throw std::invalid_argument("Invalid resource event");
        events.push_back({change.time, 0, Stage::ResourceChange, index});
        if (responseOptions.enabled)
            events.push_back({change.time, 0, Stage::Response, index});
    }
    std::unordered_set<Id> facilityIds;
    for (std::size_t index = 0; index < construction.size(); ++index) {
        const auto& facility = construction[index];
        const auto* planet = galaxy.findPlanet(facility.planet);
        if (!facilityIds.insert(facility.id).second || !planet)
            throw std::invalid_argument("Invalid construction target or duplicate facility");
        for (const auto gain : {facility.resourceImpact,facility.populationImpact,
            facility.energyImpact,facility.strategicValue})
            if (!std::isfinite(gain) || gain < 0)
                throw std::invalid_argument("Invalid facility impact");
        if (facility.populationImpact > 9007199254740991.0 ||
            std::floor(facility.populationImpact) != facility.populationImpact)
            throw std::invalid_argument("Population gain must be an exact nonnegative integer");
        if ((facility.resourceImpact > 0 && !planet->resources.contains(facility.resource)) ||
            (facility.energyImpact > 0 && !planet->resources.contains(ResourceType::Energy)))
            throw std::invalid_argument("Facility requires resource storage");
        events.push_back({static_cast<double>(facility.constructionDays)*24.0,
            facility.id,Stage::Construction,index});
    }
    auto earlier = [](const Event& a, const Event& b) {
        if (a.time != b.time) return a.time < b.time;
        if ((a.stage == Stage::NetworkChange) != (b.stage == Stage::NetworkChange))
            return a.stage == Stage::NetworkChange;
        if ((a.stage == Stage::ResourceChange) != (b.stage == Stage::ResourceChange))
            return a.stage == Stage::ResourceChange;
        if ((a.stage == Stage::Construction) != (b.stage == Stage::Construction))
            return a.stage == Stage::Construction;
        if ((a.stage == Stage::Response) != (b.stage == Stage::Response))
            return b.stage == Stage::Response;
        if (a.order != b.order) return a.order < b.order;
        return a.stage < b.stage;
    };
    std::sort(events.begin(), events.end(), earlier);
    const double finalEventTime = events.empty() ? 0.0 : events.back().time;
    if (untilHours && *untilHours < finalEventTime)
        throw std::invalid_argument("Simulation horizon precedes a scheduled arrival or event");
    const double endTime = untilHours.value_or(finalEventTime);
    std::unordered_map<Id, std::unordered_map<ResourceType, double>> advancedAt;
    auto advanceStock = [&](Id planet, ResourceType resource, double time) {
        auto& stock = result.stocks.at(planet).at(resource);
        auto& previous = advancedAt[planet][resource];
        if (time == previous) return;
        const double projected = stock.stored +
            (stock.productionPerDay - stock.consumptionPerDay) * ((time - previous) / 24.0);
        if (!std::isfinite(projected))
            throw std::invalid_argument("Inventory arithmetic overflow");
        result.unmetConsumption += std::max(0.0, -projected);
        result.waste += std::max(0.0, projected - stock.capacity);
        stock.stored = std::clamp(projected, 0.0, stock.capacity);
        previous = time;
        ++result.stockUpdates;
    };
    auto later = [&](const Event& a, const Event& b) { return earlier(b,a); };
    std::priority_queue<Event,std::vector<Event>,decltype(later)> queue(later, std::move(events));
    events.clear();
    std::unordered_set<Id> finishedMissions;
    std::unordered_set<Id> pickedUp;
    Id nextMissionId = 1;
    std::unordered_set<Id> loaded;
    std::unordered_set<Id> started;
    std::unordered_map<Id, Id> busy;
    while (!queue.empty()) {
        const Event event = queue.top();
        queue.pop();
        result.elapsedHours = event.time;
        if(event.stage==Stage::NetworkChange) {
            const auto begin=std::chrono::steady_clock::now();
            const auto& change=routeEvents[event.order].change;
            const auto response=applyRouteEvent(*mutableGalaxy,routeIndex,change);
            if(!response.applied) throw std::invalid_argument("Cannot apply route event");
            if(planningSnapshot) planningSnapshot->updateRoute(change.routeId,*galaxy.findRoute(change.routeId));
            ++result.eventsHandled;
            std::unordered_map<Id,double> affectedShips;
            for(auto id:response.missionsToReplan) if(!started.contains(id) && !finishedMissions.contains(id)) {
                const auto& a=journeys.at(id).assignment;
                auto [it,added]=affectedShips.emplace(a.spacecraftId,a.departure);
                if(!added) it->second=std::min(it->second,a.departure);
            }
            std::vector<Id> invalid;
            std::vector<ScheduledMission> retained;
            std::unordered_set<Id> committed;
            for(const auto& [id,journey]:journeys) {
                const auto& a=journey.assignment;
                const auto affected=affectedShips.find(a.spacecraftId);
                const bool pending=!started.contains(id) && !finishedMissions.contains(id);
                if(pending && affected!=affectedShips.end() && a.departure>=affected->second) invalid.push_back(id);
                else {
                    if(pending || pickedUp.contains(id) || started.contains(id)) retained.push_back(a);
                    if(pending || started.contains(id)) committed.insert(a.spacecraftId);
                }
            }
            std::sort(invalid.begin(),invalid.end());
            result.invalidatedPlans+=invalid.size();
            if(!invalid.empty()) {
                auto snapshot=galaxy;
                for(auto& [id,stocks]:result.stocks) for(auto& [resource,stock]:stocks) {
                    advanceStock(id,resource,event.time);
                    snapshot.setResourceStock(id,resource,stock);
                }
                std::vector<Mission> affected;
                for(auto id:invalid) {
                    auto mission=byId.at(id); mission.deadline=std::min(mission.deadline,endTime);
                    affected.push_back(mission);
                    routeIndex.removePlan(id); journeys.erase(id); assigned.erase(id);
                }
                std::vector<Spacecraft> freeShips;
                for(const auto& [id,ship]:result.spacecraft)
                    if(!busy.contains(id) && !committed.contains(id)) freeShips.push_back(ship);
                std::sort(freeShips.begin(),freeShips.end(),[](const auto& a,const auto& b){return a.id<b.id;});
                const auto repair=repairUrgentMissions(snapshot,freeShips,affected,event.time,affected.size(),{},retained);
                result.repairNodes+=repair.schedule.routeNodesExplored;
                for(auto id:repair.schedule.unscheduledMissionIds) {
                    ++result.failed; finishedMissions.insert(id);
                    result.failureReasons[id]="No feasible route-event repair";
                }
                for(const auto& assignment:repair.schedule.assignments) {
                    result.repairedAssignments.push_back(assignment);
                    addAssignment(assignment);
                }
                for(const auto& added:events) queue.push(added);
                events.clear();
            }
            result.repairMilliseconds+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
            continue;
        }
        if (event.stage == Stage::ResourceChange) {
            const auto& change = resourceEvents[event.order];
            advanceStock(change.planet, change.resource, event.time);
            auto& stock = result.stocks.at(change.planet).at(change.resource);
            switch (change.type) {
            case ResourceEventType::SetProduction:
                stock.productionPerDay = change.value;
                break;
            case ResourceEventType::SetConsumption:
                stock.consumptionPerDay = change.value;
                break;
            case ResourceEventType::ScaleProduction:
                if (!std::isfinite(stock.productionPerDay * change.value))
                    throw std::invalid_argument("Production event overflow");
                stock.productionPerDay *= change.value;
                break;
            default:
                throw std::invalid_argument("Unknown resource event type");
            }
            ++result.eventsHandled;
            continue;
        }
        if (event.stage == Stage::Construction) {
            const auto& facility = construction[event.order];
            auto addProduction = [&](ResourceType resource,double gain) {
                if (gain == 0) return;
                advanceStock(facility.planet,resource,event.time);
                auto& stock = result.stocks.at(facility.planet).at(resource);
                if (!std::isfinite(stock.productionPerDay+gain))
                    throw std::overflow_error("Facility production overflow");
                stock.productionPerDay += gain;
            };
            const auto populationGain = static_cast<std::uint64_t>(facility.populationImpact);
            auto& population = result.population.at(facility.planet);
            if (populationGain > std::numeric_limits<std::uint64_t>::max()-population)
                throw std::overflow_error("Facility population overflow");
            auto& importance = result.strategicImportance.at(facility.planet);
            if (!std::isfinite(importance+facility.strategicValue))
                throw std::overflow_error("Facility strategic value overflow");
            addProduction(facility.resource,facility.resourceImpact);
            addProduction(ResourceType::Energy,facility.energyImpact);
            population += populationGain;
            importance += facility.strategicValue;
            result.completedFacilities.push_back(facility.id);
            continue;
        }
        if (event.stage == Stage::Response) {
            if (event.time >= endTime) continue;
            const auto responseStart = std::chrono::steady_clock::now();
            ++result.responseAttempts;
            const auto& change = resourceEvents[event.order];
            // Sync only the changed resource; donor snapshots need current stock.
            for (auto& [planet, resources] : result.stocks) {
                if (!resources.contains(change.resource)) continue;
                advanceStock(planet,change.resource,event.time);
                planningSnapshot->setResourceStock(planet,change.resource,resources.at(change.resource));
            }
            std::vector<CommittedDelivery> pending;
            std::vector<ScheduledMission> reservations;
            std::unordered_set<Id> committedShips;
            for (const auto& [missionId, plan] : journeys) {
                if (!finishedMissions.contains(missionId)) {
                    pending.push_back({byId.at(missionId),plan.assignment,pickedUp.contains(missionId)});
                    committedShips.insert(plan.assignment.spacecraftId);
                }
                // Capacity is a whole-window budget. Completed cargo retains its use.
                if (!finishedMissions.contains(missionId) || pickedUp.contains(missionId))
                    reservations.push_back(plan.assignment);
            }
            std::sort(pending.begin(),pending.end(),[](const auto& a,const auto& b) {
                return a.mission.id < b.mission.id;
            });
            std::sort(reservations.begin(),reservations.end(),[](const auto& a,const auto& b) {
                return a.missionId < b.missionId;
            });
            std::vector<Spacecraft> freeShips;
            for (const auto& initial : *fleet) {
                const auto& ship = result.spacecraft.at(initial.id);
                if (!committedShips.contains(ship.id) && !busy.contains(ship.id) &&
                    ship.availableAt <= event.time) freeShips.push_back(ship);
            }
            while (byId.contains(nextMissionId)) {
                if (nextMissionId == std::numeric_limits<Id>::max())
                    throw std::overflow_error("Mission ID space exhausted");
                ++nextMissionId;
            }
            const auto response = planResourceResponse(*planningSnapshot,change.planet,
                change.resource,event.time,
                std::min(responseOptions.horizonDays*24,endTime-event.time),
                nextMissionId,freeShips,pending,reservations,responseOptions.profiles);
            result.responseNodes += response.nodes;
            result.responseCandidates += response.candidates;
            if (response.mission) {
                byId.emplace(response.mission->id,*response.mission);
                result.responseMissions.push_back(*response.mission);
                result.responseAssignments.push_back(*response.assignment);
                addAssignment(*response.assignment);
                for (const auto& added : events) queue.push(added);
                events.clear();
            }
            result.responseMilliseconds += std::chrono::duration<double,std::milli>(
                std::chrono::steady_clock::now()-responseStart).count();
            continue;
        }
        // Generation check discards events belonging to cancelled/replaced plans.
        if(!journeys.contains(event.id) || journeys.at(event.id).order!=event.order) continue;
        const auto& mission = byId.at(event.id);
        const auto& journey = journeys.at(event.id);
        Spacecraft* ship = fleet ? &result.spacecraft.at(journey.assignment.spacecraftId) : nullptr;
        auto recordTravel = [&](bool approach) {
            const auto split = journey.assignment.routeIds.size() - journey.assignment.cargoRouteIds.size();
            const auto begin = approach ? std::size_t{0} : split;
            const auto end = approach ? split : journey.assignment.routeIds.size();
            for (auto index = begin; index < end; ++index) {
                const auto& route = *galaxy.findRoute(journey.assignment.routeIds[index]);
                const double hours = route.travelHours / ship->speed;
                result.distanceTravelled += route.distance;
                result.flightHours += hours;
                result.transportationCost += hours * ship->operatingCostPerHour;
                result.accumulatedRisk += route.risk;
            }
        };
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
            for (const auto routeId : journey.assignment.routeIds)
                if (!galaxy.findRoute(routeId)->available) reason = "Route unavailable";
            if (!reason.empty()) {
                ++result.failed;
                finishedMissions.insert(event.id);
                result.failureReasons.emplace(event.id, reason);
                continue;
            }
            started.insert(event.id);
            busy.emplace(ship->id, event.id);
            ship->fuel -= journey.approachFuel;
            result.fuelConsumed += journey.approachFuel; recordTravel(true);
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
            if (stock != source.end()) advanceStock(mission.origin, mission.cargoType, event.time);
            if (stock == source.end() || stock->second.stored < mission.cargoAmount) {
                ++result.failed;
                finishedMissions.insert(event.id);
                result.failureReasons.emplace(event.id, "Insufficient source stock");
                if (ship) { busy.erase(ship->id); started.erase(event.id); }
                continue;
            }
            if (ship) {
                ship->fuel -= journey.deliveryFuel;
                result.fuelConsumed += journey.deliveryFuel; recordTravel(false);
                ship->availableAt = journey.assignment.arrival;
            }
            stock->second.stored -= mission.cargoAmount;
            loaded.insert(event.id);
            pickedUp.insert(event.id);
        } else if (loaded.erase(event.id)) {
            finishedMissions.insert(event.id);
            if (ship) {
                ship->location = mission.destination;
                ship->availableAt = event.time;
                busy.erase(ship->id);
                started.erase(event.id);
            }
            auto& destination = result.stocks.at(mission.destination);
            const auto stock = destination.find(mission.cargoType);
            if (stock == destination.end()) {
                result.failureReasons.emplace(event.id, "Destination resource storage missing");
                result.waste += mission.cargoAmount;
                ++result.failed;
                finishedMissions.insert(event.id);
                continue;
            }
            advanceStock(mission.destination, mission.cargoType, event.time);
            const double accepted = std::min(mission.cargoAmount,
                stock->second.capacity - stock->second.stored);
            stock->second.stored += accepted;
            result.delivered += accepted;
            result.waste += mission.cargoAmount - accepted;
            if (accepted == mission.cargoAmount && event.time <= mission.deadline) {
                ++result.completed;
                result.completedMissionIds.push_back(mission.id);
            } else {
                ++result.failed;
                finishedMissions.insert(event.id);
                result.failureReasons.emplace(event.id,
                    accepted < mission.cargoAmount ? "Destination storage overflow" : "Deadline missed");
            }
        }
    }
    for (const auto& [planet, resources] : result.stocks)
        for (const auto& [resource, stock] : resources) {
            (void)stock;
            advanceStock(planet, resource, endTime);
        }
    result.elapsedHours = endTime;
    return result;
}
} // namespace chronos
