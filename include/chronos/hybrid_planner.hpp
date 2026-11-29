#pragma once
#include "chronos/delivery_execution.hpp"
#include "chronos/civilization_score.hpp"
#include <random>
#include <set>

namespace chronos {
// Operational objective, not a population-survival or scientific-progress model.
struct PlanningQuality {
    double score{};
    double missionFraction{};
    double deliveryFraction{};
};
inline PlanningQuality evaluatePlan(const std::vector<Mission>& missions,
                                    const DeliveryResults& result) {
    double requested = 0;
    double missionWeight=0,completedWeight=0;
    const std::unordered_set<Id> completed(result.completedMissionIds.begin(),result.completedMissionIds.end());
    for (const auto& mission : missions) {
        requested += mission.cargoAmount;
        const double weight=(1+mission.priority)*(1+mission.importance);
        if(!std::isfinite(weight) || weight<0) throw std::invalid_argument("Invalid mission utility");
        missionWeight+=weight;
        if(completed.contains(mission.id)) completedWeight+=weight;
    }
    if(!std::isfinite(requested) || !std::isfinite(missionWeight)) throw std::invalid_argument("Planning score overflow");
    PlanningQuality quality;
    quality.missionFraction = missionWeight==0 ? 1.0 : completedWeight/missionWeight;
    quality.deliveryFraction = requested == 0 ? 1.0 :
        std::clamp(result.delivered/requested,0.0,1.0);
    // Normalize resource quantities by requested cargo; cost penalties are bounded.
    const double scale = std::max(1.0,requested);
    quality.score = 100 * (0.65*quality.missionFraction + 0.35*quality.deliveryFraction)
        - 20*result.unmetConsumption/scale - 5*result.waste/scale
        - 2*result.fuelConsumed/(scale+result.fuelConsumed)
        - 2*result.transportationCost/(scale+result.transportationCost)
        - 2*result.accumulatedRisk/(1+result.accumulatedRisk);
    return quality;
}
struct HybridOptions {
    std::size_t evaluations{24}; // Includes the baseline, always evaluated once.
    double milliseconds{1000}; // Cooperative limit between evaluations.
    std::uint32_t seed{42};
    bool civilizationObjective{};
};
struct HybridResult {
    MissionSchedule schedule;
    double baselineScore{};
    double bestScore{};
    std::size_t evaluations{};
    std::size_t duplicateOrdersSkipped{};
    std::uint64_t nodes{};
    std::uint64_t candidates{};
    bool timeLimitReached{};
    std::vector<double> convergence;
};
// Greedy construction + deterministic priority seed + randomized swap search.
// Every candidate is rebuilt through the feasibility-checking greedy scheduler
// and evaluated by inventory/fleet execution. Future resource events are NOT
// visible here. The incumbent is replaced only by a strict score improvement.
inline HybridResult planHybrid(const Galaxy& galaxy,
    const std::vector<Spacecraft>& fleet, const std::vector<Mission>& missions,
    double horizon, const HybridOptions& options = {}, bool cache = true,
    const std::vector<FacilityOption>& construction = {}, SearchBudget* budget = nullptr,
    std::size_t candidateShips = 0) {
    if (!std::isfinite(horizon) || horizon < 0 || options.evaluations == 0 ||
        !std::isfinite(options.milliseconds) || options.milliseconds < 0)
        throw std::invalid_argument("Invalid hybrid horizon or budget");
    const auto start = std::chrono::steady_clock::now();
    HybridResult result;
    auto order = missions;
    // A mission after the horizon cannot contribute to this experiment.
    for (auto& mission : order) mission.deadline = std::min(mission.deadline,horizon);
    mergeSortMissionsByDeadline(order);
    auto evaluate = [&](const std::vector<Mission>& candidate) {
        auto schedule = scheduleMissionsGreedy(galaxy,fleet,candidate,0,{}, {},true,cache,budget,candidateShips);
        const auto execution = executeDeliveries(galaxy,missions,schedule,&fleet,{},horizon,{},construction);
        auto quality = evaluatePlan(missions,execution);
        if(options.civilizationObjective) quality.score=scoreCivilization(galaxy,missions,execution).quality;
        result.nodes += schedule.routeNodesExplored;
        result.candidates += schedule.candidateAssignmentsChecked;
        ++result.evaluations;
        if (result.evaluations == 1) result.baselineScore = quality.score;
        if (result.evaluations == 1 || quality.score > result.bestScore + 1e-10) {
            result.bestScore = quality.score;
            result.schedule = std::move(schedule);
            order = candidate;
        }
        result.convergence.push_back(result.bestScore);
    };
    evaluate(order);
    auto key = [](const auto& candidate) {
        std::vector<Id> ids;
        for (const auto& mission : candidate) ids.push_back(mission.id);
        return ids;
    };
    std::set<std::vector<Id>> seen{key(order)};
    std::mt19937 random(options.seed);
    // Bound attempts too: duplicate permutations must never create an infinite loop.
    const auto attempts = options.evaluations > 100000 ? 1000000 : options.evaluations*10;
    for (std::size_t attempt=0; attempt<attempts && result.evaluations<options.evaluations && order.size()>1; ++attempt) {
        if (budget && !budget->check()) break;
        if (std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count() >= options.milliseconds) {
            result.timeLimitReached = true; break;
        }
        auto candidate = order;
        if (attempt == 0) {
            std::stable_sort(candidate.begin(),candidate.end(),[](const Mission& a,const Mission& b) {
                if (a.priority != b.priority) return a.priority > b.priority;
                if (a.importance != b.importance) return a.importance > b.importance;
                return a.deadline < b.deadline;
            });
        } else {
            const auto a = random()%candidate.size();
            auto b = random()%candidate.size();
            if (a == b) b = (b+1)%candidate.size();
            std::swap(candidate[a],candidate[b]);
        }
        if (!seen.insert(key(candidate)).second) { ++result.duplicateOrdersSkipped; continue; }
        evaluate(candidate);
    }
    return result;
}
} // namespace chronos
