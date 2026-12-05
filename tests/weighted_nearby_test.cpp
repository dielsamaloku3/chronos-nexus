// Regression checks for the stock-aware ledger and the weighted reverse
// Dijkstra nearby-ship selection in scheduleMissionsGreedy.
#include "chronos/delivery_execution.hpp"
#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>

namespace {
void check(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(std::string("Weighted nearby regression: ") + what);
}
chronos::Route makeRoute(chronos::Id id, chronos::Id from, chronos::Id to, double distance,
                         double hours) {
    chronos::Route r;
    r.id = id; r.from = from; r.to = to; r.distance = distance; r.travelHours = hours;
    r.fuelCost = distance / 2; r.risk = 0.01; r.capacity = 1000; r.reliability = 0.99;
    return r;
}
} // namespace

int main() {
    using namespace chronos;
    // 1. The reverse tree reaches every location with the same minimum cost as
    //    forward Dijkstra from that location to the target.
    {
        Galaxy g;
        std::mt19937 rng(7);
        for (Id id = 1; id <= 60; ++id) {
            Planet p; p.id = id; check(g.addPlanet(p), "add planet");
        }
        Id routeId = 1;
        for (int i = 0; i < 400; ++i) {
            const Id from = 1 + rng() % 60, to = 1 + rng() % 60;
            if (from == to) continue;
            check(g.addRoute(makeRoute(routeId++, from, to, 1 + rng() % 50, 1 + rng() % 9)), "add route");
        }
        const RouteWeights w{.distance = 0.2, .fuel = 1.0, .time = 0.5, .risk = 2.0, .unreliability = 2.0};
        for (Id target = 1; target <= 10; ++target) {
            const auto tree = g.reverseShortestTree(target, w, 1e18, nullptr,
                [](Id, const ReverseRouteTree::Node&) { return false; });
            for (Id source = 1; source <= 60; ++source) {
                const auto forward = g.shortestRoute(source, target, w);
                const auto reverse = g.planToTarget(tree, source);
                check(forward.plan.has_value() == reverse.has_value(), "reachability matches");
                if (forward.plan)
                    check(std::abs(forward.plan->weightedCost - reverse->weightedCost) < 1e-9,
                          "tree cost equals forward Dijkstra cost");
            }
        }
        // Hour pruning: nothing beyond the raw-hour bound is reported.
        bool overLimit = false;
        g.reverseShortestTree(1, w, 5.0, nullptr, [&](Id, const ReverseRouteTree::Node& node) {
            overLimit = overLimit || node.hours > 5.0; return false; });
        check(!overLimit, "hour pruning");
    }

    // Small graph for the remaining checks: 5 -> 1 -> 2 -> 3 (cheap) and 4 -> 2
    // (one hop, expensive). Cargo always moves from 2 to 3.
    auto chain = [](double originFood, double destinationFood, double destinationCapacity) {
        Galaxy g;
        for (Id id = 1; id <= 5; ++id) {
            Planet p; p.id = id; p.resources[ResourceType::Food] = {200, 1000, 0, 0};
            check(g.addPlanet(p), "add planet");
        }
        g.setResourceStock(2, ResourceType::Food, {originFood, 1000, 0, 0});
        g.setResourceStock(3, ResourceType::Food, {destinationFood, destinationCapacity, 0, 0});
        check(g.addRoute(makeRoute(1, 1, 2, 10, 2)), "route 1");
        check(g.addRoute(makeRoute(2, 2, 3, 10, 2)), "route 2");
        check(g.addRoute(makeRoute(3, 4, 2, 400, 1)), "route 3"); // one hop but expensive
        check(g.addRoute(makeRoute(4, 5, 1, 10, 2)), "route 4");
        return g;
    };
    const Spacecraft cheapShip{1, 5, 200, 1000, 1000, 1, 0, 0.99, 1};

    // 2. Source stock: two pickups of 60 from 100 units, only one fits.
    {
        const Galaxy g = chain(100, 0, 1000);
        const std::vector<Spacecraft> fleet{cheapShip, {2, 5, 200, 1000, 1000, 1, 0, 0.99, 1}};
        const std::vector<Mission> missions{{1, 2, 3, ResourceType::Food, 60, 50, 1, 1, 0},
                                            {2, 2, 3, ResourceType::Food, 60, 50, 1, 1, 0}};
        const auto blind = scheduleMissionsGreedy(g, fleet, missions, 0);
        check(blind.assignments.size() == 2, "stock-blind schedule over-commits");
        const auto aware = scheduleMissionsGreedy(g, fleet, missions, 0, {}, {}, false, true,
                                                  nullptr, 0, true);
        check(aware.assignments.size() == 1 && aware.unscheduledMissionIds.size() == 1,
              "stock-aware schedule respects source stock");
        const auto run = executeDeliveries(g, missions, aware, &fleet, {}, 100.0);
        check(run.failed == 0 && run.completed == 1, "stock-aware plan executes without failure");
    }

    // 3. Destination storage: a full depot rejects the delivery up front.
    {
        const Galaxy g = chain(100, 1000, 1000);
        const std::vector<Spacecraft> fleet{cheapShip};
        const std::vector<Mission> missions{{1, 2, 3, ResourceType::Food, 10, 50, 1, 1, 0}};
        check(scheduleMissionsGreedy(g, fleet, missions, 0).assignments.size() == 1,
              "stock-blind schedule overflows");
        check(scheduleMissionsGreedy(g, fleet, missions, 0, {}, {}, false, true, nullptr, 0, true)
                  .assignments.empty(), "stock-aware schedule avoids overflow");
    }

    // 4. Weighted nearby: BFS with K=1 takes the one-hop ship at planet 4 over
    //    an expensive route; reverse Dijkstra takes the two-hop but cheaper ship
    //    at planet 5.
    {
        const Galaxy g = chain(100, 0, 1000);
        const std::vector<Spacecraft> fleet{{7, 4, 200, 1000, 1000, 1, 0, 0.99, 1}, cheapShip};
        const std::vector<Mission> missions{{1, 2, 3, ResourceType::Food, 10, 50, 1, 1, 0}};
        const auto bfs = scheduleMissionsGreedy(g, fleet, missions, 0, {}, {}, false, true,
                                                nullptr, 1, true, false);
        const auto weighted = scheduleMissionsGreedy(g, fleet, missions, 0, {}, {}, false, true,
                                                     nullptr, 1, true, true);
        check(bfs.assignments.size() == 1 && weighted.assignments.size() == 1, "both assign");
        check(bfs.assignments[0].spacecraftId == 7, "BFS picks the fewest-hop ship");
        check(weighted.assignments[0].spacecraftId == 1, "weighted search picks the cheaper ship");
        check(weighted.assignments[0].routeCost <= bfs.assignments[0].routeCost + 1e-9,
              "weighted choice is never costlier than the BFS choice");
        // A ship that cannot reach the origin before the deadline is skipped.
        const std::vector<Mission> tight{{2, 2, 3, ResourceType::Food, 10, 2.5, 1, 1, 0}};
        check(scheduleMissionsGreedy(g, fleet, tight, 0, {}, {}, false, true, nullptr, 2, true, true)
                  .assignments.empty(), "deadline-infeasible mission stays unscheduled");
    }
    std::cout << "Weighted nearby and stock ledger tests passed\n";
}
