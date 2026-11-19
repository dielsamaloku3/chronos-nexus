#include "chronos/development_planner.hpp"
#include "chronos/delivery_execution.hpp"
#include <iostream>
#include <stdexcept>
void check(bool value) { if(!value) throw std::runtime_error("Construction regression"); }
int main() {
    using namespace chronos;
    Galaxy galaxy;
    Planet p; p.id=1; p.population=100; p.strategicImportance=2;
    p.resources[ResourceType::Food]={10,100,0,10};
    p.resources[ResourceType::Energy]={0,100,0,0};
    check(galaxy.addPlanet(p));
    FacilityOption farm{1,1,"Farm",20,1,20,5,3,2};
    FacilityOption expensive{2,1,"Large farm",100,1,100,0,0,0};
    auto development=planDevelopment({farm,expensive},20);
    check(development.selection.facilityIds==std::vector<Id>{1});
    check(development.selection.totalCost==20);
    auto baseline=executeDeliveries(galaxy,{}, {},nullptr,{},48);
    auto built=executeDeliveries(galaxy,{}, {},nullptr,{},48,{}, {farm});
    check(baseline.unmetConsumption==10 && built.unmetConsumption==0);
    check(built.stocks.at(1).at(ResourceType::Food).stored==10);
    check(built.stocks.at(1).at(ResourceType::Energy).stored==3);
    check(built.population.at(1)==105 && built.strategicImportance.at(1)==4);
    check(built.completedFacilities==std::vector<Id>{1});
    check(galaxy.findPlanet(1)->population==100);
    auto completion=executeDeliveries(galaxy,{}, {},nullptr,{},24,{}, {farm});
    check(completion.stocks.at(1).at(ResourceType::Food).stored==0);
    check(completion.stocks.at(1).at(ResourceType::Food).productionPerDay==20);
    bool rejected=false;
    try { (void)executeDeliveries(galaxy,{}, {},nullptr,{},12,{}, {farm}); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected);
    rejected=false;
    try { (void)executeDeliveries(galaxy,{}, {},nullptr,{},48,{}, {farm,farm}); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected);
    std::cout << "Construction checks passed\n";
}
