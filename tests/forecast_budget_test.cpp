#include "chronos/shortage_missions.hpp"
#include <cassert>
#include <iostream>
int main(){
 using namespace chronos;
 Galaxy g;Planet donor;donor.id=1;donor.resources[ResourceType::Food]={100,200,0,0};
 Planet target;target.id=2;target.resources[ResourceType::Food]={10,200,0,20};
 assert(g.addPlanet(donor)&&g.addPlanet(target));
 Route route;route.id=1;route.from=1;route.to=2;route.travelHours=1;route.capacity=100;assert(g.addRoute(route));
 std::vector<Spacecraft> ships{{1,1,100,100,100,1,0,1,0}};
 std::vector<ResourceForecast> forecast{{2,ResourceType::Food,-10,.5}};
 std::vector<Mission> exact,nearby;
 appendShortageMissions(g,forecast,ships,0,exact);
 SearchBudget budget;budget.maxNodes=100;budget.maxCandidates=10;
 appendShortageMissions(g,forecast,ships,0,nearby,{},&budget,1);
 assert(exact.size()==1 && nearby.size()==1);
 assert(nearby[0].origin==1 && nearby[0].destination==2 && nearby[0].cargoAmount==10);
 assert(nearby[0].cargoAmount==exact[0].cargoAmount);
 SearchBudget exhausted;exhausted.maxNodes=0;
 std::vector<Mission> none;appendShortageMissions(g,forecast,ships,0,none,{},&exhausted,1);
 assert(none.empty() && exhausted.nodes==0 && exhausted.stopReason=="nodes");
 SearchBudget noCandidates;noCandidates.maxCandidates=0;
 appendShortageMissions(g,forecast,ships,0,none,{},&noCandidates,1);
 assert(none.empty() && noCandidates.candidates==0);
 std::vector<Mission> reserved{{7,1,2,ResourceType::Food,100,24,1,1,0}};
 appendShortageMissions(g,forecast,ships,0,reserved,{},nullptr,1);
 assert(reserved.size()==1);
 std::cout<<"Forecast budget checks passed\n";
}
