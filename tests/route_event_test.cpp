#include "chronos/delivery_execution.hpp"
#include <iostream>
void check(bool ok) { if(!ok) throw std::runtime_error("Route event regression"); }
int main() {
    using namespace chronos;
    Galaxy galaxy;
    for(Id id=1;id<=4;++id) {
        Planet p; p.id=id; p.resources[ResourceType::Food]={100,1000,0,0};
        check(galaxy.addPlanet(p));
    }
    Id id=0;
    for(auto pair:{std::pair<Id,Id>{1,2},{1,3},{3,2},{2,4},{3,4}}) {
        Route r; r.id=++id; r.from=pair.first; r.to=pair.second;
        r.travelHours=1; r.fuelCost=1; r.capacity=100;
        check(galaxy.addRoute(r));
    }
    std::vector<Spacecraft> fleet{{1,1,100,100,100,1,0,1,1},{2,3,100,100,100,1,0,1,1}};
    std::vector<Mission> missions{{1,1,2,ResourceType::Food,10,10,1,1,0},
        {2,2,4,ResourceType::Food,10,10,1,1,0},{3,3,4,ResourceType::Food,10,10,1,1,0}};
    MissionSchedule plan;
    plan.assignments={{1,1,3,4,{1},0,1,{1},10},{2,1,4,5,{4},0,1,{4},10},{3,2,3,4,{5},0,1,{5},10}};
    std::vector<TimedRouteEvent> events{{2,{RouteEventType::BlockRoute,1,0}}};
    const auto result=executeDeliveries(galaxy,missions,plan,&fleet,{},12,{}, {},events);
    check(result.completed==3 && result.failed==0 && result.delivered==30);
    check(result.invalidatedPlans==2 && result.repairedAssignments.size()==2);
    check(result.repairedAssignments[0].missionId==1);
    check(result.repairedAssignments[0].routeIds==std::vector<Id>({2,3}));
    check(result.fuelConsumed==4 && result.spacecraft.at(2).availableAt==4);
    check(galaxy.findRoute(1)->available); // Original graph unchanged.
    // Repeated blocks before departure must not execute stale assignments twice.
    events.push_back({2,{RouteEventType::BlockRoute,2,0}});
    const auto stranded=executeDeliveries(galaxy,missions,plan,&fleet,{},12,{}, {},events);
    check(stranded.completed==1 && stranded.failed==2 && stranded.delivered==10);
    // A route outage after a flight starts does not teleport or abort that flight.
    events={{3.5,{RouteEventType::BlockRoute,1,0}}};
    const auto active=executeDeliveries(galaxy,missions,plan,&fleet,{},12,{}, {},events);
    check(active.completed==3 && active.invalidatedPlans==0);
    std::cout << "Route event checks passed: cascading repair, preserved plans, stale events, in-flight policy\n";
}
