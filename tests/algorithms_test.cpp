// Checks for the route-search and allocation additions: A* (Euclidean and
// landmark bounds) returns Dijkstra's optimum, the Pareto constrained search
// matches brute force, robust deadlines use route delay ranges, min-cost-flow
// forecast allocation splits supply across donors, and annealing never
// returns a plan worse than its greedy baseline.
#include "chronos/hybrid_planner.hpp"
#include "chronos/shortage_missions.hpp"

#include <cmath>
#include <functional>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>

namespace {
using namespace chronos;
void check(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error("Algorithm regression: " + what);
}
Route makeRoute(Id id, Id from, Id to, double distance, double hours, double reliability = 0.99) {
    Route r;
    r.id = id; r.from = from; r.to = to; r.distance = distance; r.travelHours = hours;
    r.fuelCost = distance / 2; r.risk = 0.01; r.capacity = 1000; r.reliability = reliability;
    return r;
}
// Random geometric graph: points in a square, edges to near points with
// length-based attributes, plus a few long "wormholes" that are cheap.
Galaxy randomGalaxy(std::uint32_t seed, Id locations, int edges) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> coordinate(0, 1000), unit(0, 1);
    Galaxy g;
    for (Id id = 1; id <= locations; ++id) {
        Planet p; p.id = id; p.x = coordinate(rng); p.y = coordinate(rng);
        check(g.addPlanet(p), "add planet");
    }
    Id routeId = 1;
    for (int i = 0; i < edges; ++i) {
        const Id from = 1 + rng() % locations, to = 1 + rng() % locations;
        if (from == to) continue;
        const auto* a = g.findPlanet(from); const auto* b = g.findPlanet(to);
        const double length = std::hypot(a->x - b->x, a->y - b->y);
        const bool wormhole = i % 50 == 0;
        Route r = makeRoute(routeId++, from, to, wormhole ? 1 : length * (1 + unit(rng)),
                            wormhole ? 1 : length / 20 * (1 + unit(rng)), 0.9 + 0.1 * unit(rng));
        r.maxDelayFraction = unit(rng);
        check(g.addRoute(r), "add route");
    }
    return g;
}
} // namespace

int main() {
    const RouteWeights w{.distance = 0.2, .fuel = 1.0, .time = 0.5, .risk = 2.0, .unreliability = 2.0};

    // 0. Edge-cost tables (built after repeated use of one weight vector) give
    //    the same paths as reading the routes, and follow blocks, restores,
    //    route updates and new routes.
    {
        auto tabled = randomGalaxy(21, 120, 700);
        auto reference = [&](const Galaxy& g, Id from, Id to) {
            const auto found = g.shortestRoute(from, to, w);
            return found.plan ? found.plan->weightedCost : -1.0;
        };
        for (int warm = 0; warm < 20; ++warm) (void)tabled.shortestRoute(1, 2 + warm, w);
        std::mt19937 rng(5);
        for (int round = 0; round < 30; ++round) {
            const Id from = 1 + rng() % 120, to = 1 + rng() % 120;
            auto fresh = tabled; // A copy keeps the table; compare with a table-free rebuild.
            Galaxy rebuilt;
            for (Id id = 1; id <= 120; ++id) check(rebuilt.addPlanet(*tabled.findPlanet(id)), "planet");
            for (Id id = 1; id <= 1000; ++id) if (const auto* r = tabled.findRoute(id)) check(rebuilt.addRoute(*r), "route");
            check(std::abs(reference(fresh, from, to) - reference(rebuilt, from, to)) < 1e-9, "edge-cost table path cost");
            // Change the network: block or restore a route, make one dearer, add one.
            const Id routeId = 1 + rng() % 600;
            if (const auto* r = tabled.findRoute(routeId)) {
                if (round % 3 == 0) check(tabled.setRouteAvailability(routeId, !r->available), "toggle");
                else if (round % 3 == 1) { Route dearer = *r; dearer.distance *= 3; check(tabled.updateRoute(routeId, dearer), "update"); }
                else check(tabled.addRoute(makeRoute(900 + round, from, to, 1, 1)), "new route");
            }
        }
    }
    // 1. A* with either bound returns exactly Dijkstra's cost, and settles no
    //    more locations; landmark tables are rebuilt after a route gets cheaper.
    {
        auto g = randomGalaxy(11, 150, 900);
        for (int round = 0; round < 2; ++round) {
            std::uint64_t plainNodes = 0, landmarkNodes = 0;
            for (Id s = 1; s <= 150; s += 7)
                for (Id t = 2; t <= 150; t += 11) {
                    auto options = g.planningOptions();
                    options.routeSearch = RouteSearch::Dijkstra; g.setPlanningOptions(options);
                    const auto plain = g.shortestRoute(s, t, w);
                    for (const auto mode : {RouteSearch::AStar, RouteSearch::Landmarks}) {
                        options.routeSearch = mode; g.setPlanningOptions(options);
                        const auto guided = g.shortestRoute(s, t, w);
                        check(plain.plan.has_value() == guided.plan.has_value(), "A* reachability");
                        if (plain.plan)
                            check(std::abs(plain.plan->weightedCost - guided.plan->weightedCost) < 1e-9,
                                  "A* cost equals Dijkstra cost");
                        if (mode == RouteSearch::Landmarks) landmarkNodes += guided.nodesExplored;
                    }
                    plainNodes += plain.nodesExplored;
                }
            check(landmarkNodes < plainNodes, "landmarks reduce settled locations");
            check(g.landmarkTables() > 0, "landmark tables built");
            // Make one route much cheaper: cached bounds would overestimate.
            const Id changed = 3 + static_cast<Id>(round) * 10;
            Route cheaper = *g.findRoute(changed);
            cheaper.distance = 0; cheaper.fuelCost = 0; cheaper.travelHours = 0; cheaper.risk = 0;
            check(g.updateRoute(changed, cheaper), "update route");
            check(g.landmarkTables() == 0, "landmark tables dropped after a cheaper route");
        }
    }

    // 2. Pareto constrained search equals brute force over simple paths.
    {
        auto g = randomGalaxy(5, 12, 45);
        auto options = g.planningOptions();
        options.paretoLabels = 1000; options.robustness = 0.5;
        g.setPlanningOptions(options);
        std::size_t compared = 0, constrainedOnly = 0;
        for (Id s = 1; s <= 12; ++s)
            for (Id t = 1; t <= 12; ++t) {
                if (s == t) continue;
                const auto plain = g.shortestRoute(s, t, w);
                if (!plain.plan) continue;
                const double limit = 0.9 * (plain.plan->travelHours + 0.5 * plain.plan->delayHours);
                const double floor = 0.8;
                double best = std::numeric_limits<double>::infinity();
                std::vector<bool> visited(13);
                std::function<void(Id, double, double, double)> walk = [&](Id at, double cost, double hours, double rel) {
                    if (hours > limit + 1e-12 || rel < floor) return;
                    if (at == t) { best = std::min(best, cost); return; }
                    visited[at] = true;
                    for (const Id r : g.outgoingRoutes(at)) {
                        const Route& route = *g.findRoute(r);
                        if (visited[route.to]) continue;
                        walk(route.to, cost + w.distance * route.distance + w.fuel * route.fuelCost +
                             w.time * route.travelHours + w.risk * route.risk + w.unreliability * (1 - route.reliability),
                             hours + route.travelHours * (1 + 0.5 * route.maxDelayFraction), rel * route.reliability);
                    }
                    visited[at] = false;
                };
                walk(s, 0, 0, 1);
                const auto found = g.constrainedRoute(s, t, w, limit, floor);
                check(!found.truncated, "no truncation with a large cap");
                check(found.plan.has_value() == std::isfinite(best), "Pareto feasibility equals brute force");
                if (found.plan) {
                    check(std::abs(found.plan->weightedCost - best) < 1e-9, "Pareto cost equals brute force");
                    check(found.plan->travelHours + 0.5 * found.plan->delayHours <= limit + 1e-9 &&
                          found.plan->reliability >= floor, "Pareto path meets the limits");
                    ++constrainedOnly;
                }
                ++compared;
            }
        check(compared > 20 && constrainedOnly > 0, "Pareto cases exercised");
    }

    // 3. Robust deadlines: route 1->2 takes 10 h, up to 20 h. A deadline of 15 h
    //    is met in expectation but not in the worst case.
    {
        Galaxy g;
        for (Id id = 1; id <= 2; ++id) {
            Planet p; p.id = id; p.resources[ResourceType::Food] = {100, 1000, 0, 0};
            check(g.addPlanet(p), "add planet");
        }
        Route r = makeRoute(1, 1, 2, 10, 10); r.maxDelayFraction = 1.0;
        check(g.addRoute(r), "add route");
        const std::vector<Spacecraft> fleet{{1, 1, 200, 1000, 1000, 1, 0, 0.99, 1}};
        const std::vector<Mission> missions{{1, 1, 2, ResourceType::Food, 10, 15, 1, 1, 0}};
        auto options = g.planningOptions();
        options.robustness = 0.0; g.setPlanningOptions(options);
        check(scheduleMissionsGreedy(g, fleet, missions, 0, {}, {}, false, true, nullptr, 1, true, true)
                  .assignments.size() == 1, "expected-time planning accepts");
        options.robustness = 1.0; g.setPlanningOptions(options);
        check(scheduleMissionsGreedy(g, fleet, missions, 0, {}, {}, false, true, nullptr, 1, true, true)
                  .assignments.empty(), "worst-case planning rejects");
    }

    // 4. Min-cost-flow forecast allocation splits one shortage across two
    //    donors (60 + 40) where the greedy rule takes one donor (60).
    {
        Galaxy g;
        for (Id id = 1; id <= 3; ++id) {
            Planet p; p.id = id; p.strategicImportance = 1;
            p.resources[ResourceType::Food] = id == 1 ? ResourceStock{10, 1000, 0, 110}
                                                      : ResourceStock{60, 1000, 0, 0};
            check(g.addPlanet(p), "add planet");
        }
        check(g.addRoute(makeRoute(1, 2, 1, 5, 1)), "route 2->1");
        check(g.addRoute(makeRoute(2, 3, 1, 5, 1)), "route 3->1");
        const std::vector<Spacecraft> fleet{{1, 2, 200, 1000, 1000, 1, 0, 0.99, 1}};
        const auto forecasts = forecastResources(g, 1.0);
        std::vector<Mission> greedy, flow;
        appendShortageMissions(g, forecasts, fleet, 0, greedy);
        const auto stats = appendShortageMissionsFlow(g, forecasts, fleet, 0, 1.0, flow);
        double greedyUnits = 0, flowUnits = 0;
        for (const auto& m : greedy) greedyUnits += m.cargoAmount;
        for (const auto& m : flow) flowUnits += m.cargoAmount;
        check(std::abs(greedyUnits - 60) < 1e-9, "greedy uses one donor");
        check(std::abs(flowUnits - 100) < 1e-9 && flow.size() == 2, "flow splits across donors");
        check(std::abs(stats.planned - 100) < 1e-9 && std::abs(stats.requested - 100) < 1e-9, "flow stats");
    }

    // 5. Annealing: the returned plan is never worse than the greedy baseline,
    //    the incumbent curve is nondecreasing, and a seed reproduces the run.
    {
        auto g = randomGalaxy(3, 40, 300);
        for (Id id = 1; id <= 40; ++id)
            check(g.setResourceStock(id, ResourceType::Food, {200, 1000, 5, 20}), "stock");
        std::vector<Spacecraft> fleet;
        for (Id id = 1; id <= 6; ++id) fleet.push_back({id, id * 5, 100, 5000, 5000, 1, 0, 0.99, 1});
        std::vector<Mission> missions;
        std::mt19937 rng(9);
        for (Id id = 1; id <= 30; ++id) {
            const Id origin = 1 + rng() % 40, destination = 1 + (origin + rng() % 39) % 40;
            missions.push_back({id, origin, destination, ResourceType::Food,
                                double(10 + rng() % 60), double(40 + rng() % 150), double(rng() % 10), double(rng() % 10), 0});
        }
        HybridOptions options; options.evaluations = 30; options.milliseconds = 60000;
        options.annealing = true; options.initialTemperature = 5.0; options.finalTemperature = 0.05;
        const auto first = planHybrid(g, fleet, missions, 240, options);
        const auto second = planHybrid(g, fleet, missions, 240, options);
        check(first.bestScore >= first.baselineScore, "annealing never below baseline");
        for (std::size_t i = 1; i < first.convergence.size(); ++i)
            check(first.convergence[i] >= first.convergence[i - 1], "incumbent nondecreasing");
        check(first.bestScore == second.bestScore && first.evaluations == second.evaluations,
              "seeded annealing is reproducible");
        check(first.worseAccepted > 0, "a hot walk accepts some worse orders");
        // Genetic algorithm: same budget, never below the greedy baseline,
        // nondecreasing incumbent, reproducible, and the population breeds.
        HybridOptions genetic; genetic.evaluations = 40; genetic.milliseconds = 60000; genetic.genetic = true;
        const auto ga = planHybrid(g, fleet, missions, 240, genetic);
        const auto gaAgain = planHybrid(g, fleet, missions, 240, genetic);
        check(ga.bestScore >= ga.baselineScore, "genetic never below baseline");
        check(ga.evaluations <= genetic.evaluations && ga.evaluations > 4, "genetic respects the evaluation budget");
        for (std::size_t i = 1; i < ga.convergence.size(); ++i)
            check(ga.convergence[i] >= ga.convergence[i - 1], "genetic incumbent nondecreasing");
        check(ga.bestScore == gaAgain.bestScore && ga.evaluations == gaAgain.evaluations &&
              ga.generations == gaAgain.generations, "seeded genetic algorithm is reproducible");
        check(ga.generations > 0 && ga.worseAccepted == 0, "genetic breeds children and never walks");
        // A single mission has one order: only the baseline is evaluated.
        const auto single = planHybrid(g, fleet, {missions.front()}, 240, genetic);
        check(single.evaluations == 1, "genetic on one mission evaluates once");
    }
    std::cout << "Algorithm checks passed: A* and landmarks, Pareto, robust deadlines, flow forecast, annealing, genetic algorithm\n";
}
