#include "chronos/urgent_replanning.hpp"
#include <iostream>
#include <stdexcept>
int main() {
    using namespace chronos;
    Galaxy galaxy;
    for (Id id=1; id<=3; ++id) {
        Planet p; p.id=id;
        p.resources[ResourceType::Food]={id==2 ? 3.0 : 20.0,100,0,24};
        galaxy.addPlanet(p);
    }
    Route r; r.id=1; r.from=1; r.to=2; r.travelHours=1; r.capacity=10;
    galaxy.addRoute(r);
    r.id=2; r.to=3; galaxy.addRoute(r);
    std::vector<Spacecraft> ships{{1,1,10,10,10,1,0,1,0}};
    std::vector<Mission> jobs{{1,1,3,ResourceType::Food,10,10,1,1,0},
                              {2,1,2,ResourceType::Food,10,30,1,1,0}};
    auto check=[](bool ok) { if(!ok) throw std::runtime_error("Repair regression"); };
    auto baseline=scheduleMissionsGreedy(galaxy,ships,jobs,0);
    check(baseline.assignments.front().missionId==1);
    auto repair=repairUrgentMissions(galaxy,ships,jobs,0,1);
    check(repair.schedule.assignments.size()==1);
    check(repair.schedule.assignments.front().missionId==2);
    check(repair.deferredMissionIds==std::vector<Id>{1});
    check(repair.schedule.candidateAssignmentsChecked==1);
    repair=repairUrgentMissions(galaxy,ships,jobs,0,0);
    check(repair.schedule.assignments.empty() && repair.deferredMissionIds.size()==2);
    ScheduledMission retained; retained.cargoRouteIds={1}; retained.cargoAmount=10;
    repair=repairUrgentMissions(galaxy,ships,jobs,0,1,{}, {retained});
    check(repair.schedule.assignments.empty());
    std::cout << "Urgent repair checks passed\n";
}
