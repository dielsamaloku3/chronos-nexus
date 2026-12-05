#pragma once
#include "chronos/hybrid_planner.hpp"

namespace chronos {
// Stock-aware admission plus priority construction. Evaluate against the complete
// mission set: omitted jobs never disappear from the score denominator.
inline HybridResult planSelective(const Galaxy& galaxy,const std::vector<Spacecraft>& fleet,
    const std::vector<Mission>& missions,double horizon,const HybridOptions& options={},
    bool cache=true,const std::vector<FacilityOption>& facilities={},SearchBudget* budget=nullptr,
    std::size_t nearby=8) {
    if(!std::isfinite(horizon)||horizon<0) throw std::invalid_argument("Invalid selective horizon");
    HybridResult result;
    auto evaluate=[&](MissionSchedule schedule) {
        std::unordered_set<Id> assigned;
        for(const auto& a:schedule.assignments) assigned.insert(a.missionId);
        schedule.unscheduledMissionIds.clear();
        for(const auto& m:missions) if(!assigned.contains(m.id)) schedule.unscheduledMissionIds.push_back(m.id);
        const auto execution=executeDeliveries(galaxy,missions,schedule,&fleet,{},horizon,{},facilities);
        const double score=options.civilizationObjective?scoreCivilization(galaxy,missions,execution).quality:evaluatePlan(missions,execution).score;
        result.nodes+=schedule.routeNodesExplored; result.candidates+=schedule.candidateAssignmentsChecked;
        if(result.evaluations++==0) {result.baselineScore=score;result.bestScore=score;result.schedule=schedule;}
        else if(score>result.bestScore+1e-10){result.bestScore=score;result.schedule=std::move(schedule);}
        result.convergence.push_back(result.bestScore);
    };
    evaluate({}); // Explicit no-action reference; future events are never used.
    auto order=missions;
    auto utility=[&](const Mission& m) {
        const auto* target=galaxy.findPlanet(m.destination);
        double deficit=0;
        if(target) if(auto it=target->resources.find(m.cargoType);it!=target->resources.end())
            deficit=std::max(0.0,(it->second.consumptionPerDay-it->second.productionPerDay)*horizon/24-it->second.stored);
        return (1+m.priority)*(1+m.importance)*(1+std::min(2.0,deficit/(1+m.cargoAmount)));
    };
    std::stable_sort(order.begin(),order.end(),[&](const auto& a,const auto& b){return utility(a)>utility(b);});
    std::unordered_map<Id,std::unordered_map<ResourceType,double>> available;
    for(auto id:galaxy.planetIds()) for(const auto& [type,s]:galaxy.findPlanet(id)->resources)
        available[id][type]=std::max(0.0,s.stored-std::max(0.0,s.consumptionPerDay-s.productionPerDay)*horizon/24);
    std::vector<Mission> admitted;
    for(auto m:order) {
        m.deadline=std::min(m.deadline,horizon);
        auto& stock=available[m.origin][m.cargoType];
        if(m.cargoAmount<=stock && m.deadline>=0) {stock-=m.cargoAmount;admitted.push_back(m);}
    }
    evaluate(scheduleMissionsGreedy(galaxy,fleet,admitted,0,{}, {},true,cache,budget,nearby,options.stockAware,options.weightedNearby));
    if(!budget || budget->check()) {
        for(auto& m:order) m.deadline=std::min(m.deadline,horizon);
        evaluate(scheduleMissionsGreedy(galaxy,fleet,order,0,{}, {},true,cache,budget,nearby,options.stockAware,options.weightedNearby));
    }
    return result;
}
}
