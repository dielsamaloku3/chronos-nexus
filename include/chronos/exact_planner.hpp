#pragma once
#include "chronos/civilization_score.hpp"
#include "chronos/hybrid_planner.hpp"
#include <chrono>
#include <cstring>
#include <numeric>
#include <string>
#include <unordered_set>

namespace chronos {
// Exact Branch and Bound over mission orders, for small instances.
//
// Search space: every permutation of the missions. A permutation is decoded by
// the same feasibility-checking greedy scheduler the heuristics use (it
// processes missions in that order and gives each the cheapest feasible ship
// and route) and scored by executing the plan, exactly like planHybrid. So the
// result is the best plan any mission order can give: the optimum the hill
// climbing and simulated annealing walks are searching for, which lets the
// experiments measure their optimality gap.
//
// Branching fixes the order one position at a time (a prefix). Bounding: the
// greedy decoder treats missions in order, so the prefix's assignments do not
// depend on what follows. A prefix mission the decoder could not assign is lost
// for every completion of that prefix. The upper bound assumes every other
// mission completes with its full cargo, and the penalties are those the
// prefix plan already has (executed on its own):
//   UB = 100 * (0.65 * (W - lostWeight)/W + 0.35 * (R - lostCargo)/R)
//        - 20 * max(0, Up - Crest) / R - fuel, cost and risk terms of the prefix,
// with Up the unmet consumption of the prefix plan and Crest the cargo of the
// missions not yet placed. It is an upper bound of evaluatePlan: completion is
// a subset of assignment; one more delivered unit prevents at most one unit of
// unmet consumption (taking cargo from an origin only adds to it); adding
// missions never removes fuel, transport cost or risk; waste is >= 0.
// tests/exact_test.cpp and tools/exact_benchmark.cpp check the result against
// plain enumeration of every order.
// A prefix whose UB is not above the incumbent is pruned.
//
// Civilization objective (civilizationObjective): the plan is scored by the
// full civilization quality Q = 30S + 25R + 10E + 10C + 10X + 15J - penalties.
// Survival, security, economy, science and expansion can change in either
// direction as missions are added (population growth raises demand), so the
// bound takes their maximum 1 and keeps only what is certain: the lost mission
// utility in J and the transport, fuel and risk penalties already incurred:
//   UB = 30 + 25 + 10 + 10 + 10 + 15 * (W - lostWeight)/W - prefix penalties.
// This bound is weaker; dominance below, which is exact for any objective,
// does most of the pruning.
//
// Dominance (memoization): the decoder's state after a prefix (ship positions
// and times, route capacity, stock ledger) is determined by the assignments
// it made. Two prefixes over the same mission set with the same assignments
// (ship, departure, arrival, routes, cargo per mission) therefore lead to the
// same plan for every completion, so only the first is expanded. With few
// ships, many orders of independent missions decode to the same assignments,
// and this cut removes most of the n! leaves.
//
// The incumbent starts
// at the earliest-deadline order (the greedy baseline), so the search is never
// worse than greedy. Children are tried in deadline order, which reaches good
// incumbents early.
//
// Worst case O(n! * n * S), S the cost of one decode: only for n <= ~10.
// nodeLimit and milliseconds stop it early; `optimal` says whether the search
// finished (a proven optimum) or was cut (best found so far).
struct ExactOptions {
    std::uint64_t nodeLimit{5'000'000};
    double milliseconds{60'000};
    bool prune{true}; // false = plain exhaustive enumeration (for verification).
    // Decoder settings, as in HybridOptions; the bound holds for both because
    // the decoder still treats missions strictly in order.
    bool stockAware{};
    bool weightedNearby{};
    bool civilizationObjective{}; // Score by full civilization quality instead of the operational score.
};
struct ExactResult {
    MissionSchedule schedule;
    std::vector<Id> bestOrder;
    double baselineScore{};
    double bestScore{};
    std::uint64_t nodes{};        // Prefixes expanded (decodes of partial orders).
    std::uint64_t leaves{};       // Complete orders scheduled and executed.
    std::uint64_t pruned{};       // Prefixes cut by the bound.
    std::uint64_t duplicates{};   // Prefixes cut by dominance (same decoded state).
    bool optimal{};               // Search finished: bestScore is the optimum.
    double milliseconds{};
};

inline ExactResult planExact(const Galaxy& galaxy, const std::vector<Spacecraft>& fleet,
    const std::vector<Mission>& missions, double horizon, const ExactOptions& options = {},
    const std::vector<FacilityOption>& construction = {}) {
    if (!std::isfinite(horizon) || horizon < 0 || missions.size() > 12)
        throw std::invalid_argument("Exact planner: finite horizon and at most 12 missions");
    const auto start = std::chrono::steady_clock::now();
    auto elapsed = [&] {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    };
    ExactResult result;
    std::vector<Mission> prefix;
    std::vector<char> used(missions.size(), 0);
    std::vector<Mission> pool = missions;
    for (auto& mission : pool) mission.deadline = std::min(mission.deadline, horizon);
    mergeSortMissionsByDeadline(pool); // Child order: earliest deadline first.
    const std::size_t n = pool.size();
    double totalWeight = 0, totalCargo = 0;
    std::vector<double> weight(n);
    for (std::size_t i = 0; i < n; ++i) {
        weight[i] = (1 + pool[i].priority) * (1 + pool[i].importance);
        totalWeight += weight[i];
        totalCargo += pool[i].cargoAmount;
    }
    const double scale = std::max(1.0, totalCargo);
    auto bounded = [](double value, double reference) { return value == 0 ? 0.0 : 1.0 / (1.0 + reference / value); };
    auto upperBound = [&](double lostWeight, double lostCargo, const DeliveryResults& partial,
                          double restCargo) {
        if (options.civilizationObjective) {
            const double utility = totalWeight == 0 ? 1.0 : (totalWeight - lostWeight) / totalWeight;
            return 30.0 + 25.0 + 10.0 + 10.0 + 10.0 + 15.0 * utility
                - 2 * bounded(partial.transportationCost, scale) - 2 * bounded(partial.fuelConsumed, scale)
                - 2 * bounded(partial.accumulatedRisk, 1.0);
        }
        const double mission = totalWeight == 0 ? 1.0 : (totalWeight - lostWeight) / totalWeight;
        const double cargo = totalCargo == 0 ? 1.0 : std::clamp((totalCargo - lostCargo) / scale, 0.0, 1.0);
        const double unavoidable = std::max(0.0, partial.unmetConsumption - restCargo);
        return 100 * (0.65 * mission + 0.35 * cargo) - 20 * unavoidable / scale
            - 2 * partial.fuelConsumed / (scale + partial.fuelConsumed)
            - 2 * partial.transportationCost / (scale + partial.transportationCost)
            - 2 * partial.accumulatedRisk / (1 + partial.accumulatedRisk);
    };
    auto evaluate = [&](const std::vector<Mission>& order) {
        auto schedule = scheduleMissionsGreedy(galaxy, fleet, order, 0, {}, {}, true, true, nullptr, 0,
            options.stockAware, options.weightedNearby);
        const auto execution = executeDeliveries(galaxy, missions, schedule, &fleet, {}, horizon, {}, construction);
        ++result.leaves;
        const double score = options.civilizationObjective
            ? scoreCivilization(galaxy, missions, execution).quality : evaluatePlan(missions, execution).score;
        return std::pair{score, std::move(schedule)};
    };
    auto keep = [&](const std::vector<Mission>& order, double score, MissionSchedule schedule) {
        result.bestScore = score;
        result.schedule = std::move(schedule);
        result.bestOrder.clear();
        for (const auto& mission : order) result.bestOrder.push_back(mission.id);
    };
    {
        auto [score, schedule] = evaluate(pool);
        result.baselineScore = score;
        keep(pool, score, std::move(schedule));
    }
    if (n == 0) { // The empty order is the only one: already evaluated.
        result.nodes = 1;
        result.optimal = true;
        result.milliseconds = elapsed();
        return result;
    }
    // Exact fingerprint of a decoded prefix: mission set + every assignment.
    std::unordered_set<std::string> seenStates;
    auto fingerprint = [&](const MissionSchedule& partial) {
        std::string key(used.begin(), used.end());
        auto add = [&](const auto& value) {
            char bytes[sizeof(value)];
            std::memcpy(bytes, &value, sizeof(value));
            key.append(bytes, sizeof(value));
        };
        auto sorted = partial.assignments;
        std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.missionId < b.missionId; });
        for (const auto& a : sorted) {
            add(a.missionId); add(a.spacecraftId); add(a.departure); add(a.arrival); add(a.cargoAmount);
            add(a.routeIds.size()); for (const Id id : a.routeIds) add(id);
            add(a.cargoRouteIds.size()); for (const Id id : a.cargoRouteIds) add(id);
        }
        return key;
    };
    bool stopped = false;
    // Depth-first; each frame decodes its prefix once to get the lost weight.
    auto search = [&](auto&& self) -> void {
        if (stopped) return;
        if (result.nodes >= options.nodeLimit || elapsed() >= options.milliseconds) { stopped = true; return; }
        ++result.nodes;
        if (prefix.size() == n) {
            auto [score, schedule] = evaluate(prefix);
            if (score > result.bestScore + 1e-10) keep(prefix, score, std::move(schedule));
            return;
        }
        if (options.prune && !prefix.empty()) {
            const auto partial = scheduleMissionsGreedy(galaxy, fleet, prefix, 0, {}, {}, true, true, nullptr, 0,
                options.stockAware, options.weightedNearby);
            if (!seenStates.insert(fingerprint(partial)).second) { ++result.duplicates; return; }
            const auto executed = executeDeliveries(galaxy, missions, partial, &fleet, {}, horizon, {}, construction);
            std::unordered_map<Id, double> assigned;
            for (const auto& a : partial.assignments) assigned[a.missionId] += a.cargoAmount;
            double lostWeight = 0, lostCargo = 0, restCargo = 0;
            for (std::size_t i = 0; i < n; ++i) if (!used[i]) restCargo += pool[i].cargoAmount;
            for (std::size_t i = 0; i < n; ++i) if (used[i]) {
                const auto it = assigned.find(pool[i].id);
                if (it == assigned.end()) { lostWeight += weight[i]; lostCargo += pool[i].cargoAmount; }
                else lostCargo += std::max(0.0, pool[i].cargoAmount - it->second);
            }
            if (upperBound(lostWeight, lostCargo, executed, restCargo) <= result.bestScore + 1e-10) {
                ++result.pruned; return;
            }
        }
        for (std::size_t i = 0; i < n && !stopped; ++i) if (!used[i]) {
            used[i] = 1; prefix.push_back(pool[i]);
            self(self);
            prefix.pop_back(); used[i] = 0;
        }
    };
    search(search);
    result.optimal = !stopped;
    result.milliseconds = elapsed();
    return result;
}
} // namespace chronos
