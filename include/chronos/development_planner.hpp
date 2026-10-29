#pragma once

#include "chronos/optimization.hpp"

namespace chronos {

struct FacilityValueWeights {
    double resources{1.0};
    double population{1.0};
    double energy{1.0};
    double strategic{1.0};
};

struct DevelopmentPlan {
    FacilitySelection selection;
    std::vector<double> estimatedValues;
};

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
            weights.strategic * facility.strategicValue);
    }
    plan.selection = chooseFacilities(facilities, plan.estimatedValues, budget);
    return plan;
}

} // namespace chronos
