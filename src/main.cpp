#include "chronos/urgent_replanning.hpp"
#include "chronos/delivery_execution.hpp"
#include "chronos/dataset.hpp"
#include <chrono>
#include "chronos/breadth_first.hpp"
#include "chronos/depth_first.hpp"
#include "chronos/development_planner.hpp"
#include "chronos/event_replanning.hpp"
#include "chronos/infrastructure_network.hpp"
#include "chronos/mission_scheduler.hpp"
#include "chronos/shortage_missions.hpp"

#include <iomanip>
#include <iostream>
#include <unordered_set>
#include <utility>

namespace {

chronos::Planet makePlanet(chronos::Id id, std::string name,
                           double importance) {
    chronos::Planet planet;
    planet.id = id;
    planet.name = std::move(name);
    planet.strategicImportance = importance;
    return planet;
}

chronos::Route makeRoute(chronos::Id id, chronos::Id from, chronos::Id to,
                         double distance, double hours, double fuel,
                         double risk, double capacity, double reliability) {
    chronos::Route route;
    route.id = id;
    route.from = from;
    route.to = to;
    route.distance = distance;
    route.travelHours = hours;
    route.fuelCost = fuel;
    route.risk = risk;
    route.capacity = capacity;
    route.reliability = reliability;
    return route;
}

void printSchedule(const chronos::MissionSchedule& schedule) {
    for (const auto& assignment : schedule.assignments) {
        std::cout << "Mission " << assignment.missionId
                  << " | spacecraft " << assignment.spacecraftId
                  << " | departure " << assignment.departure
                  << " h | arrival " << assignment.arrival
                  << " h | cargo " << assignment.cargoAmount
                  << " | route IDs";
        for (const auto routeId : assignment.routeIds)
            std::cout << ' ' << routeId;
        std::cout << '\n';
    }
    for (const auto missionId : schedule.unscheduledMissionIds)
        std::cout << "Mission " << missionId << " | unscheduled\n";
}
} // namespace

int main(int argc, char** argv) {
    if (argc > 1) {
        if ((argc != 3 && argc != 5) || std::string_view(argv[1]) != "--dataset" || (argc == 5 && std::string_view(argv[3]) != "--forecast-days")) {
            std::cerr << "Usage: chronos_nexus [--dataset DIRECTORY [--forecast-days DAYS]]\n";
            return 1;
        }
        try {
            const auto start = std::chrono::steady_clock::now();
            auto data = chronos::loadDataset(argv[2]);
            const auto loaded = std::chrono::steady_clock::now();
            const auto suppliedMissions = data.missions.size();
            std::size_t predictedShortages = 0;
            if (argc == 5) {
                const double horizon = chronos::csv::number(argv[4]);
                const auto forecasts = chronos::forecastResources(data.galaxy, horizon);
                for (const auto& forecast : forecasts)
                    if (forecast.projectedStock < 0) ++predictedShortages;
                chronos::appendShortageMissions(
                    data.galaxy, forecasts, data.ships, 0.0, data.missions);
            }
            const auto predicted = std::chrono::steady_clock::now();
            const auto schedule = chronos::scheduleMissionsGreedy(
                data.galaxy, data.ships, data.missions, 0.0);
            const auto scheduled = std::chrono::steady_clock::now();
            const auto deliveries = chronos::executeDeliveries(data.galaxy, data.missions, schedule, &data.ships);
            const auto finished = std::chrono::steady_clock::now();
            std::cout << "Inventory execution: completed " << deliveries.completed
                      << " | failed " << deliveries.failed << " | delivered " << deliveries.delivered
                      << " | unmet consumption " << deliveries.unmetConsumption
                      << " | fuel consumed " << deliveries.fuelConsumed << " | waste " << deliveries.waste << '\n';
            std::cout << "Loaded " << data.galaxy.planetCount() << " planets, "
                      << data.galaxy.routeCount() << " routes, " << data.ships.size()
                      << " spacecraft, " << data.missions.size() << " missions\n";
            std::cout << "Input missions: " << suppliedMissions
                      << " | predicted shortages: " << predictedShortages
                      << " | generated supply missions: "
                      << data.missions.size() - suppliedMissions << '\n';
            printSchedule(schedule);
            for (const auto& initialShip : data.ships) {
                const auto& finalShip = deliveries.spacecraft.at(initialShip.id);
                std::cout << "Spacecraft " << finalShip.id << " | final planet "
                          << finalShip.location << " | fuel " << finalShip.fuel
                          << " | available at " << finalShip.availableAt << " h\n";
            }
            for (const auto& assignment : schedule.assignments) {
                const auto reason = deliveries.failureReasons.find(assignment.missionId);
                if (reason != deliveries.failureReasons.end())
                    std::cout << "Mission " << assignment.missionId << " failed: "
                              << reason->second << '\n';
            }
            std::cout << "Assigned: " << schedule.assignments.size()
                      << " | unscheduled: " << schedule.unscheduledMissionIds.size()
                      << "\nLoad ms: " << std::chrono::duration<double, std::milli>(loaded - start).count()
                      << "\nForecast ms: " << std::chrono::duration<double, std::milli>(predicted - loaded).count()
                      << "\nScheduling ms: " << std::chrono::duration<double, std::milli>(scheduled - predicted).count()
                      << "\nInventory execution ms: " << std::chrono::duration<double, std::milli>(finished - scheduled).count()
                      << "\nTotal compute ms: " << std::chrono::duration<double, std::milli>(finished - start).count()
                      << "\nNodes explored: " << schedule.routeNodesExplored
                      << "\nCandidates checked: " << schedule.candidateAssignmentsChecked << '\n';
            return 0;
        } catch (const std::exception& error) {
            std::cerr << "Dataset error: " << error.what() << '\n';
            return 1;
        }
    }
    using namespace chronos;

    Galaxy galaxy;
    Planet aurelia = makePlanet(1, "Aurelia", 9.0);
    aurelia.resources[ResourceType::Food] = {1000, 2000, 150, 50};
    galaxy.addPlanet(std::move(aurelia));
    galaxy.addPlanet(makePlanet(2, "Borealis", 6.0));
    galaxy.addPlanet(makePlanet(3, "Cinder", 5.0));
    Planet haven = makePlanet(4, "Haven", 10.0);
    haven.resources[ResourceType::Food] = {25, 600, 0, 25};
    galaxy.addPlanet(std::move(haven));

    Route links[] = {
        makeRoute(101, 1, 2, 4, 5, 5, 0.04, 300, 0.98),
        makeRoute(102, 2, 1, 4, 5, 5, 0.04, 300, 0.98),
        makeRoute(103, 2, 3, 3, 4, 3, 0.03, 200, 0.97),
        makeRoute(104, 3, 2, 3, 4, 3, 0.03, 200, 0.97),
        makeRoute(105, 3, 4, 4, 5, 4, 0.02, 200, 0.98),
        makeRoute(106, 4, 3, 4, 5, 4, 0.02, 200, 0.98),
        makeRoute(107, 1, 3, 10, 8, 9, 0.08, 150, 0.92),
        makeRoute(108, 3, 1, 10, 8, 9, 0.08, 150, 0.92),
        makeRoute(109, 2, 4, 9, 9, 8, 0.06, 180, 0.94),
        makeRoute(110, 4, 2, 9, 9, 8, 0.06, 180, 0.94),
        makeRoute(111, 1, 4, 13, 11, 12, 0.10, 100, 0.90),
        makeRoute(112, 4, 1, 13, 11, 12, 0.10, 100, 0.90)
    };
    for (const Route& route : links) galaxy.addRoute(route);

    const auto breadthFirst = breadthFirstTraversal(galaxy, 1);
    const auto depthFirst = depthFirstTraversal(galaxy, 1);
    const RouteWeights routeWeights{
        .distance = 0.2, .fuel = 1.0, .time = 0.5,
        .risk = 2.0, .unreliability = 2.0};
    const auto shortest = galaxy.shortestRoute(1, 4, routeWeights);
    const auto backbone = planInfrastructureBackbone(galaxy);

    std::cout << "Chronos Nexus - course algorithm demonstration\n";
    std::cout << "BFS reachable planets: " << breadthFirst.visitOrder.size() << '\n';
    std::cout << "DFS explored planets: " << depthFirst.visitOrder.size() << '\n';
    if (shortest.plan) {
        std::cout << "Dijkstra 1 -> 4: " << shortest.plan->travelHours
                  << " hours, " << shortest.plan->fuel << " fuel\n";
    }
    std::cout << "Kruskal backbone: " << backbone.selectedRouteIds.size()
              << " routes, total distance " << backbone.totalDistance
              << (backbone.connectsEveryPlanet ? " (connected)\n" : " (disconnected)\n");

    const auto forecast = forecastResources(galaxy, 5.0);
    for (const ResourceForecast& item : forecast) {
        if (item.resource == ResourceType::Food) {
            std::cout << "Food forecast at planet " << item.planet << ": "
                      << item.projectedStock << " units after 5 days; waste risk "
                      << item.predictedWaste << '\n';
        }
    }

    const std::vector<FacilityOption> facilities = {
        {201, 2, "Farm", 40, 5, 12, 1, 2, 5},
        {202, 4, "Hospital", 30, 4, 2, 8, 4, 9},
        {203, 1, "Energy Plant", 55, 8, 7, 1, 12, 6},
        {204, 3, "Defense Grid", 45, 6, 1, 0, 3, 10}
    };
    const auto development = planDevelopment(facilities, 100);
    std::cout << "Facilities chosen: " << development.selection.facilityIds.size()
              << ", budget used " << development.selection.totalCost
              << ", estimated value " << development.selection.totalValue << '\n';

    std::vector<Spacecraft> ships = {
        {501, 1, 100, 120, 100, 1.0, 0.0, 0.96, 2.0},
        {502, 2, 200, 100, 90, 1.0, 0.0, 0.94, 1.5}
    };
    std::vector<Mission> missions = {
        {7001, 1, 4, ResourceType::Medicine, 25, 30, 10, 9, 0.85},
        {7002, 2, 3, ResourceType::ConstructionMaterials, 80, 30, 6, 5, 0.80}
    };
    const auto manualMissionCount = missions.size();
    appendShortageMissions(galaxy, forecast, ships, 0.0, missions);
    for (std::size_t index = manualMissionCount; index < missions.size(); ++index) {
        const auto& mission = missions[index];
        std::cout << "Forecast mission " << mission.id << ": " << mission.cargoAmount
                  << " units from planet " << mission.origin << " to planet "
                  << mission.destination << " by hour " << mission.deadline << '\n';
    }
    const MissionRouteProfiles routeProfiles;
    const auto schedule = scheduleMissionsGreedy(
        galaxy, ships, missions, 0.0, routeProfiles);
    std::cout << "Mission schedule: " << schedule.assignments.size()
              << " assigned, " << schedule.unscheduledMissionIds.size()
              << " unscheduled; candidates "
              << schedule.candidateAssignmentsChecked << '\n';

    printSchedule(schedule);

    RouteDecisionIndex decisionIndex;
    for (const ScheduledMission& assignment : schedule.assignments)
        decisionIndex.registerPlan(galaxy, assignment);
    if (!schedule.assignments.empty() && !schedule.assignments.front().routeIds.empty()) {
        const Id changedRoute = schedule.assignments.front().routeIds.back();
        const auto event = applyRouteEvent(
            galaxy, decisionIndex, {RouteEventType::BlockRoute, changedRoute, 0.0});
        std::cout << "Route event handled: " << std::boolalpha << event.applied
                  << "; missions needing re-plan: "
                  << event.missionsToReplan.size() << '\n';

        std::unordered_set<Id> affected(event.missionsToReplan.begin(),
                                        event.missionsToReplan.end());
        std::unordered_set<Id> shipsToReplan;
        for (const auto& assignment : schedule.assignments) {
            if (affected.contains(assignment.missionId))
                shipsToReplan.insert(assignment.spacecraftId);
            if (shipsToReplan.contains(assignment.spacecraftId))
                affected.insert(assignment.missionId);
        }
        std::unordered_set<Id> shipsReservedByUnaffectedPlans;
        std::vector<ScheduledMission> retainedAssignments;
        for (const ScheduledMission& assignment : schedule.assignments) {
            if (!affected.contains(assignment.missionId)) {
                shipsReservedByUnaffectedPlans.insert(assignment.spacecraftId);
                retainedAssignments.push_back(assignment);
            }
        }
        std::vector<Mission> affectedMissions;
        for (const Mission& mission : missions) {
            if (affected.contains(mission.id)) {
                affectedMissions.push_back(mission);
                decisionIndex.removePlan(mission.id);
            }
        }
        std::vector<Spacecraft> availableShips;
        for (const Spacecraft& ship : ships) {
            if (!shipsReservedByUnaffectedPlans.contains(ship.id))
                availableShips.push_back(ship);
        }
        const auto repair = repairUrgentMissions(
            galaxy, availableShips, affectedMissions, 0.0, 32, routeProfiles, retainedAssignments);
        const auto& replanned = repair.schedule;
        std::cout << "Deferred repair missions: " << repair.deferredMissionIds.size() << '\n';
        printSchedule(replanned);
        for (const ScheduledMission& assignment : replanned.assignments)
            decisionIndex.registerPlan(galaxy, assignment);
        std::cout << "Affected missions replanned: "
                  << replanned.assignments.size() << ", still unscheduled: "
                  << replanned.unscheduledMissionIds.size() << '\n';
    }

    Metrics metrics;
    metrics.graphNodesExplored = shortest.nodesExplored +
                                 schedule.routeNodesExplored;
    metrics.candidatesEvaluated = schedule.candidateAssignmentsChecked;
    metrics.statesExplored = breadthFirst.visitOrder.size() +
                             depthFirst.visitOrder.size();
    std::cout << "Counters: graph nodes " << metrics.graphNodesExplored
              << ", candidates " << metrics.candidatesEvaluated
              << ", traversal visits " << metrics.statesExplored << '\n';
    std::cout << "Note: greedy scheduling/allocation are heuristics, not proofs of a global optimum.\n";
}
