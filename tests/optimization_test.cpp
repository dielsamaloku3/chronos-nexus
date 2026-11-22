#include "chronos/development_planner.hpp"
#include <iostream>
#include <random>
#include <stdexcept>
#include <unordered_set>
void check(bool ok) { if(!ok) throw std::runtime_error("Optimization oracle regression"); }
int main() {
    using namespace chronos;
    std::mt19937 random(42);
    for(int trial=0;trial<100;++trial) {
        std::vector<FacilityOption> facilities;
        std::vector<double> values;
        for(Id i=0;i<8;++i) {
            FacilityOption f; f.id=i; f.constructionCost=random()%15;
            f.resourceImpact=random()%30;
            facilities.push_back(f); values.push_back(f.resourceImpact);
        }
        const std::uint64_t budget=random()%30;
        double oracle=0;
        for(unsigned mask=0;mask<256;++mask) {
            std::uint64_t cost=0; double value=0;
            for(unsigned i=0;i<8;++i) if(mask&(1u<<i)) {cost+=facilities[i].constructionCost; value+=values[i];}
            if(cost<=budget) oracle=std::max(oracle,value);
        }
        const auto exact=chooseFacilities(facilities,values,budget);
        check(exact.totalValue==oracle && exact.totalCost<=budget);
        const auto approximate=planDevelopmentAdaptive(facilities,budget,0);
        check(approximate.selection.totalValue<=oracle && approximate.selection.totalValue>=oracle/2);
        check(approximate.selection.totalCost<=budget);
        std::unordered_set<Id> chosen(approximate.selection.facilityIds.begin(),approximate.selection.facilityIds.end());
        check(chosen.size()==approximate.selection.facilityIds.size());
    }
    FacilityOption free; free.id=1; free.resourceImpact=7;
    check(chooseFacilities({free},{7},UINT64_MAX).totalValue==7);
    FacilityOption huge; huge.id=2; huge.constructionCost=UINT64_MAX; huge.resourceImpact=10;
    check(planDevelopmentAdaptive({huge},UINT64_MAX).approximate);
    // Residual rerouting: a naive first allocation would block the cheap second flow.
    MinCostFlow network(6);
    check(network.addEdge(0,1,1,0)); check(network.addEdge(0,2,1,0));
    check(network.addEdge(1,3,1,0)); check(network.addEdge(1,4,1,1));
    check(network.addEdge(2,3,1,0)); check(network.addEdge(2,4,1,100));
    check(network.addEdge(3,5,1,0)); check(network.addEdge(4,5,1,0));
    const auto flow=network.solve(0,5,2);
    check(flow.flow==2 && flow.cost==1);
    std::cout << "Optimization checks passed: 100 exhaustive oracles, approximation bound, residual flow\n";
}
