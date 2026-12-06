#pragma once
#include "chronos/mission_scheduler.hpp"
#include "chronos/resource_event.hpp"
#include "chronos/resource_response.hpp"
#include "chronos/timed_route_event.hpp"
#include "chronos/urgent_replanning.hpp"
#include "chronos/world_event.hpp"
#include <chrono>
#include <map>
#include <set>
#include <unordered_set>

namespace chronos {
struct ResponseOptions {
    bool enabled{};
    double horizonDays{5};
    MissionRouteProfiles profiles;
    // Route events: false (default) = incremental repair, only the pending
    // plans of ships whose route changed are rescheduled; true = the
    // full-replanning baseline, every pending plan is rescheduled after every
    // route event (used to measure what incremental repair saves).
    bool fullReplan{};
};
struct DeliveryResults {
    std::vector<Mission> eventMissions;
    std::size_t newColonies{};
    double populationPotential{};
    double survivingPopulation{};
    double populationLost{};
    double totalDemand{};
    double totalProduction{};
    double energyConsumed{};
    std::unordered_map<Id,double> populationExpected;
    std::unordered_map<Id,double> technology;
    std::unordered_map<Id,double> defense;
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
    std::size_t repairAttempts{};
    double repairMilliseconds{};
    std::uint64_t repairNodes{};
    std::uint64_t repairCandidates{};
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
    const std::vector<TimedRouteEvent>& routeEvents = {},
    const std::vector<WorldEvent>& worldEvents = {}) {
    if((!routeEvents.empty() || !worldEvents.empty()) && (!fleet || !untilHours))
        throw std::invalid_argument("Route event execution requires fleet and explicit horizon");
    std::optional<Galaxy> mutableGalaxy;
    if(!routeEvents.empty() || !worldEvents.empty()) mutableGalaxy=originalGalaxy;
    const Galaxy& galaxy=mutableGalaxy ? *mutableGalaxy : originalGalaxy;
    if (untilHours && (!std::isfinite(*untilHours) || *untilHours < 0))
        throw std::invalid_argument("Simulation horizon must be finite and nonnegative");
    if (responseOptions.enabled && (!fleet || !untilHours ||
        !std::isfinite(responseOptions.horizonDays) || responseOptions.horizonDays <= 0 ||
        !std::isfinite(responseOptions.horizonDays * 24)))
        throw std::invalid_argument("Reactive execution requires fleet, end time, and positive forecast horizon");
    DeliveryResults result;
    auto validStock = [](const ResourceStock& stock) {
        for (double value : {stock.stored,stock.capacity,stock.productionPerDay,stock.consumptionPerDay,stock.importance})
            if (!std::isfinite(value) || value<0) return false;
        return stock.stored<=stock.capacity;
    };
    auto validMission = [](const Mission& mission) {
        return std::isfinite(mission.cargoAmount) && mission.cargoAmount>=0 &&
            std::isfinite(mission.deadline) && mission.deadline>=0 &&
            std::isfinite(mission.priority) && mission.priority>=0 &&
            std::isfinite(mission.importance) && mission.importance>=0 &&
            std::isfinite(mission.requiredReliability) && mission.requiredReliability>=0 && mission.requiredReliability<=1;
    };
    // Reserve external IDs up front without exposing their mission contents to planners.
    std::unordered_set<Id> reservedMissionIds;
    for (const auto& mission:missions) reservedMissionIds.insert(mission.id);
    std::unordered_map<Id,std::pair<double,const Planet*>> colonyReleases;
    std::unordered_map<Id,double> routeReleases;
    for(const auto& event:worldEvents) {
        if(!std::isfinite(event.time) || event.time<0) throw std::invalid_argument("Invalid world event time");
        if(const auto* change=std::get_if<ColonyEvent>(&event.change)) {
            const auto& p=change->planet;
            if(galaxy.findPlanet(p.id) || !colonyReleases.emplace(p.id,std::make_pair(event.time,&p)).second ||
                !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.technology) || p.technology<0 ||
                !std::isfinite(p.defense) || p.defense<0 || !std::isfinite(p.strategicImportance) || p.strategicImportance<0)
                throw std::invalid_argument("Invalid or duplicate colony");
            for(const auto& [resource,stock]:p.resources) {
                (void)resource; if(!validStock(stock)) throw std::invalid_argument("Invalid colony stock");
            }
        } else if(const auto* change=std::get_if<RouteAdditionEvent>(&event.change)) {
            if(galaxy.findRoute(change->route.id) || !routeReleases.emplace(change->route.id,event.time).second)
                throw std::invalid_argument("Duplicate route addition");
        } else if(const auto* change=std::get_if<MissionEvent>(&event.change)) {
            if(!validMission(change->mission) || change->mission.deadline<event.time ||
                !reservedMissionIds.insert(change->mission.id).second)
                throw std::invalid_argument("Invalid or duplicate released mission");
        }
    }
    auto resourceExistsAt=[&](Id id,ResourceType resource,double time) {
        if(const auto* p=galaxy.findPlanet(id)) return p->resources.contains(resource);
        const auto found=colonyReleases.find(id);
        return found!=colonyReleases.end() && found->second.first<=time && found->second.second->resources.contains(resource);
    };
    std::optional<Galaxy> planningSnapshot;
    // One planning copy mirrors every topology change; repairs and responses
    // refresh its stock instead of copying the whole galaxy per event.
    if (responseOptions.enabled || mutableGalaxy) planningSnapshot = galaxy;
    for (const auto id : galaxy.planetIds()) {
        const auto* planet = galaxy.findPlanet(id);
        result.stocks.emplace(id,planet->resources);
        result.population.emplace(id,planet->population);
        result.populationExpected.emplace(id,static_cast<double>(planet->population));
        result.populationPotential+=static_cast<double>(planet->population);
        result.technology.emplace(id,planet->technology);
        result.defense.emplace(id,planet->defense);
        result.strategicImportance.emplace(id,planet->strategicImportance);
    }
    std::unordered_map<Id, Mission> byId;
    for (const auto& mission : missions)
        if (!byId.emplace(mission.id, mission).second)
            throw std::invalid_argument("Duplicate mission ID");
    for (const auto& mission : missions) {
        if (!validMission(mission) ||
            !galaxy.findPlanet(mission.origin) || !galaxy.findPlanet(mission.destination))
            throw std::invalid_argument("Invalid mission for inventory execution");
    }
    for (const auto& [id, resources] : result.stocks) {
        (void)id;
        for (const auto& [type, stock] : resources) {
            (void)type;
            for (const double value : {stock.stored, stock.capacity,
                stock.productionPerDay, stock.consumptionPerDay, stock.importance})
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
    enum class Stage { WorldChange, NetworkChange, ResourceChange, Construction, Departure, Pickup, Arrival, Response };
    struct Event { double time; Id id; Stage stage; std::size_t order; };
    std::vector<Event> events;
    struct ResponseTarget { Id planet; ResourceType resource; };
    std::vector<ResponseTarget> responseTargets;
    std::unordered_set<Id> assigned;
    // Incremental bookkeeping for event handling, kept in step with `journeys`
    // so a repair or response does not rescan every journey (O(journeys) per
    // event dominated large reactive runs):
    //  - liveCapacity: route capacity left after every journey that still
    //    holds its reservation (unfinished, or finished after pickup: capacity
    //    is a whole-window budget). Routes are looked up without their
    //    availability; the scheduler rejects unavailable routes anyway.
    //  - activeByShip / activeByResource: unfinished journeys per ship and per
    //    cargo type (std::set keeps them sorted by mission ID).
    const bool trackLive=responseOptions.enabled || mutableGalaxy.has_value();
    std::unordered_map<Id,double> liveCapacity;
    std::unordered_map<Id,std::set<Id>> activeByShip;
    std::map<ResourceType,std::set<Id>> activeByResource;
    auto adjustCapacity=[&](const ScheduledMission& a,double sign) {
        for(const Id routeId:a.cargoRouteIds) if(const Route* route=galaxy.findRoute(routeId))
            liveCapacity.try_emplace(routeId,route->capacity).first->second-=sign*a.cargoAmount;
    };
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
        if(trackLive) {
            adjustCapacity(assignment,1);
            activeByShip[assignment.spacecraftId].insert(assignment.missionId);
            activeByResource[byId.at(assignment.missionId).cargoType].insert(assignment.missionId);
        }
        if(!routeEvents.empty()) routeIndex.registerPlan(galaxy,assignment);
        events.push_back({pickup, assignment.missionId, Stage::Pickup, journey.order});
        events.push_back({assignment.arrival, assignment.missionId, Stage::Arrival, journey.order});
    };
    for (const auto& assignment : schedule.assignments) addAssignment(assignment);
    for(std::size_t i=0;i<worldEvents.size();++i) {
        if(!std::isfinite(worldEvents[i].time) || worldEvents[i].time<0) throw std::invalid_argument("Invalid world event time");
        events.push_back({worldEvents[i].time,0,Stage::WorldChange,i});
    }
    for(std::size_t i=0;i<routeEvents.size();++i) {
        const auto& event=routeEvents[i];
        const auto release=routeReleases.find(event.change.routeId);
        const bool exists=galaxy.findRoute(event.change.routeId) || (release!=routeReleases.end() && release->second<=event.time);
        if(!std::isfinite(event.time) || event.time<0 || !exists ||
           !std::isfinite(event.change.newRisk) || event.change.newRisk<0 || event.change.newRisk>1)
            throw std::invalid_argument("Invalid timed route event");
        events.push_back({event.time,0,Stage::NetworkChange,i});
    }
    for (std::size_t index = 0; index < resourceEvents.size(); ++index) {
        const auto& change = resourceEvents[index];
        if (!std::isfinite(change.time) || change.time < 0 ||
            !std::isfinite(change.value) || change.value < 0 ||
            !resourceExistsAt(change.planet,change.resource,change.time))
            throw std::invalid_argument("Invalid resource event");
        events.push_back({change.time, 0, Stage::ResourceChange, index});
        if (responseOptions.enabled) {
            events.push_back({change.time, 0, Stage::Response, responseTargets.size()});
            responseTargets.push_back({change.planet,change.resource});
        }
    }
    std::unordered_set<Id> facilityIds;
    for (std::size_t index = 0; index < construction.size(); ++index) {
        const auto& facility = construction[index];
        const auto* planet = galaxy.findPlanet(facility.planet);
        if (!facilityIds.insert(facility.id).second || !planet)
            throw std::invalid_argument("Invalid construction target or duplicate facility");
        for (const auto gain : {facility.resourceImpact,facility.populationImpact,
            facility.energyImpact,facility.strategicValue,facility.technologyImpact,facility.defenseImpact})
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
    auto earlier = [&](const Event& a, const Event& b) {
        if (a.time != b.time) return a.time < b.time;
        if ((a.stage == Stage::WorldChange) != (b.stage == Stage::WorldChange)) return a.stage==Stage::WorldChange;
        if(a.stage==Stage::WorldChange && b.stage==Stage::WorldChange) {
            constexpr int priority[]{4,2,0,5,1,3};
            const int pa=priority[worldEvents[a.order].change.index()],pb=priority[worldEvents[b.order].change.index()];
            if(pa!=pb) return pa<pb;
        }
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
        const double days=(time-previous)/24.0;
        const double demand=stock.consumptionPerDay*days;
        const double missing=std::max(0.0,-projected);
        result.totalDemand+=demand;
        result.totalProduction+=stock.productionPerDay*days;
        if(resource==ResourceType::Energy) result.energyConsumed+=std::max(0.0,demand-missing);
        // Explicit simulation assumption: 2% continuous mortality hazard per
        // full day of unmet Food/Water demand. This is not a biological model.
        if((resource==ResourceType::Food || resource==ResourceType::Water) && stock.consumptionPerDay>0 && missing>0) {
            auto& alive=result.populationExpected.at(planet);
            const double before=alive;
            alive*=std::exp(-0.02*missing/stock.consumptionPerDay);
            result.populationLost+=before-alive;
        }
        result.unmetConsumption += missing;
        result.waste += std::max(0.0, projected - stock.capacity);
        for(double value:{result.totalDemand,result.totalProduction,result.energyConsumed,
            result.populationLost,result.unmetConsumption,result.waste})
            if(!std::isfinite(value)) throw std::overflow_error("Simulation totals overflow");
        stock.stored = std::clamp(projected, 0.0, stock.capacity);
        previous = time;
        ++result.stockUpdates;
    };
    auto later = [&](const Event& a, const Event& b) { return earlier(b,a); };
    std::priority_queue<Event,std::vector<Event>,decltype(later)> queue(later, std::move(events));
    events.clear();
    auto requestResponse=[&](double time,Id planet,ResourceType resource) {
        if(!responseOptions.enabled || time>=endTime) return;
        queue.push({time,0,Stage::Response,responseTargets.size()});
        responseTargets.push_back({planet,resource});
    };
    std::unordered_set<Id> finishedMissions;
    std::unordered_set<Id> pickedUp;
    Id nextMissionId = 1;
    std::unordered_set<Id> loaded;
    std::unordered_set<Id> started;
    std::unordered_map<Id, Id> busy;
    std::unordered_map<Id,std::unordered_map<ResourceType,ResourceStock>> quarantined;
    auto deactivate=[&](Id id,const ScheduledMission& a) {
        activeByShip[a.spacecraftId].erase(id);
        activeByResource[byId.at(id).cargoType].erase(id);
    };
    // Every mission end goes through here so the bookkeeping stays exact.
    auto finish=[&](Id id) {
        if(!finishedMissions.insert(id).second || !trackLive) return;
        const auto journey=journeys.find(id);
        if(journey==journeys.end()) return;
        deactivate(id,journey->second.assignment);
        if(!pickedUp.contains(id)) adjustCapacity(journey->second.assignment,-1);
    };
    // Drops a plan that is being replaced.
    auto dropPlan=[&](Id id) {
        const auto journey=journeys.find(id);
        if(trackLive && journey!=journeys.end()) {
            const bool finished=finishedMissions.contains(id);
            if(!finished) deactivate(id,journey->second.assignment);
            if(!finished || pickedUp.contains(id)) adjustCapacity(journey->second.assignment,-1);
        }
        routeIndex.removePlan(id); journeys.erase(id); assigned.erase(id);
    };
    auto shipCommitted=[&](Id ship) {
        const auto found=activeByShip.find(ship);
        return found!=activeByShip.end() && !found->second.empty();
    };
    // Repairs schedule without the stock ledger, so they read only the stock of
    // the missions they replan: refresh just those entries.
    auto syncSnapshot=[&](double now,const std::vector<Mission>& missions)->const Galaxy& {
        for(const auto& mission:missions) for(const Id id:{mission.origin,mission.destination}) {
            const auto stocks=result.stocks.find(id);
            if(stocks==result.stocks.end()) continue;
            const auto stock=stocks->second.find(mission.cargoType);
            if(stock==stocks->second.end()) continue;
            advanceStock(id,mission.cargoType,now);
            planningSnapshot->setResourceStock(id,mission.cargoType,stock->second);
        }
        return *planningSnapshot;
    };
    // Small fleets keep the exhaustive all-ships repair; large fleets use the
    // weighted nearby search with a bounded number of candidate ships.
    constexpr std::size_t kRepairAllShips=64, kRepairShips=8;
    auto repairWorld=[&](const std::vector<Id>& invalid,std::vector<Mission> added,double now) {
        const auto begin=std::chrono::steady_clock::now();
        // Dropping the invalid plans first leaves liveCapacity and activeByShip
        // describing exactly the retained commitments.
        for(auto id:invalid) {
            added.push_back(byId.at(id)); dropPlan(id);
        }
        result.invalidatedPlans+=invalid.size();
        if(added.empty()) return;
        ++result.repairAttempts;
        const Galaxy& snapshot=syncSnapshot(now,added);
        std::vector<Spacecraft> free;
        for(const auto& [id,ship]:result.spacecraft) if(!ship.destroyed && !busy.contains(id) && !shipCommitted(id)) free.push_back(ship);
        std::sort(free.begin(),free.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(auto& mission:added) mission.deadline=std::min(mission.deadline,endTime);
        const auto repair=repairUrgentMissions(snapshot,free,added,now,added.size(),{},{},free.size()>kRepairAllShips?kRepairShips:0,&liveCapacity);
        result.repairNodes+=repair.schedule.routeNodesExplored;
        result.repairCandidates+=repair.schedule.candidateAssignmentsChecked;
        for(auto id:repair.schedule.unscheduledMissionIds) {
            ++result.failed; finish(id); result.failureReasons[id]="World-event mission cannot be scheduled";
        }
        for(const auto& assignment:repair.schedule.assignments) {result.repairedAssignments.push_back(assignment); addAssignment(assignment);}
        for(const auto& event:events) queue.push(event);
        events.clear();
        result.repairMilliseconds+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    };
    while (!queue.empty()) {
        const Event event = queue.top();
        queue.pop();
        result.elapsedHours = event.time;
        if(event.stage==Stage::WorldChange) {
            ++result.eventsHandled;
            std::visit([&](const auto& change) {
                using T=std::decay_t<decltype(change)>;
                if constexpr(std::is_same_v<T,ColonyEvent>) {
                    if(!mutableGalaxy->addPlanet(change.planet)) throw std::invalid_argument("Duplicate colony");
                    const auto id=change.planet.id;
                    result.stocks[id]=change.planet.resources;
                    for(const auto& [resource,stock]:change.planet.resources) {
                        if(!validStock(stock))
                            throw std::invalid_argument("Invalid colony stock");
                        advancedAt[id][resource]=event.time;
                    }
                    result.population[id]=change.planet.population;
                    result.populationExpected[id]=static_cast<double>(change.planet.population);
                    result.populationPotential+=static_cast<double>(change.planet.population);
                    result.technology[id]=change.planet.technology; result.defense[id]=change.planet.defense;
                    result.strategicImportance[id]=change.planet.strategicImportance;
                    ++result.newColonies;
                    if(planningSnapshot) planningSnapshot->addPlanet(change.planet);
                    for(const auto& [resource,stock]:change.planet.resources) {
                        (void)stock; requestResponse(event.time,id,resource);
                    }
                } else if constexpr(std::is_same_v<T,RouteAdditionEvent>) {
                    if(!mutableGalaxy->addRoute(change.route)) throw std::invalid_argument("Invalid route addition");
                    if(planningSnapshot) planningSnapshot->addRoute(change.route);
                } else if constexpr(std::is_same_v<T,PopulationEvent>) {
                    if(!result.stocks.contains(change.planet)) throw std::invalid_argument("Unknown population event planet");
                    for(const auto& [resource,stock]:result.stocks.at(change.planet)) { (void)stock; advanceStock(change.planet,resource,event.time); }
                    auto& alive=result.populationExpected.at(change.planet);
                    const double next=static_cast<double>(change.population);
                    if(next>alive) result.populationPotential+=next-alive;
                    else result.populationLost+=alive-next;
                    // Preserve per-capita demand at the moment of an external population change.
                    if(alive>0) for(auto& [resource,stock]:result.stocks.at(change.planet)) {
                        (void)resource; stock.consumptionPerDay*=next/alive;
                        if(!std::isfinite(stock.consumptionPerDay)) throw std::overflow_error("Population demand overflow");
                    }
                    alive=next; result.population[change.planet]=change.population;
                    for(const auto& [resource,stock]:result.stocks.at(change.planet)) {
                        (void)stock; requestResponse(event.time,change.planet,resource);
                    }
                } else if constexpr(std::is_same_v<T,ResourceAvailabilityEvent>) {
                    if(!result.stocks.contains(change.planet) || !result.stocks.at(change.planet).contains(change.resource)) throw std::invalid_argument("Unknown resource availability target");
                    advanceStock(change.planet,change.resource,event.time);
                    auto& stock=result.stocks.at(change.planet).at(change.resource);
                    auto& held=quarantined[change.planet];
                    if(!change.available && !held.contains(change.resource)) {held[change.resource]=stock; stock.stored=0; stock.productionPerDay=0;}
                    if(change.available && held.contains(change.resource)) {
                        stock.stored=std::min(stock.capacity,stock.stored+held.at(change.resource).stored);
                        stock.productionPerDay=held.at(change.resource).productionPerDay; held.erase(change.resource);
                        requestResponse(event.time,change.planet,change.resource);
                    }
                } else if constexpr(std::is_same_v<T,MissionEvent>) {
                    const auto& mission=change.mission;
                    if(!galaxy.findPlanet(mission.origin) || !galaxy.findPlanet(mission.destination) ||
                       !validMission(mission) || mission.deadline<event.time ||
                       !byId.emplace(mission.id,mission).second) throw std::invalid_argument("Invalid or duplicate released mission");
                    result.eventMissions.push_back(mission);
                    repairWorld({}, {mission},event.time);
                } else if constexpr(std::is_same_v<T,ShipEvent>) {
                    if(!result.spacecraft.contains(change.ship)) throw std::invalid_argument("Unknown ship event");
                    auto& ship=result.spacecraft.at(change.ship);
                    if(change.change==ShipChange::Restore) {
                        if(ship.destroyed) throw std::invalid_argument("A destroyed ship cannot be restored");
                        ship.availableAt=event.time; return;
                    }
                    if(change.change==ShipChange::FailUntil && (!std::isfinite(change.until) || change.until<event.time)) throw std::invalid_argument("Invalid repair time");
                    if(ship.destroyed) {
                        if(change.change==ShipChange::Destroy) return;
                        throw std::invalid_argument("A destroyed ship cannot be repaired");
                    }
                    if(change.change!=ShipChange::Destroy && change.change!=ShipChange::FailUntil)
                        throw std::invalid_argument("Unknown ship event type");
                    ship.destroyed=change.change==ShipChange::Destroy;
                    ship.availableAt=ship.destroyed?endTime+1:change.until;
                    std::vector<Id> invalid;
                    const auto active=activeByShip.find(change.ship);
                    const std::vector<Id> onShip=active==activeByShip.end() ? std::vector<Id>{}
                        : std::vector<Id>(active->second.begin(),active->second.end());
                    for(const Id id:onShip) {
                        if(started.contains(id)) {
                            if(loaded.erase(id)) result.waste+=byId.at(id).cargoAmount;
                            started.erase(id); busy.erase(change.ship); finish(id);
                            ++result.failed; result.failureReasons[id]="Spacecraft failed during mission";
                        } else invalid.push_back(id);
                    }
                    std::sort(invalid.begin(),invalid.end()); repairWorld(invalid,{},event.time);
                }
            },worldEvents[event.order].change);
            continue;
        }
        if(event.stage==Stage::NetworkChange) {
            const auto begin=std::chrono::steady_clock::now();
            ++result.repairAttempts;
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
            // Only the affected ships' plans are visited (all pending plans
            // for the full-replan baseline).
            auto consider=[&](Id id) {
                if(started.contains(id) || finishedMissions.contains(id)) return;
                const auto& a=journeys.at(id).assignment;
                const auto affected=affectedShips.find(a.spacecraftId);
                if(responseOptions.fullReplan || (affected!=affectedShips.end() && a.departure>=affected->second))
                    invalid.push_back(id);
            };
            if(responseOptions.fullReplan) {
                for(const auto& [ship,ids]:activeByShip) for(const Id id:ids) consider(id);
            } else for(const auto& [ship,from]:affectedShips) {
                const auto active=activeByShip.find(ship);
                if(active!=activeByShip.end()) for(const Id id:active->second) consider(id);
            }
            std::sort(invalid.begin(),invalid.end());
            result.invalidatedPlans+=invalid.size();
            if(!invalid.empty()) {
                std::vector<Mission> affected;
                for(auto id:invalid) {
                    auto mission=byId.at(id); mission.deadline=std::min(mission.deadline,endTime);
                    affected.push_back(mission);
                    dropPlan(id);
                }
                const Galaxy& snapshot=syncSnapshot(event.time,affected);
                std::vector<Spacecraft> freeShips;
                for(const auto& [id,ship]:result.spacecraft)
                    if(!ship.destroyed && !busy.contains(id) && !shipCommitted(id)) freeShips.push_back(ship);
                // The full baseline replans every pending plan, so a ship now in
                // flight joins too, from its current destination once it
                // arrives (fuel for the rest of its leg already deducted).
                if(responseOptions.fullReplan) for(const auto& [shipId,missionId]:busy) {
                    const auto ship=result.spacecraft.find(shipId);
                    const auto journey=journeys.find(missionId);
                    if(ship==result.spacecraft.end() || ship->second.destroyed || journey==journeys.end()) continue;
                    Spacecraft future=ship->second;
                    future.location=byId.at(missionId).destination;
                    future.availableAt=std::max(event.time,journey->second.assignment.arrival);
                    if(!pickedUp.contains(missionId)) future.fuel-=journey->second.deliveryFuel;
                    if(future.fuel>=0) freeShips.push_back(future);
                }
                std::sort(freeShips.begin(),freeShips.end(),[](const auto& a,const auto& b){return a.id<b.id;});
                const auto repair=repairUrgentMissions(snapshot,freeShips,affected,event.time,affected.size(),{},{},freeShips.size()>kRepairAllShips?kRepairShips:0,&liveCapacity);
                result.repairNodes+=repair.schedule.routeNodesExplored;
                result.repairCandidates+=repair.schedule.candidateAssignmentsChecked;
                for(auto id:repair.schedule.unscheduledMissionIds) {
                    ++result.failed; finish(id);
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
            // Quarantine disables access and production, but changes to the hidden
            // production rate must still take effect when the resource reopens.
            auto& held=quarantined[change.planet];
            auto& production=held.contains(change.resource) ? held.at(change.resource).productionPerDay : stock.productionPerDay;
            switch (change.type) {
            case ResourceEventType::SetProduction:
                production = change.value;
                break;
            case ResourceEventType::SetConsumption:
                stock.consumptionPerDay = change.value;
                break;
            case ResourceEventType::ScaleProduction:
                if (!std::isfinite(production * change.value))
                    throw std::invalid_argument("Production event overflow");
                production *= change.value;
                break;
            default:
                throw std::invalid_argument("Unknown resource event type");
            }
            ++result.eventsHandled;
            continue;
        }
        if (event.stage == Stage::Construction) {
            const auto& facility = construction[event.order];
            // Settle all life-support exposure before adding new population.
            for(const auto& [resource,stock]:result.stocks.at(facility.planet)) {
                (void)stock; advanceStock(facility.planet,resource,event.time);
            }
            auto addProduction = [&](ResourceType resource,double gain) {
                if (gain == 0) return;
                advanceStock(facility.planet,resource,event.time);
                auto& stock = result.stocks.at(facility.planet).at(resource);
                auto& held=quarantined[facility.planet];
                auto& production=held.contains(resource) ? held.at(resource).productionPerDay : stock.productionPerDay;
                if (!std::isfinite(production+gain))
                    throw std::overflow_error("Facility production overflow");
                production += gain;
            };
            const auto populationGain = static_cast<std::uint64_t>(facility.populationImpact);
            auto& population = result.population.at(facility.planet);
            if (populationGain > std::numeric_limits<std::uint64_t>::max()-population)
                throw std::overflow_error("Facility population overflow");
            auto& importance = result.strategicImportance.at(facility.planet);
            if (!std::isfinite(importance+facility.strategicValue))
                throw std::overflow_error("Facility strategic value overflow");
            if(!std::isfinite(result.populationExpected.at(facility.planet)+facility.populationImpact) ||
                !std::isfinite(result.populationPotential+facility.populationImpact) ||
                !std::isfinite(result.technology.at(facility.planet)+facility.technologyImpact) ||
                !std::isfinite(result.defense.at(facility.planet)+facility.defenseImpact))
                throw std::overflow_error("Facility demographic or technology overflow");
            addProduction(facility.resource,facility.resourceImpact);
            addProduction(ResourceType::Energy,facility.energyImpact);
            population += populationGain;
            result.populationExpected.at(facility.planet)+=facility.populationImpact;
            result.populationPotential+=facility.populationImpact;
            result.technology.at(facility.planet)+=facility.technologyImpact;
            result.defense.at(facility.planet)+=facility.defenseImpact;
            importance += facility.strategicValue;
            result.completedFacilities.push_back(facility.id);
            continue;
        }
        if (event.stage == Stage::Response) {
            if (event.time >= endTime) continue;
            const auto change = responseTargets[event.order];
            if(quarantined[change.planet].contains(change.resource)) continue;
            const auto responseStart = std::chrono::steady_clock::now();
            ++result.responseAttempts;
            // Donor and target stock is refreshed on demand (see refreshStock).
            auto refreshStock=[&](Id planet) {
                const auto stocks=result.stocks.find(planet);
                if(stocks==result.stocks.end()) return;
                const auto stock=stocks->second.find(change.resource);
                if(stock==stocks->second.end()) return;
                advanceStock(planet,change.resource,event.time);
                planningSnapshot->setResourceStock(planet,change.resource,stock->second);
            };
            // The response reads only unfinished commitments of the changed
            // resource (sorted by mission ID); route capacity comes from the
            // incremental liveCapacity map.
            std::vector<CommittedDelivery> pending;
            for (const Id missionId : activeByResource[change.resource])
                pending.push_back({byId.at(missionId),journeys.at(missionId).assignment,pickedUp.contains(missionId)});
            std::vector<Spacecraft> freeShips;
            for (const auto& initial : *fleet) {
                const auto& ship = result.spacecraft.at(initial.id);
                if (!ship.destroyed && !shipCommitted(ship.id) && !busy.contains(ship.id) &&
                    ship.availableAt <= event.time) freeShips.push_back(ship);
            }
            while (reservedMissionIds.contains(nextMissionId)) {
                if (nextMissionId == std::numeric_limits<Id>::max())
                    throw std::overflow_error("Mission ID space exhausted");
                ++nextMissionId;
            }
            const auto response = planResourceResponse(*planningSnapshot,change.planet,
                change.resource,event.time,
                std::min(responseOptions.horizonDays*24,endTime-event.time),
                nextMissionId,freeShips,pending,liveCapacity,responseOptions.profiles,refreshStock);
            result.responseNodes += response.nodes;
            result.responseCandidates += response.candidates;
            if (response.mission) {
                reservedMissionIds.insert(response.mission->id);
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
            if (ship->destroyed || busy.contains(ship->id) || ship->availableAt > event.time)
                reason = "Spacecraft unavailable";
            else if (ship->location != journey.start)
                reason = "Spacecraft at a different location";
            else if (ship->cargoCapacity < mission.cargoAmount)
                reason = "Cargo exceeds spacecraft capacity";
            else if ((ship->capabilities & mission.requiredCapabilities)!=mission.requiredCapabilities)
                reason = "Required spacecraft capability missing";
            else if (ship->fuel < journey.approachFuel + journey.deliveryFuel)
                reason = "Insufficient fuel";
            for (const auto routeId : journey.assignment.routeIds)
                if (!galaxy.findRoute(routeId)->available) reason = "Route unavailable";
            if (!reason.empty()) {
                ++result.failed;
                finish(event.id);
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
            if (stock == source.end() || quarantined[mission.origin].contains(mission.cargoType) || stock->second.stored < mission.cargoAmount) {
                ++result.failed;
                finish(event.id);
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
            finish(event.id);
            if (ship) {
                ship->location = mission.destination;
                ship->availableAt = event.time;
                busy.erase(ship->id);
                started.erase(event.id);
            }
            auto& destination = result.stocks.at(mission.destination);
            const auto stock = destination.find(mission.cargoType);
            if (stock == destination.end() || quarantined[mission.destination].contains(mission.cargoType)) {
                result.failureReasons.emplace(event.id, "Destination resource storage missing");
                result.waste += mission.cargoAmount;
                ++result.failed;
                finish(event.id);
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
                finish(event.id);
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
    for(const auto& [id,alive]:result.populationExpected) {
        result.survivingPopulation+=alive;
        result.population[id]=alive>=static_cast<double>(UINT64_MAX) ? UINT64_MAX : static_cast<std::uint64_t>(alive);
    }
    return result;
}
} // namespace chronos
