#include "chronos/hybrid_planner.hpp"
#include "chronos/process_metrics.hpp"
#include <iostream>
#include <stdexcept>
void check(bool ok) { if(!ok) throw std::runtime_error("Hybrid regression"); }
int main() {
    using namespace chronos;
    Galaxy galaxy;
    for(Id id=1;id<=3;++id) {
        Planet p; p.id=id; p.resources[ResourceType::Food]={100,1000,0,0};
        check(galaxy.addPlanet(p));
    }
    Id id=0;
    for(const auto& endpoints : {std::pair<Id,Id>{1,2},{1,3},{3,1}}) {
        Route r; r.id=++id; r.from=endpoints.first; r.to=endpoints.second;
        r.distance=1; r.travelHours=1; r.fuelCost=1; r.capacity=100;
        check(galaxy.addRoute(r));
    }
    std::vector<Spacecraft> fleet{{1,1,100,100,100,1,0,1,1}};
    std::vector<Mission> missions{
        {1,1,2,ResourceType::Food,10,10,1,1,0},
        {2,1,3,ResourceType::Food,10,11,10,1,0},
        {3,3,1,ResourceType::Food,10,12,10,1,0}};
    HybridOptions options; options.evaluations=8; options.milliseconds=100000;
    const auto hybrid=planHybrid(galaxy,fleet,missions,24,options);
    check(hybrid.bestScore > hybrid.baselineScore);
    check(hybrid.schedule.assignments.size()==3);
    check(hybrid.evaluations<=options.evaluations);
    check(std::is_sorted(hybrid.convergence.begin(),hybrid.convergence.end()));
    const auto repeat=planHybrid(galaxy,fleet,missions,24,options);
    check(hybrid.convergence==repeat.convergence);
    check(hybrid.nodes==repeat.nodes);
    options.milliseconds=0;
    const auto bounded=planHybrid(galaxy,fleet,missions,24,options);
    check(bounded.evaluations==1 && bounded.timeLimitReached);
    check(bounded.bestScore==bounded.baselineScore);
    options.evaluations=0;
    bool rejected=false;
    try { (void)planHybrid(galaxy,fleet,missions,24,options); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected);
    const auto result=executeDeliveries(galaxy,missions,hybrid.schedule,&fleet,{},24);
    check(result.completed==3 && result.delivered==30);
    check(evaluatePlan(missions,result).score==hybrid.bestScore);
    SearchBudget limited;
    limited.maxNodes=1;
    const auto unfinished=galaxy.shortestRoute(1,2,{},nullptr,0,&limited);
    check(!unfinished.plan && limited.nodes==1 && limited.stopReason=="nodes");
    // Discovering a destination is not sufficient: a stopped search returns no path.
    SearchBudget noCandidates; noCandidates.maxCandidates=0;
    const auto none=scheduleMissionsGreedy(galaxy,fleet,missions,0,{}, {},false,true,&noCandidates);
    check(none.assignments.empty() && none.unscheduledMissionIds.size()==3);
    check(noCandidates.candidates==0 && noCandidates.stopReason=="candidates");
    SearchBudget expired; expired.deadline=std::chrono::steady_clock::now();
    check(!expired.candidate() && expired.stopReason=="time");
    std::vector<Spacecraft> localFleet{{1,2,100,100,100,1,0,1,1},{2,1,100,100,100,1,0,1,1}};
    const auto nearby=scheduleMissionsGreedy(galaxy,localFleet,{missions[0]},0,{}, {},false,true,nullptr,1);
    check(nearby.assignments.size()==1 && nearby.assignments[0].spacecraftId==2);
    check(nearby.candidateAssignmentsChecked==1);
#if defined(_WIN32) || defined(__linux__) || defined(__APPLE__)
    check(peakResidentBytes()>0);
#endif
    std::cout << "Hybrid checks passed: improvement, reproducibility, monotonicity, budget, memory\n";
}
