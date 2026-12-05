// Route-planning comparison on one dataset: Dijkstra vs A* (same optimum,
// fewer settled locations) and scalar Dijkstra vs the Pareto constrained
// search on queries with a robust-hours and reliability limit.
// Usage: route_benchmark DATASET QUERIES SEED [OUTPUT.csv]
#include "chronos/dataset.hpp"
#include "chronos/mission_scheduler.hpp"

#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <random>
#include <string>

int main(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "Usage: route_benchmark DATASET QUERIES SEED [OUTPUT.csv]\n";
        return 2;
    }
    try {
        auto data = chronos::loadDataset(argv[1]);
        const std::size_t queries = std::stoul(argv[2]);
        std::mt19937 random(static_cast<std::uint32_t>(std::stoul(argv[3])));
        const auto ids = data.galaxy.planetIds();
        if (ids.size() < 2 || queries == 0) throw std::invalid_argument("Need two locations and one query");
        const chronos::MissionRouteProfiles profiles;
        using Clock = std::chrono::steady_clock;
        auto ms = [](Clock::time_point from) {
            return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
        };
        struct Totals { double nodes{}, ms{}; std::size_t found{}; } dijkstra, astar, scalar, pareto;
        // Landmark tables are built once per weight vector before timing.
        auto setup = data.galaxy.planningOptions();
        setup.routeSearch = chronos::RouteSearch::Landmarks;
        data.galaxy.setPlanningOptions(setup);
        const auto prepared = Clock::now();
        (void)data.galaxy.costLowerBound(ids.front(), ids.back(), profiles.standard);
        (void)data.galaxy.costLowerBound(ids.front(), ids.back(), profiles.emergencyMedical);
        const double setupMs = ms(prepared);
        std::size_t costMismatches = 0, constrained = 0, paretoOnly = 0, truncated = 0;
        double labels = 0, dominated = 0;
        for (std::size_t q = 0; q < queries; ++q) {
            const auto source = ids[random() % ids.size()];
            auto target = ids[random() % ids.size()];
            if (target == source) target = ids[(random() % (ids.size() - 1) + 1 + source) % ids.size()];
            const auto& weights = q % 4 == 0 ? profiles.emergencyMedical : profiles.standard;

            auto options = data.galaxy.planningOptions();
            options.routeSearch = chronos::RouteSearch::Dijkstra; data.galaxy.setPlanningOptions(options);
            auto start = Clock::now();
            const auto plain = data.galaxy.shortestRoute(source, target, weights);
            dijkstra.ms += ms(start); dijkstra.nodes += plain.nodesExplored; dijkstra.found += plain.plan.has_value();

            options.routeSearch = chronos::RouteSearch::Landmarks; data.galaxy.setPlanningOptions(options);
            start = Clock::now();
            const auto guided = data.galaxy.shortestRoute(source, target, weights);
            astar.ms += ms(start); astar.nodes += guided.nodesExplored; astar.found += guided.plan.has_value();
            if (plain.plan.has_value() != guided.plan.has_value() ||
                (plain.plan && std::abs(plain.plan->weightedCost - guided.plan->weightedCost) >
                     1e-9 * std::max(1.0, plain.plan->weightedCost)))
                ++costMismatches;

            // Constrained query: robust hours at most 90% of the cheapest
            // path's robust hours plus the fastest path's, halved; reliability
            // at least that of the cheapest path. Tight enough that the
            // cheapest path often fails, loose enough to be often feasible.
            if (!plain.plan) continue;
            const auto fastest = data.galaxy.shortestRoute(source, target, chronos::RouteWeights{.time = 1.0});
            if (!fastest.plan) continue;
            const double robust = options.robustness;
            auto robustHours = [&](const chronos::RoutePlan& plan) {
                return plan.travelHours + robust * plan.delayHours;
            };
            const double limit = 0.5 * (robustHours(*plain.plan) + robustHours(*fastest.plan));
            const double floor = std::min(plain.plan->reliability, fastest.plan->reliability);
            ++constrained;
            start = Clock::now();
            const auto scalarPlan = data.galaxy.shortestRoute(source, target, weights);
            const bool scalarOk = scalarPlan.plan && robustHours(*scalarPlan.plan) <= limit &&
                scalarPlan.plan->reliability >= floor;
            scalar.ms += ms(start); scalar.nodes += scalarPlan.nodesExplored; scalar.found += scalarOk;
            start = Clock::now();
            const auto labelled = data.galaxy.constrainedRoute(source, target, weights, limit, floor);
            pareto.ms += ms(start); pareto.nodes += labelled.nodesExplored; pareto.found += labelled.plan.has_value();
            labels += labelled.labelsCreated; dominated += labelled.labelsDominated;
            truncated += labelled.truncated;
            if (labelled.plan && !scalarOk) ++paretoOnly;
        }
        const double n = static_cast<double>(queries), c = std::max<double>(1, constrained);
        std::ostringstream row;
        row << argv[1] << ',' << data.galaxy.planetCount() << ',' << data.galaxy.routeCount() << ','
            << queries << ',' << dijkstra.nodes / n << ',' << astar.nodes / n << ','
            << 100.0 * (1.0 - astar.nodes / std::max(1.0, dijkstra.nodes)) << ','
            << dijkstra.ms / n << ',' << astar.ms / n << ',' << costMismatches << ','
            << constrained << ',' << scalar.found << ',' << pareto.found << ',' << paretoOnly << ','
            << pareto.nodes / c << ',' << labels / c << ',' << dominated / c << ',' << truncated << ','
            << pareto.ms / c << ',' << setupMs << '\n';
        const std::string header = "dataset,locations,routes,queries,dijkstra_nodes,astar_nodes,astar_reduction_percent,"
            "dijkstra_ms,astar_ms,cost_mismatches,constrained_queries,scalar_feasible,pareto_feasible,"
            "pareto_only,pareto_nodes,pareto_labels,pareto_dominated,pareto_truncated,pareto_ms,landmark_setup_ms\n";
        std::cout << header << row.str();
        if (argc > 4) {
            const bool exists = std::ifstream(argv[4]).good();
            std::ofstream out(argv[4], std::ios::app);
            if (!exists) out << header;
            out << row.str();
        }
        return costMismatches == 0 ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
