#include "chronos/selective_planner.hpp"
#include <cassert>
#include <iostream>
int main(){
 using namespace chronos;
 Galaxy g;Planet a;a.id=1;a.population=100;a.resources[ResourceType::Food]={100,200,0,0};
 Planet b=a;b.id=2;b.resources[ResourceType::Food]={1,200,0,24};
 assert(g.addPlanet(a)&&g.addPlanet(b));Route route;route.id=1;route.from=1;route.to=2;route.travelHours=1;route.capacity=100;assert(g.addRoute(route));
 std::vector<Spacecraft> ships{{1,1,100,100,100,1,0,1,0}};
 std::vector<Mission> jobs{{1,1,2,ResourceType::Food,30,10,1,1,0}};
 HybridOptions options;options.civilizationObjective=true;
 auto result=planSelective(g,ships,jobs,24,options);
 assert(result.bestScore>result.baselineScore && result.schedule.assignments.size()==1);
 assert(result.convergence.front()<=result.convergence.back());
 SearchBudget budget;budget.maxCandidates=0;
 auto stopped=planSelective(g,ships,jobs,24,options,true,{},&budget);
 assert(stopped.schedule.assignments.empty() && stopped.schedule.unscheduledMissionIds.size()==1 && budget.candidates==0);
 // Sending scarce life support to an already stocked colony is harmful.
 assert(g.setResourceStock(1,ResourceType::Food,{10,200,0,10}));
 assert(g.setResourceStock(2,ResourceType::Food,{100,200,0,0}));jobs[0].cargoAmount=10;jobs[0].priority=0;jobs[0].importance=0;
 auto protectedPlan=planSelective(g,ships,jobs,240,options);
 assert(protectedPlan.bestScore>=protectedPlan.baselineScore);
 assert(protectedPlan.schedule.unscheduledMissionIds.size()+protectedPlan.schedule.assignments.size()==jobs.size());
 std::cout<<"Selective checks passed: useful delivery, stock protection, no-action bound, budget, complete mission denominator\n";
}
