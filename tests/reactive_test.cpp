#include "chronos/delivery_execution.hpp"
#include <cmath>
#include <iostream>
#include <source_location>
#include <stdexcept>
#include <string>
void check(bool ok, std::source_location where = std::source_location::current()) {
    if(!ok) throw std::runtime_error("Reactive simulation regression at line " + std::to_string(where.line()));
}
// Stock evolves in floating point (rates times hours), and libm rounding
// differs between platforms: compare quantities with a tolerance.
bool approxEqual(double a, double b) { return std::abs(a - b) <= 1e-9 * (1.0 + std::abs(b)); }
int main() {
    using namespace chronos;
    Galaxy galaxy;
    Planet donor; donor.id=1; donor.resources[ResourceType::Food]={1000,2000,0,0};
    Planet target; target.id=2; target.resources[ResourceType::Food]={24,100,24,24};
    check(galaxy.addPlanet(donor)); check(galaxy.addPlanet(target));
    Route route; route.id=1; route.from=1; route.to=2; route.travelHours=2;
    route.fuelCost=5; route.capacity=100;
    check(galaxy.addRoute(route));
    std::vector<Spacecraft> ships{{1,1,100,100,100,1,0,1,0},{2,1,100,100,100,1,0,1,0}};
    std::vector<ResourceEvent> events{{12,ResourceEventType::SetProduction,2,ResourceType::Food,0}};
    ResponseOptions options; options.enabled=true; options.horizonDays=2;
    auto baseline=executeDeliveries(galaxy,{}, {}, &ships,events,60);
    auto reactive=executeDeliveries(galaxy,{}, {}, &ships,events,60,options);
    check(approxEqual(baseline.unmetConsumption,24));
    check(reactive.responseMissions.size()==1 && reactive.completed==1);
    check(approxEqual(reactive.unmetConsumption,0) && approxEqual(reactive.delivered,24));
    check(approxEqual(reactive.responseAssignments.front().departure,12));
    check(approxEqual(reactive.responseAssignments.front().arrival,14));
    check(approxEqual(reactive.fuelConsumed,5));
    // Repeated changes must account for the already committed incoming delivery.
    events.push_back({13,ResourceEventType::SetProduction,2,ResourceType::Food,0});
    reactive=executeDeliveries(galaxy,{}, {}, &ships,events,60,options);
    check(reactive.responseMissions.size()==1 && reactive.responseAttempts==2);
    // Existing delivery is sufficient, even with a second free ship.
    Mission mission{1,1,2,ResourceType::Food,24,30,1,1,0};
    auto schedule=scheduleMissionsGreedy(galaxy,ships,{mission},12);
    reactive=executeDeliveries(galaxy,{mission},schedule,&ships,events,60,options);
    check(reactive.responseMissions.empty() && reactive.completed==1 && approxEqual(reactive.unmetConsumption,0));
    // An already completed cargo movement consumes planning-window capacity.
    route.capacity=24; check(galaxy.updateRoute(1,route));
    mission.destination=2; mission.cargoAmount=24;
    schedule=scheduleMissionsGreedy(galaxy,ships,{mission},0);
    events={{12,ResourceEventType::SetConsumption,2,ResourceType::Food,72}};
    reactive=executeDeliveries(galaxy,{mission},schedule,&ships,events,60,options);
    check(reactive.responseMissions.empty());
    // A future commitment reserves a ship even if it has not departed yet.
    route.capacity=100; check(galaxy.updateRoute(1,route));
    ships.resize(1);
    mission.cargoAmount=1;
    mission.deadline=50;
    schedule=scheduleMissionsGreedy(galaxy,ships,{mission},30);
    events={{12,ResourceEventType::SetProduction,2,ResourceType::Food,0}};
    reactive=executeDeliveries(galaxy,{mission},schedule,&ships,events,60,options);
    check(reactive.responseMissions.empty());
    check(reactive.completed==1 && reactive.responseAttempts==1);
    // A reaction after a completed arrival uses the actual new ship location.
    mission.cargoAmount=24;
    schedule=scheduleMissionsGreedy(galaxy,ships,{mission},0);
    reactive=executeDeliveries(galaxy,{mission},schedule,&ships,events,60,options);
    check(reactive.responseMissions.empty()); // Existing stock suffices to hour 60.
    // Invalid reactive configuration fails rather than running beyond a hidden horizon.
    bool rejected=false;
    try { (void)executeDeliveries(galaxy,{}, {},&ships,events,std::nullopt,options); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected);
    std::cout << "Reactive simulation checks passed\n";
}
