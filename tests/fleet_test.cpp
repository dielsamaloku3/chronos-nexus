#include "chronos/delivery_execution.hpp"
#include <iostream>
#include <stdexcept>
void check(bool ok) { if (!ok) throw std::runtime_error("Fleet regression"); }
int main() {
    using namespace chronos;
    Galaxy g;
    for (Id id=1; id<=3; ++id) {
        Planet p; p.id=id; p.resources[ResourceType::Food]={100,1000,0,0};
        check(g.addPlanet(p));
    }
    Route r; r.id=1; r.from=1; r.to=2; r.travelHours=2; r.fuelCost=5; r.capacity=100; r.distance=10; r.risk=0.25;
    check(g.addRoute(r));
    r.id=2; r.from=2; r.to=3; r.travelHours=3; r.fuelCost=7;
    check(g.addRoute(r));
    std::vector<Spacecraft> fleet{{1,1,200,100,100,1,0,1,1}};
    std::vector<Mission> missions{{20,1,2,ResourceType::Food,10,10,1,1,0},
                                  {10,2,3,ResourceType::Food,10,10,1,1,0}};
    ScheduledMission a; a.missionId=20; a.spacecraftId=1; a.arrival=2;
    a.routeIds={1}; a.cargoRouteIds={1}; a.cargoAmount=10;
    ScheduledMission b; b.missionId=10; b.spacecraftId=1; b.departure=2; b.arrival=5;
    b.routeIds={2}; b.cargoRouteIds={2}; b.cargoAmount=10;
    MissionSchedule schedule; schedule.assignments={a,b};
    auto result=executeDeliveries(g,missions,schedule,&fleet);
    check(result.completed==2 && result.spacecraft.at(1).location==3);
    check(result.spacecraft.at(1).fuel==88 && result.fuelConsumed==12);
    check(result.spacecraft.at(1).availableAt==5); check(result.distanceTravelled==20 && result.transportationCost==5 && result.accumulatedRisk==0.5 && result.flightHours==5);
    fleet[0].fuel=4;
    result=executeDeliveries(g,missions,schedule,&fleet);
    check(result.failed==2 && result.fuelConsumed==0 && result.spacecraft.at(1).location==1);
    check(result.distanceTravelled==0 && result.transportationCost==0 && result.accumulatedRisk==0); fleet[0].fuel=100;
    schedule.assignments[1].departure=1; schedule.assignments[1].arrival=4;
    result=executeDeliveries(g,missions,schedule,&fleet);
    check(result.completed==1 && result.failed==1 && result.spacecraft.at(1).fuel==95);
    schedule.assignments={a,b};
    missions[0].cargoAmount=101;
    result=executeDeliveries(g,missions,schedule,&fleet);
    check(result.failed==2 && result.fuelConsumed==0 && result.spacecraft.at(1).location==1);
    // Empty approach reaches origin, but failed pickup burns only approach fuel.
    missions={{30,2,3,ResourceType::Food,101,20,1,1,0}};
    a.missionId=30; a.arrival=5; a.routeIds={1,2}; a.cargoRouteIds={2};
    schedule.assignments={a};
    result=executeDeliveries(g,missions,schedule,&fleet);
    check(result.failed==1 && result.spacecraft.at(1).location==2);
    check(result.spacecraft.at(1).fuel==95 && result.spacecraft.at(1).availableAt==2);
    check(result.distanceTravelled==10 && result.transportationCost==2 && result.accumulatedRisk==0.25); fleet[0].speed=2;
    missions={{1,1,2,ResourceType::Food,10,1.5,1,1,0}};
    auto faster = scheduleMissionsGreedy(g, fleet, missions, 0);
    check(faster.assignments.size()==1 && faster.assignments[0].arrival==1);
    result=executeDeliveries(g,missions,faster,&fleet);
    check(result.completed==1 && result.spacecraft.at(1).availableAt==1);
    check(result.fuelConsumed==5); check(result.distanceTravelled==10 && result.transportationCost==1 && result.flightHours==1);
    fleet[0].speed=1;
    check(scheduleMissionsGreedy(g,fleet,missions,0).assignments.empty());
    fleet[0].speed=0;
    check(scheduleMissionsGreedy(g,fleet,missions,0).assignments.empty());
    bool rejected=false;
    try { (void)executeDeliveries(g,missions,faster,&fleet); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected);
    fleet={{1,1,10,100,100,1,0,1,0},{2,1,10,100,100,1,0,1,0}};
    missions={{1,1,2,ResourceType::Food,10,10,1,1,0},
              {2,1,2,ResourceType::Food,10,10,1,1,0}};
    Route narrow=*g.findRoute(1);
    narrow.capacity=10;
    check(g.updateRoute(1,narrow));
    auto cached=scheduleMissionsGreedy(g,fleet,missions,0);
    auto uncached=scheduleMissionsGreedy(g,fleet,missions,0,{}, {},false,false);
    check(cached.assignments.size()==1 && uncached.assignments.size()==1);
    check(cached.assignments.front().spacecraftId==uncached.assignments.front().spacecraftId);
    check(cached.unscheduledMissionIds==uncached.unscheduledMissionIds);
    check(cached.routeCacheHits>0 && cached.routeNodesExplored<uncached.routeNodesExplored);
    std::cout << "Fleet checks passed\n";
}
