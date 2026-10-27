#include "chronos/galaxy.hpp"

#include <iostream>

int main() {
    chronos::Galaxy galaxy;
    chronos::Planet earth;
    earth.id = 1;
    earth.name = "Aurelia";
    chronos::Planet colony;
    colony.id = 2;
    colony.name = "New Horizon";
    galaxy.addPlanet(std::move(earth));
    galaxy.addPlanet(std::move(colony));

    chronos::Route route;
    route.id = 101;
    route.from = 1;
    route.to = 2;
    route.distance = 15.0;
    route.travelHours = 10.0;
    route.fuelCost = 25.0;
    route.risk = 0.10;
    route.capacity = 500.0;
    route.reliability = 0.97;
    galaxy.addRoute(std::move(route));

    const auto result = galaxy.shortestRoute(
        1, 2, chronos::RouteWeights{.distance = 0.0, .fuel = 0.0,
                                    .time = 1.0, .risk = 0.0,
                                    .unreliability = 0.0});
    if (!result.plan) {
        std::cout << "No available route.\n";
        return 0;
    }
    std::cout << "Chronos Nexus foundation\n"
              << "Route time: " << result.plan->travelHours << " hours\n"
              << "Nodes explored: " << result.nodesExplored << '\n';
}
