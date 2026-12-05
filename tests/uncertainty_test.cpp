#include "chronos/uncertainty.hpp"
#include <iostream>
void check(bool value) { if(!value) throw std::runtime_error("Uncertainty regression"); }
int main() {
    using namespace chronos;
    Galaxy galaxy;
    for(Id id=1;id<=2;++id) {
        Planet p; p.id=id; p.resources[ResourceType::Food]={100,1000,0,0};
        check(galaxy.addPlanet(p));
    }
    Route r; r.id=1; r.from=1; r.to=2; r.travelHours=2; r.fuelCost=5; r.capacity=100;
    check(galaxy.addRoute(r));
    std::vector<Spacecraft> fleet{{1,1,100,100,100,1,0,1,1}};
    std::vector<Mission> missions{{1,1,2,ResourceType::Food,10,2,1,1,0}};
    auto plan=scheduleMissionsGreedy(galaxy,fleet,missions,0);
    const auto perfect=stressTestPlan(galaxy,fleet,missions,plan,10,5,0,42);
    for(const auto& sample:perfect.samples) check(sample.completed==1 && sample.failed==0);
    check(perfect.scoreStdDev==0);
    const auto delayed=stressTestPlan(galaxy,fleet,missions,plan,10,5,1,42);
    for(const auto& sample:delayed.samples) check(sample.completed==0 && sample.failed==1 && sample.delivered==10);
    const auto repeated=stressTestPlan(galaxy,fleet,missions,plan,10,5,1,42);
    check(delayed.meanScore==repeated.meanScore && delayed.worstScore==repeated.worstScore);
    r.reliability=0; check(galaxy.updateRoute(1,r));
    const auto blocked=stressTestPlan(galaxy,fleet,missions,plan,10,3,0,42);
    for(const auto& sample:blocked.samples) check(sample.completed==0 && sample.failed==1 && sample.delivered==0);
    check(galaxy.findRoute(1)->available); // Scenarios never mutate their input.
    r.reliability=1; check(galaxy.updateRoute(1,r)); fleet[0].reliability=0;
    const auto brokenShip=stressTestPlan(galaxy,fleet,missions,plan,10,3,0,42);
    for(const auto& sample:brokenShip.samples) check(sample.completed==0 && sample.failed==1);
    // Early arrivals: nominal 2 h may take 1 h to 2 h (early 0.5, no delay),
    // so the 2 h deadline always holds; with delay 1.0 too (1 h to 4 h) some
    // runs arrive late and some on time, and replays stay deterministic.
    fleet[0].reliability=1; r.maxEarlyFraction=0.5; check(galaxy.updateRoute(1,r));
    const auto early=stressTestPlan(galaxy,fleet,missions,plan,10,20,0,42);
    for(const auto& sample:early.samples) check(sample.completed==1 && sample.failed==0);
    r.maxDelayFraction=1.0; check(galaxy.updateRoute(1,r));
    const auto mixed=stressTestPlan(galaxy,fleet,missions,plan,10,40,0,42);
    std::size_t onTime=0;
    for(const auto& sample:mixed.samples) onTime+=sample.completed;
    check(onTime>0 && onTime<mixed.samples.size());
    check(mixed.meanScore==stressTestPlan(galaxy,fleet,missions,plan,10,40,0,42).meanScore);
    r.maxEarlyFraction=0.95; check(!galaxy.updateRoute(1,r)); // Above the 0.9 limit.
    std::cout << "Uncertainty checks passed: delays, early arrivals, outages, ship failure, deterministic replay\n";
}
