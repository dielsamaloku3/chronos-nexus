#include "chronos/delivery_execution.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

void check(bool condition) {
    if (!condition) throw std::runtime_error("Inventory regression");
}
int main() {
    using namespace chronos;
    Galaxy galaxy;
    Planet donor; donor.id = 1;
    donor.resources[ResourceType::Food] = {100, 200, 0, 0};
    Planet recipient; recipient.id = 2;
    recipient.resources[ResourceType::Food] = {10, 50, 0, 10};
    check(galaxy.addPlanet(donor));
    check(galaxy.addPlanet(recipient));
    Mission mission{1, 1, 2, ResourceType::Food, 20, 24, 1, 1, 0};
    ScheduledMission assignment;
    assignment.missionId = 1;
    assignment.arrival = 24;
    MissionSchedule schedule;
    schedule.assignments.push_back(assignment);
    auto result = executeDeliveries(galaxy, {mission}, schedule);
    check(result.completed == 1 && result.failed == 0 && result.delivered == 20);
    check(result.stocks.at(1).at(ResourceType::Food).stored == 80);
    check(result.stocks.at(2).at(ResourceType::Food).stored == 20);
    mission.cargoAmount = 101;
    result = executeDeliveries(galaxy, {mission}, schedule);
    check(result.failed == 1 && result.delivered == 0);
    check(result.stocks.at(1).at(ResourceType::Food).stored == 100);
    mission.cargoAmount = 60;
    result = executeDeliveries(galaxy, {mission}, schedule);
    check(result.failed == 1 && result.delivered == 50 && result.waste == 10);
    mission.cargoAmount = 20;
    schedule.assignments[0].arrival = 48;
    result = executeDeliveries(galaxy, {mission}, schedule);
    check(result.failed == 1 && result.unmetConsumption == 10);
    check(result.delivered == 20);
    schedule.assignments.push_back(schedule.assignments.front());
    bool rejected = false;
    try { (void)executeDeliveries(galaxy, {mission}, schedule); }
    catch (const std::invalid_argument&) { rejected = true; }
    check(rejected);
    std::cout << "Inventory checks passed\n";
}
