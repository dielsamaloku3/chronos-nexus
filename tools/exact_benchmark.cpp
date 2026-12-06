// Exact vs heuristic comparison on small sub-instances of a dataset.
// For each size n and seed: n random missions of the dataset, `ships` random
// spacecraft (few ships, so missions compete), then
//   greedy     earliest-deadline order (the baseline),
//   hill       hill climbing over mission orders,
//   annealing  simulated annealing over mission orders,
//   genetic    genetic algorithm (OX crossover) over mission orders,
//   bnb        exact Branch and Bound over the same order space,
//   exhaustive plain enumeration of all n! orders (n <= MAX_EXHAUSTIVE),
// and the optimality gap of each heuristic to the B&B optimum. The run fails
// if B&B and enumeration disagree.
// Usage: exact_benchmark DATASET MAX_N SEEDS SHIPS EVALUATIONS OUTPUT.csv [MAX_EXHAUSTIVE]
#include "chronos/dataset.hpp"
#include "chronos/exact_planner.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <random>
#include <string>

int main(int argc, char** argv) {
    if (argc < 7) {
        std::cerr << "Usage: exact_benchmark DATASET MAX_N SEEDS SHIPS EVALUATIONS OUTPUT.csv\n";
        return 2;
    }
    try {
        const auto data = chronos::loadDataset(argv[1]);
        const std::size_t maxN = std::stoul(argv[2]), seeds = std::stoul(argv[3]),
            shipCount = std::stoul(argv[4]), evaluations = std::stoul(argv[5]),
            maxExhaustive = argc > 7 ? std::stoul(argv[7]) : 7;
        if (maxN < 2 || maxN > 11 || data.missions.size() < maxN || data.ships.size() < shipCount || shipCount == 0)
            throw std::invalid_argument("Need 2 <= MAX_N <= 11 and enough missions and ships");
        std::ofstream out(argv[6]);
        out << "n,seed,method,score,gap,ms,evaluated,optimal,pruned,duplicates\n";
        using Clock = std::chrono::steady_clock;
        for (std::size_t n = 4; n <= maxN; ++n)
            for (std::uint32_t seed = 1; seed <= seeds; ++seed) {
                std::mt19937 random(seed * 1000u + static_cast<std::uint32_t>(n));
                auto missions = data.missions;
                std::shuffle(missions.begin(), missions.end(), random);
                missions.resize(n);
                auto ships = data.ships;
                std::shuffle(ships.begin(), ships.end(), random);
                ships.resize(shipCount);
                double horizon = 0;
                for (const auto& mission : missions) horizon = std::max(horizon, mission.deadline);
                chronos::ExactOptions exactOptions;
                exactOptions.milliseconds = 120'000;
                const auto exact = chronos::planExact(data.galaxy, ships, missions, horizon, exactOptions);
                auto row = [&](const char* method, double score, double ms, std::uint64_t evaluated,
                               bool optimal, std::uint64_t pruned, std::uint64_t duplicates = 0) {
                    out << n << ',' << seed << ',' << method << ',' << score << ','
                        << exact.bestScore - score << ',' << ms << ',' << evaluated << ','
                        << (optimal ? 1 : 0) << ',' << pruned << ',' << duplicates << '\n';
                };
                for (const int method : {0, 1, 2}) { // hill climbing, annealing, genetic
                    const bool anneal = method == 1;
                    chronos::HybridOptions options;
                    options.evaluations = evaluations; options.milliseconds = 60'000;
                    options.seed = seed; options.annealing = anneal; options.genetic = method == 2;
                    const auto started = Clock::now();
                    const auto heuristic = chronos::planHybrid(data.galaxy, ships, missions, horizon, options);
                    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
                    if (method == 0) row("greedy", heuristic.baselineScore, 0, 1, false, 0);
                    row(method == 2 ? "genetic" : anneal ? "annealing" : "hill", heuristic.bestScore, ms,
                        heuristic.evaluations, false, 0);
                }
                row("bnb", exact.bestScore, exact.milliseconds, exact.leaves, exact.optimal, exact.pruned, exact.duplicates);
                if (n <= maxExhaustive) {
                    chronos::ExactOptions all = exactOptions;
                    all.prune = false; all.milliseconds = 600'000;
                    const auto brute = chronos::planExact(data.galaxy, ships, missions, horizon, all);
                    if (exact.optimal && brute.optimal && std::abs(brute.bestScore - exact.bestScore) > 1e-9)
                        throw std::runtime_error("B&B and exhaustive search disagree");
                    row("exhaustive", brute.bestScore, brute.milliseconds, brute.leaves, brute.optimal, 0);
                }
                std::cerr << "n=" << n << " seed=" << seed << " bnb " << exact.milliseconds << " ms, "
                          << exact.leaves << " leaves, " << exact.pruned << " pruned, " << exact.duplicates << " duplicate states"
                          << (exact.optimal ? "" : " (cut)") << '\n';
            }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "exact_benchmark: " << error.what() << '\n';
        return 1;
    }
}
