#pragma once
#include "chronos/delivery_execution.hpp"
namespace chronos {
struct CivilizationScore {
    double quality{}, score{}, survival{}, security{}, economy{}, science{}, expansion{}, missions{};
    // R of the competition formula: operational cost and risk index in
    // [0,100], the mean of the bounded transport-cost, fuel and risk terms.
    double operationalCost{};
    double penalty{}; // Q = 30S + 25R + 10E + 10C + 10X + 15J - penalty.
};
// Competition score Score = alpha*Q - beta*T - gamma*M - delta*R from the
// specification. T is the execution time in seconds, M the peak memory in MiB
// and R the operational cost and risk index. The coefficients are announced
// by the course; the default (1,0,0,0) gives Score = Q.
struct ScoreWeights { double alpha{1}, beta{}, gamma{}, delta{}; };
inline double competitionScore(const ScoreWeights& w, double quality, double seconds,
                               double memoryMiB, double operationalCost) {
    return w.alpha*quality - w.beta*seconds - w.gamma*memoryMiB - w.delta*operationalCost;
}
inline CivilizationScore scoreCivilization(const Galaxy& initial,const std::vector<Mission>& missions,
    const DeliveryResults& result,double elapsedMs=0,std::uint64_t peakBytes=0) {
    for(double value:{result.populationPotential,result.survivingPopulation,result.totalDemand,
        result.unmetConsumption,result.totalProduction,result.waste,result.elapsedHours,
        result.transportationCost,result.fuelConsumed,result.energyConsumed,result.accumulatedRisk,elapsedMs})
        if(!std::isfinite(value) || value<0) throw std::invalid_argument("Invalid civilization score input");
    CivilizationScore out;
    out.survival=result.populationPotential>0 ? std::clamp(result.survivingPopulation/result.populationPotential,0.0,1.0) : 1;
    out.security=result.totalDemand>0 ? std::clamp(1-result.unmetConsumption/result.totalDemand,0.0,1.0) : 1;
    double baselineProduction=0,initialScience=0,finalScience=0,requested=0,weightSum=0,successWeight=0;
    for(auto id:initial.planetIds()) {
        const auto& planet=*initial.findPlanet(id);
        initialScience+=planet.technology;
        for(const auto& [type,stock]:planet.resources) { (void)type; baselineProduction+=stock.productionPerDay*result.elapsedHours/24; }
    }
    for(const auto& [id,technology]:result.technology) { (void)id; finalScience+=technology; }
    const double productive=std::max(0.0,result.totalProduction-result.waste);
    const double growth=productive-baselineProduction;
    const double magnitude=std::abs(growth);
    const double growthRatio=magnitude==0 ? 0 : std::copysign(1.0/(1.0+1.0/magnitude+baselineProduction/magnitude),growth);
    out.economy=0.5+0.5*growthRatio;
    const double scienceGrowth=std::max(0.0,finalScience-initialScience);
    out.science=scienceGrowth==0 ? 0 : 1.0/(1.0+1.0/scienceGrowth);
    const double newLocations=static_cast<double>(result.stocks.size())-static_cast<double>(initial.planetCount());
    out.expansion=std::clamp(newLocations/std::max(1.0,static_cast<double>(initial.planetCount())),0.0,1.0);
    const std::unordered_set<Id> completed(result.completedMissionIds.begin(),result.completedMissionIds.end());
    for(const auto& mission:missions) {
        if(!std::isfinite(mission.priority) || mission.priority<0 || !std::isfinite(mission.importance) ||
            mission.importance<0 || !std::isfinite(mission.cargoAmount) || mission.cargoAmount<0)
            throw std::invalid_argument("Invalid civilization mission weight");
        const double weight=(1.0+mission.priority)*(1.0+mission.importance);
        weightSum+=weight; requested+=mission.cargoAmount;
        if(completed.contains(mission.id)) successWeight+=weight;
    }
    for(double value:{baselineProduction,initialScience,finalScience,requested,weightSum,successWeight})
        if(!std::isfinite(value) || value<0) throw std::invalid_argument("Civilization score overflow");
    out.missions=weightSum>0 ? successWeight/weightSum : 1;
    const double scale=std::max(1.0,requested);
    auto bounded=[](double value,double reference) {
        // Division first avoids overflowing reference+value for large valid inputs.
        return value==0 ? 0.0 : 1.0/(1.0+reference/value);
    };
    const double failedFraction=missions.empty()?0:static_cast<double>(result.failed)/missions.size();
    out.penalty=2*bounded(result.transportationCost,scale)+2*bounded(result.fuelConsumed,scale)
        +2*bounded(result.energyConsumed,scale)+5*bounded(result.waste,scale)
        +2*bounded(result.accumulatedRisk,1)+5*failedFraction;
    // Same expression as before the penalty was reported, so Q is bit-identical.
    out.quality=30*out.survival+25*out.security+10*out.economy+10*out.science+10*out.expansion+15*out.missions
        -2*bounded(result.transportationCost,scale)-2*bounded(result.fuelConsumed,scale)
        -2*bounded(result.energyConsumed,scale)-5*bounded(result.waste,scale)
        -2*bounded(result.accumulatedRisk,1)-5*failedFraction;
    out.operationalCost=100.0*(bounded(result.transportationCost,scale)+bounded(result.fuelConsumed,scale)
        +bounded(result.accumulatedRisk,1))/3.0;
    out.score=out.quality-bounded(std::max(0.0,elapsedMs),1000)-bounded(static_cast<double>(peakBytes),256.0*1024*1024);
    if(!std::isfinite(out.score)) throw std::invalid_argument("Civilization score overflow");
    return out;
}
} // namespace chronos
