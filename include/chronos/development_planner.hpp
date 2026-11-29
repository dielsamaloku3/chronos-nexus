#pragma once

#include "chronos/optimization.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace chronos {

struct FacilityValueWeights {
    double resources{1.0};
    double population{1.0};
    double energy{1.0};
    double strategic{1.0};
    double technology{1.0};
    double defense{1.0};
};

struct DevelopmentPlan {
    FacilitySelection selection;
    std::vector<double> estimatedValues;
    bool approximate{};
};

// Modified density greedy: retain all free positive-value facilities and choose
// the better of density packing and the best single affordable paid facility.
// For nonnegative 0/1 knapsack values this is a 1/2 approximation.
[[nodiscard]] inline DevelopmentPlan planDevelopmentAdaptive(
    const std::vector<FacilityOption>& facilities,std::uint64_t budget,
    std::uint64_t maxDpCells=5000000) {
    DevelopmentPlan plan;
    std::uint64_t usefulBudget=0;
    for(const auto& facility:facilities) {
        double value=facility.resourceImpact+facility.populationImpact+facility.energyImpact+facility.strategicValue+facility.technologyImpact+facility.defenseImpact;
        if(!std::isfinite(value) || value<0) throw std::invalid_argument("Invalid facility value");
        plan.estimatedValues.push_back(value);
        if(facility.constructionCost<=budget)
            usefulBudget+=std::min(facility.constructionCost,budget-usefulBudget);
    }
    const auto capacity=std::min(budget,usefulBudget);
    if(static_cast<long double>(capacity+static_cast<long double>(1))*facilities.size()<=maxDpCells) {
        plan.selection=chooseFacilities(facilities,plan.estimatedValues,budget);
        return plan;
    }
    plan.approximate=true;
    std::vector<std::size_t> paid;
    std::optional<std::size_t> single;
    FacilitySelection free;
    for(std::size_t i=0;i<facilities.size();++i) {
        const auto cost=facilities[i].constructionCost;
        if(cost==0) { free.facilityIds.push_back(facilities[i].id); free.totalValue+=plan.estimatedValues[i]; }
        else if(cost<=budget) {
            paid.push_back(i);
            if(!single || plan.estimatedValues[i]>plan.estimatedValues[*single]) single=i;
        }
    }
    std::stable_sort(paid.begin(),paid.end(),[&](auto a,auto b) {
        return static_cast<long double>(plan.estimatedValues[a])/facilities[a].constructionCost >
               static_cast<long double>(plan.estimatedValues[b])/facilities[b].constructionCost;
    });
    plan.selection=free;
    for(auto i:paid) if(facilities[i].constructionCost<=budget-plan.selection.totalCost) {
        plan.selection.facilityIds.push_back(facilities[i].id);
        plan.selection.totalCost+=facilities[i].constructionCost;
        plan.selection.totalValue+=plan.estimatedValues[i];
    }
    if(single && free.totalValue+plan.estimatedValues[*single]>plan.selection.totalValue) {
        plan.selection=free;
        plan.selection.facilityIds.push_back(facilities[*single].id);
        plan.selection.totalCost=facilities[*single].constructionCost;
        plan.selection.totalValue+=plan.estimatedValues[*single];
    }
    return plan;
}

// Converts each facility's modeled impacts into a transparent value, then
// applies the existing 0/1 knapsack dynamic program under the budget.
[[nodiscard]] inline DevelopmentPlan planDevelopment(
    const std::vector<FacilityOption>& facilities, std::uint64_t budget,
    const FacilityValueWeights& weights = {}) {
    DevelopmentPlan plan;
    plan.estimatedValues.reserve(facilities.size());
    for (const FacilityOption& facility : facilities) {
        plan.estimatedValues.push_back(
            weights.resources * facility.resourceImpact +
            weights.population * facility.populationImpact +
            weights.energy * facility.energyImpact +
            weights.strategic * facility.strategicValue + weights.technology * facility.technologyImpact +
            weights.defense * facility.defenseImpact);
    }
    plan.selection = chooseFacilities(facilities, plan.estimatedValues, budget);
    return plan;
}

} // namespace chronos
