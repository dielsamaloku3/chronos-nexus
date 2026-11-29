#include "chronos/civilization_score.hpp"
#include <iostream>
namespace {
void check(bool condition,const char* message) { if(!condition) throw std::runtime_error(message); }
}
int main() {
    using namespace chronos;
    Galaxy galaxy;
    Planet planet; planet.id=1; planet.population=100; planet.technology=2;
    planet.resources[ResourceType::Food]={100,200,0,10};
    check(galaxy.addPlanet(planet),"Cannot add planet");
    const auto safe=executeDeliveries(galaxy,{}, {},nullptr,{},48);
    const auto baseline=scoreCivilization(galaxy,{},safe);
    check(baseline.survival==1 && baseline.security==1,"Sufficient food must preserve survival/security");
    check(baseline.science==0 && baseline.expansion==0,"No unearned scientific or territorial growth");
    check(std::isfinite(baseline.score),"Score must be finite");
    const auto withCompute=scoreCivilization(galaxy,{},safe,1000,256ULL*1024*1024);
    check(withCompute.quality==baseline.quality && withCompute.score<baseline.score,"Computational cost must reduce final score only");
    Galaxy starving=galaxy;
    check(starving.setResourceStock(1,ResourceType::Food,{0,200,0,10}),"Cannot set food");
    const auto shortage=executeDeliveries(starving,{}, {},nullptr,{},48);
    const auto worse=scoreCivilization(starving,{},shortage);
    check(worse.survival>0 && worse.survival<1 && worse.security==0,"Starvation must affect both survival and security");
    check(worse.score<baseline.score && shortage.populationLost>0,"Resource failure should reduce score");
    FacilityOption research{1,1,"Research",1,1,0,0,0,0}; research.technologyImpact=4;
    auto developed=executeDeliveries(galaxy,{}, {},nullptr,{},48,{}, {research});
    auto improved=scoreCivilization(galaxy,{},developed);
    check(improved.science>baseline.science && improved.score>baseline.score,"Research must improve scientific objective");
    Planet colony=planet; colony.id=2; colony.kind=LocationKind::Colony;
    std::vector<Spacecraft> fleet;
    auto expanded=executeDeliveries(galaxy,{}, {},&fleet,{},48,{}, {}, {}, {{24,ColonyEvent{colony}}});
    auto expandedScore=scoreCivilization(galaxy,{},expanded);
    check(expandedScore.expansion==1 && expandedScore.survival==1,"New well-supplied colony must score expansion");
    Mission mission{1,1,1,ResourceType::Food,1,1,10,10,0};
    DeliveryResults succeeded=safe; succeeded.completedMissionIds={1}; succeeded.completed=1;
    DeliveryResults failed=safe; failed.failed=1;
    check(scoreCivilization(galaxy,{mission},succeeded).score>scoreCivilization(galaxy,{mission},failed).score,"Mission success must beat mission failure");
    DeliveryResults costly=safe;
    costly.transportationCost=100; costly.fuelConsumed=100; costly.energyConsumed=100;
    costly.waste=100; costly.accumulatedRisk=1;
    check(scoreCivilization(galaxy,{},costly).score<baseline.score,"Operational costs must reduce score");
    std::cout<<"Civilization score checks passed\n";
}
