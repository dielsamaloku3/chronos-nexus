#pragma once
#include "chronos/hybrid_planner.hpp"
namespace chronos {
struct UncertaintySample {
    double score{};
    std::size_t completed{};
    std::size_t failed{};
    double delivered{};
    double shortage{};
};
struct UncertaintyResult {
    std::vector<UncertaintySample> samples;
    double commonHorizon{};
    double meanScore{};
    double worstScore{};
    double scoreStdDev{};
};
// Stress-test a frozen plan without giving the planner future random outcomes.
// Route outages are independent per edge per scenario and persist for that run.
// Ship failure is independent per ship per run. Each route's time is scaled by
// a factor uniform in [1-maxEarlyFraction, 1+maxDelayFraction] (maxDelay when
// the route has no own delay range).
inline UncertaintyResult stressTestPlan(const Galaxy& galaxy,
    const std::vector<Spacecraft>& ships, const std::vector<Mission>& missions,
    const MissionSchedule& plan, double horizon, std::size_t count,
    double maxDelay, std::uint32_t seed,
    const std::vector<ResourceEvent>& events = {},
    const std::vector<FacilityOption>& construction = {},
    const std::vector<TimedRouteEvent>& routeEvents = {},
    const std::vector<WorldEvent>& worldEvents = {}, bool civilizationObjective = false) {
    if(count==0 || count>1000 || !std::isfinite(maxDelay) || maxDelay<0 || maxDelay>10 ||
       !std::isfinite(horizon) || horizon<0)
        throw std::invalid_argument("Invalid uncertainty parameters");
    UncertaintyResult result;
    result.commonHorizon=horizon;
    double maxSpread=maxDelay;
    for(auto planet:galaxy.planetIds()) for(auto id:galaxy.outgoingRoutes(planet))
        maxSpread=std::max(maxSpread,galaxy.findRoute(id)->maxDelayFraction);
    for(const auto& assignment:plan.assignments)
        result.commonHorizon=std::max(result.commonHorizon,assignment.arrival*(1+maxSpread));
    if(!std::isfinite(result.commonHorizon)) throw std::invalid_argument("Uncertainty horizon overflow");
    std::vector<Id> routes;
    for(auto planet:galaxy.planetIds()) for(auto route:galaxy.outgoingRoutes(planet)) routes.push_back(route);
    std::sort(routes.begin(),routes.end());
    auto orderedShips=ships;
    std::sort(orderedShips.begin(),orderedShips.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    std::mt19937 random(seed);
    auto uniform=[&] { return static_cast<double>(random())/4294967296.0; };
    double mean=0, m2=0;
    for(std::size_t sample=0;sample<count;++sample) {
        auto scenario=galaxy;
        for(auto id:routes) {
            auto route=*scenario.findRoute(id);
            route.available=route.available && uniform()<route.reliability;
            // A route's own range, when the data give one, replaces the
            // global maxDelay; scenario delays never exceed what the planner saw.
            // The multiplier is uniform in [1-early, 1+spread]: a route can
            // also be faster than planned (early = 0 gives the old [1, 1+spread]).
            const double spread=route.maxDelayFraction>0 ? route.maxDelayFraction : maxDelay;
            const double early=route.maxEarlyFraction;
            route.travelHours*=1-early+uniform()*(early+spread);
            scenario.updateRoute(id,route);
        }
        auto fleet=orderedShips;
        std::unordered_map<Id,double> available,speed;
        for(auto& ship:fleet) {
            available[ship.id]=ship.availableAt;
            speed[ship.id]=ship.speed;
            if(uniform()>=ship.reliability) ship.availableAt=result.commonHorizon+1;
        }
        auto replay=plan;
        // Stable ties preserve original same-time ship sequencing.
        std::stable_sort(replay.assignments.begin(),replay.assignments.end(),[](const auto& a,const auto& b){return a.departure<b.departure;});
        for(auto& assignment:replay.assignments) {
            assignment.departure=std::max(assignment.departure,available.at(assignment.spacecraftId));
            double duration=0;
            for(auto id:assignment.routeIds) duration+=scenario.findRoute(id)->travelHours/speed.at(assignment.spacecraftId);
            assignment.arrival=assignment.departure+duration;
            available[assignment.spacecraftId]=assignment.arrival;
        }
        const auto execution=executeDeliveries(scenario,missions,replay,&fleet,events,result.commonHorizon,{},construction,routeEvents,worldEvents);
        auto evaluated=missions;
        evaluated.insert(evaluated.end(),execution.eventMissions.begin(),execution.eventMissions.end());
        const auto score=civilizationObjective ? scoreCivilization(galaxy,evaluated,execution).quality : evaluatePlan(evaluated,execution).score;
        result.samples.push_back({score,execution.completed,execution.failed,execution.delivered,execution.unmetConsumption});
        const double delta=score-mean;
        mean+=delta/static_cast<double>(sample+1);
        m2+=delta*(score-mean);
        if(sample==0 || score<result.worstScore) result.worstScore=score;
    }
    result.meanScore=mean;
    result.scoreStdDev=count>1 ? std::sqrt(std::max(0.0,m2/(count-1))) : 0;
    return result;
}
} // namespace chronos
