#include "chronos/civilization_score.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace chronos;
void check(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
bool closeEnough(double a,double b) { return std::abs(a-b)<1e-8; }
template<class F> void rejected(F action,const char* message) {
    bool caught=false;
    try { action(); } catch(const std::exception&) { caught=true; }
    check(caught,message);
}
Galaxy example() {
    Galaxy galaxy;
    for(Id id=1;id<=2;++id) {
        Planet p; p.id=id; p.population=100;
        p.resources[ResourceType::Food]={100,1000,0,0};
        check(galaxy.addPlanet(p),"planet");
    }
    Route r; r.id=1; r.from=1; r.to=2; r.travelHours=4; r.fuelCost=2; r.capacity=100;
    check(galaxy.addRoute(r),"route");
    r.id=2; r.from=2; r.to=1; check(galaxy.addRoute(r),"return route");
    return galaxy;
}
int main() {
    auto galaxy=example();
    std::vector<Spacecraft> fleet{{1,1,100,100,100,1,0,1,1,1},
        {2,1,100,100,100,1,0,1,1,1}};
    Mission cargo{10,1,2,ResourceType::Food,10,20,1,1,0,1};
    MissionSchedule pending;
    pending.assignments={{10,1,5,9,{1},0,1,{1},10}};
    const auto replacement=executeDeliveries(galaxy,{cargo},pending,&fleet,{},24,{}, {},{},
        {{1,ShipEvent{1,ShipChange::Destroy,0}}});
    check(replacement.completed==1 && replacement.failed==0,"pending destroyed ship must be replaced");
    check(replacement.invalidatedPlans==1 && replacement.repairAttempts==1,"world repair counters");
    check(replacement.repairedAssignments.front().spacecraftId==2,"backup ship chosen");
    check(replacement.spacecraft.at(1).destroyed,"destruction persists");
    fleet[1].capabilities=0;
    const auto incapable=executeDeliveries(galaxy,{cargo},pending,&fleet,{},24,{}, {},{},
        {{1,ShipEvent{1,ShipChange::Destroy,0}}});
    check(incapable.completed==0 && incapable.failed==1,"repair must respect capabilities");
    fleet[1].capabilities=1;
    auto active=scheduleMissionsGreedy(galaxy,{fleet[0]},{cargo},0);
    const auto destroyed=executeDeliveries(galaxy,{cargo},active,&fleet,{},24,{}, {},{},
        {{2,ShipEvent{1,ShipChange::Destroy,0}}});
    check(destroyed.failed==1 && destroyed.completed==0 && destroyed.delivered==0,"destroyed active cargo cannot arrive");
    check(destroyed.waste==10 && destroyed.fuelConsumed==2,"destroyed cargo and fuel accounting");
    check(destroyed.stocks.at(1).at(ResourceType::Food).stored==90,"destroyed cargo leaves donor");
    rejected([&]{executeDeliveries(galaxy,{}, {},&fleet,{},24,{}, {},{},
        {{1,ShipEvent{1,ShipChange::Destroy,0}},{2,ShipEvent{1,ShipChange::FailUntil,3}}});},"failure cannot revive destroyed ship");
    rejected([&]{executeDeliveries(galaxy,{}, {},&fleet,{},24,{}, {},{},
        {{1,ShipEvent{1,ShipChange::Destroy,0}},{2,ShipEvent{1,ShipChange::Restore,0}}});},"restore cannot revive destroyed ship");
    const auto repaired=executeDeliveries(galaxy,{cargo},pending,&fleet,{},24,{}, {},{},
        {{1,ShipEvent{1,ShipChange::FailUntil,7}}});
    check(repaired.completed==1 && !repaired.spacecraft.at(1).destroyed,"mechanical failure remains repairable");

    // New objects can be referenced by other inputs at the same release time.
    Planet colony; colony.id=3; colony.kind=LocationKind::Colony; colony.population=50;
    colony.resources[ResourceType::Food]={0,100,0,0};
    Route newRoute; newRoute.id=3; newRoute.from=1; newRoute.to=3;
    newRoute.travelHours=2; newRoute.capacity=100; newRoute.fuelCost=1;
    Mission released{50,1,3,ResourceType::Food,5,12,4,2,0,1};
    std::vector<WorldEvent> expansion{{2,MissionEvent{released}},{2,RouteAdditionEvent{newRoute}},
        {2,PopulationEvent{3,60}},{2,ColonyEvent{colony}}};
    const auto expanded=executeDeliveries(galaxy,{}, {},&fleet,
        {{2,ResourceEventType::SetProduction,3,ResourceType::Food,24}},12,{}, {},
        {{3,{RouteEventType::BlockRoute,3,0}}},expansion);
    check(expanded.newColonies==1 && expanded.completed==1,"colony route and mission releases");
    check(expanded.eventMissions.size()==1 && expanded.population.at(3)==60,"colony population event");
    check(closeEnough(expanded.stocks.at(3).at(ResourceType::Food).stored,15),"new colony inventory advances from release");
    check(expanded.eventsHandled==6 && expanded.repairAttempts==2,"dynamic event statistics");
    check(galaxy.planetCount()==2 && galaxy.routeCount()==2,"original galaxy immutable");
    rejected([&]{executeDeliveries(galaxy,{}, {},&fleet,
        {{1,ResourceEventType::SetProduction,3,ResourceType::Food,24}},12,{}, {},{},expansion);},"pre-release resource target invalid");
    rejected([&]{executeDeliveries(galaxy,{}, {},&fleet,{},12,{}, {},
        {{1,{RouteEventType::BlockRoute,3,0}}},expansion);},"pre-release route target invalid");
    colony.resources[ResourceType::Food].stored=std::numeric_limits<double>::quiet_NaN();
    rejected([&]{executeDeliveries(galaxy,{}, {},&fleet,{},12,{}, {},{},{{2,ColonyEvent{colony}}});},"NaN colony stock invalid");
    released.deadline=std::numeric_limits<double>::quiet_NaN();
    rejected([&]{executeDeliveries(galaxy,{}, {},&fleet,{},12,{}, {},{},{{2,MissionEvent{released}}});},"NaN released mission invalid");

    // Quarantine preserves hidden stock/rates, but demand and mortality continue.
    auto quarantineGalaxy=example();
    check(quarantineGalaxy.setResourceStock(1,ResourceType::Food,{100,1000,10,2}),"quarantine stock");
    FacilityOption farm{1,1,"Farm",1,1,5,0,0,0};
    const auto quarantine=executeDeliveries(quarantineGalaxy,{}, {},&fleet,
        {{24,ResourceEventType::SetProduction,1,ResourceType::Food,20},
         {24,ResourceEventType::SetConsumption,1,ResourceType::Food,4}},72,{}, {farm},{},
        {{0,ResourceAvailabilityEvent{1,ResourceType::Food,false}},
         {48,ResourceAvailabilityEvent{1,ResourceType::Food,true}}});
    check(closeEnough(quarantine.stocks.at(1).at(ResourceType::Food).stored,121),"production changes survive quarantine");
    check(closeEnough(quarantine.totalProduction,25) && closeEnough(quarantine.unmetConsumption,6),"quarantine production and shortage accounting");
    check(closeEnough(quarantine.populationExpected.at(1),100*std::exp(-0.04)),"life support mortality");
    check(closeEnough(quarantine.populationPotential,200) && closeEnough(quarantine.populationLost,100-100*std::exp(-0.04)),"survival denominator and losses");

    // Auto-generated responses must not steal externally reserved mission IDs.
    auto reactiveGalaxy=example();
    check(reactiveGalaxy.setResourceStock(2,ResourceType::Food,{10,100,0,0}),"response stock");
    Mission external{1,1,2,ResourceType::Food,5,24,1,1,0};
    ResponseOptions options; options.enabled=true; options.horizonDays=1;
    const auto responses=executeDeliveries(reactiveGalaxy,{}, {},&fleet,
        {{0,ResourceEventType::SetConsumption,2,ResourceType::Food,24}},24,options,{}, {},
        {{8,MissionEvent{external}}});
    check(responses.responseMissions.size()==1 && responses.responseMissions.front().id!=1,"future mission ID reserved");
    check(responses.eventMissions.size()==1 && responses.completed==2,"response and external mission both execute");

    // Demand-changing world events use the same committed-delivery-aware response.
    auto growing=example();
    check(growing.setResourceStock(2,ResourceType::Food,{10,100,24,24}),"growing colony stock");
    const auto growth=executeDeliveries(growing,{}, {},&fleet,{},24,options,{}, {},
        {{0,PopulationEvent{2,200}}});
    check(growth.responseMissions.size()==1 && growth.completed==1,"population growth triggers supply");
    check(closeEnough(growth.unmetConsumption,0),"population response prevents predictable shortage");
    const auto growthWithout=executeDeliveries(growing,{}, {},&fleet,{},24,{}, {}, {},
        {{0,PopulationEvent{2,200}}});
    check(closeEnough(growthWithout.unmetConsumption,14),"population response comparison");

    auto reopening=example();
    check(reopening.setResourceStock(2,ResourceType::Food,{10,100,0,24}),"reopening stock");
    const std::vector<WorldEvent> closure{{0,ResourceAvailabilityEvent{2,ResourceType::Food,false}},
        {4,ResourceAvailabilityEvent{2,ResourceType::Food,true}}};
    const auto restoredSupply=executeDeliveries(reopening,{}, {},&fleet,{},24,options,{}, {},closure);
    check(restoredSupply.responseMissions.size()==1 && restoredSupply.completed==1,"restored resource triggers supply");
    check(closeEnough(restoredSupply.unmetConsumption,4),"only unavoidable quarantine demand remains unmet");

    Planet needyColony; needyColony.id=3; needyColony.population=50;
    needyColony.resources[ResourceType::Food]={2,100,0,24};
    const auto settled=executeDeliveries(galaxy,{}, {},&fleet,{},24,options,{}, {},
        {{2,ColonyEvent{needyColony}},{2,RouteAdditionEvent{newRoute}}});
    check(settled.responseMissions.size()==1 && settled.completed==1,"new colony triggers supply after same-time route addition");
    check(closeEnough(settled.unmetConsumption,0),"new colony shortage prevented");
    std::cout << "World event checks passed: ships, capabilities, colonies, releases, quarantine, mortality, ID reservations\n";
}
