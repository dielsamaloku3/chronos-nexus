// Branch and Bound checks: on random small instances the pruned search finds
// the same optimum as plain exhaustive enumeration of every mission order,
// is never worse than the greedy baseline or the annealing heuristic (both
// search the same order space), prunes some prefixes, and reports a cut
// search as not optimal.
#include "chronos/exact_planner.hpp"

#include <cmath>
#include <iostream>
#include <random>
#include <source_location>
#include <stdexcept>
#include <string>

namespace {
using namespace chronos;
void check(bool ok, std::source_location where = std::source_location::current()) {
    if (!ok) throw std::runtime_error("Exact planner regression at line " + std::to_string(where.line()));
}
struct Instance {
    Galaxy galaxy;
    std::vector<Spacecraft> fleet;
    std::vector<Mission> missions;
};
// A ring of planets with a few chords, two slow ships and missions whose
// deadlines conflict, so the mission order matters.
Instance randomInstance(std::uint32_t seed, std::size_t missionCount) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> unit(0, 1);
    Instance instance;
    constexpr Id planets = 8;
    for (Id id = 1; id <= planets; ++id) {
        Planet p; p.id = id; p.x = 100 * std::cos(id); p.y = 100 * std::sin(id);
        // Odd planets consume food, so plans also differ in unmet consumption
        // and the bound's unavoidable-shortage term is exercised.
        p.resources[ResourceType::Food] = id % 2 ? ResourceStock{40, 2000, 0, 30} : ResourceStock{500, 2000, 0, 0};
        p.resources[ResourceType::Medicine] = {200, 1000, 0, 0};
        check(instance.galaxy.addPlanet(p));
    }
    Id routeId = 1;
    auto add = [&](Id from, Id to) {
        for (auto [a, b] : {std::pair{from, to}, std::pair{to, from}}) {
            Route r; r.id = routeId++; r.from = a; r.to = b;
            r.travelHours = 1 + 4 * unit(rng); r.distance = 10 * r.travelHours;
            r.fuelCost = r.distance / 4; r.capacity = 1000; r.risk = 0.01; r.reliability = 0.99;
            check(instance.galaxy.addRoute(r));
        }
    };
    for (Id id = 1; id <= planets; ++id) add(id, id % planets + 1);
    add(1, 5); add(3, 7);
    instance.fleet = {{1, 1, 60, 500, 500, 1, 0, 1, 1}, {2, 5, 60, 500, 500, 1, 0, 1, 1}};
    for (std::size_t i = 0; i < missionCount; ++i) {
        Mission m;
        m.id = static_cast<Id>(i + 1);
        m.origin = 1 + rng() % planets;
        do m.destination = 1 + rng() % planets; while (m.destination == m.origin);
        m.cargoType = unit(rng) < 0.3 ? ResourceType::Medicine : ResourceType::Food;
        m.cargoAmount = 10 + std::floor(50 * unit(rng));
        m.deadline = 8 + 20 * unit(rng);
        m.priority = std::floor(5 * unit(rng));
        m.importance = unit(rng);
        instance.missions.push_back(m);
    }
    return instance;
}
} // namespace

int main() {
    std::size_t prunedSomewhere = 0, strictlyBetterThanGreedy = 0;
    for (std::uint32_t seed = 1; seed <= 12; ++seed) {
        const auto instance = randomInstance(seed, seed <= 6 ? 5 : 6);
        const double horizon = 40;
        const auto exact = planExact(instance.galaxy, instance.fleet, instance.missions, horizon);
        ExactOptions all; all.prune = false;
        const auto brute = planExact(instance.galaxy, instance.fleet, instance.missions, horizon, all);
        check(exact.optimal && brute.optimal);
        check(std::abs(exact.bestScore - brute.bestScore) < 1e-9);
        check(exact.bestScore >= exact.baselineScore - 1e-12);
        check(exact.leaves <= brute.leaves);
        check(exact.bestOrder.size() == instance.missions.size());
        prunedSomewhere += exact.pruned + exact.duplicates;
        if (exact.bestScore > exact.baselineScore + 1e-9) ++strictlyBetterThanGreedy;
        // Civilization objective: the weaker bound plus dominance must still
        // return the optimum of plain enumeration under that objective.
        ExactOptions civ; civ.civilizationObjective = true;
        ExactOptions civAll = civ; civAll.prune = false;
        const auto civExact = planExact(instance.galaxy, instance.fleet, instance.missions, horizon, civ);
        const auto civBrute = planExact(instance.galaxy, instance.fleet, instance.missions, horizon, civAll);
        check(civExact.optimal && std::abs(civExact.bestScore - civBrute.bestScore) < 1e-9);
        check(civExact.leaves <= civBrute.leaves);
        HybridOptions options; options.evaluations = 60; options.milliseconds = 10000; options.seed = seed;
        const auto annealed = planHybrid(instance.galaxy, instance.fleet, instance.missions, horizon, options);
        check(annealed.bestScore <= exact.bestScore + 1e-9);
    }
    check(prunedSomewhere > 0);
    // A cut search reports itself as not optimal but keeps the greedy baseline.
    const auto instance = randomInstance(99, 8);
    ExactOptions tiny; tiny.nodeLimit = 5;
    const auto cut = planExact(instance.galaxy, instance.fleet, instance.missions, 40, tiny);
    check(!cut.optimal && cut.bestScore >= cut.baselineScore);
    bool rejected = false;
    try { (void)planExact(instance.galaxy, instance.fleet, randomInstance(1, 13).missions, 40); }
    catch (const std::invalid_argument&) { rejected = true; }
    check(rejected);
    std::cout << "Exact planner checks passed: B&B equals exhaustive search on 12 instances (both objectives), "
              << strictlyBetterThanGreedy << " beat greedy, " << prunedSomewhere << " prefixes cut by bound or dominance\n";
}
