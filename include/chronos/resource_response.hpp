#pragma once
#include "chronos/mission_scheduler.hpp"
#include <functional>

namespace chronos {
struct CommittedDelivery {
    Mission mission;
    ScheduledMission assignment;
    bool pickedUp{};
};
struct SupplyResponse {
    std::optional<Mission> mission;
    std::optional<ScheduledMission> assignment;
    double predictedMissing{};
    std::uint64_t candidates{};
    std::uint64_t nodes{};
};

// One targeted response to the changed stock. Pending receipts are incorporated
// in time order. Ships with other commitments are supplied separately by caller.
inline SupplyResponse planResourceResponse(
    const Galaxy& snapshot, Id target, ResourceType resource, double now,
    double horizonHours, Id newMissionId, const std::vector<Spacecraft>& freeShips,
    const std::vector<CommittedDelivery>& pending,
    const std::vector<const ScheduledMission*>& capacityReservations,
    const MissionRouteProfiles& profiles = {},
    const std::function<void(Id)>& refreshStock = {}) {
    // refreshStock(planet), when given, brings that planet's stock of
    // `resource` in the snapshot up to `now` before it is read. Only the
    // target and the visited donors are read, so callers need not refresh
    // every planet per event.
    if (refreshStock) refreshStock(target);
    SupplyResponse response;
    const auto* destination = snapshot.findPlanet(target);
    if (!destination || !destination->resources.contains(resource) ||
        !std::isfinite(now) || now < 0 || !std::isfinite(horizonHours) || horizonHours <= 0)
        throw std::invalid_argument("Invalid resource response request");
    const auto& stock = destination->resources.at(resource);
    const double net = stock.productionPerDay - stock.consumptionPerDay;
    std::vector<std::pair<double,double>> receipts;
    std::unordered_map<Id,double> reserved;
    for (const auto& commitment : pending) {
        const auto& mission = commitment.mission;
        if (mission.cargoType != resource) continue;
        if (!commitment.pickedUp) reserved[mission.origin] += mission.cargoAmount;
        if (mission.destination == target && commitment.assignment.arrival >= now &&
            commitment.assignment.arrival <= now + horizonHours)
            receipts.emplace_back(commitment.assignment.arrival, mission.cargoAmount);
    }
    std::sort(receipts.begin(), receipts.end());
    double projected = stock.stored - reserved[target];
    double minimum = projected;
    double time = now;
    double deadline = projected < 0 ? now : now + horizonHours;
    auto advance = [&](double next) {
        if (net < 0 && projected >= 0 && projected + net*(next-time)/24.0 < 0)
            deadline = std::min(deadline, time + projected / -net * 24.0);
        projected += net * (next-time)/24.0;
        minimum = std::min(minimum, projected);
        time = next;
    };
    for (const auto& [arrival, amount] : receipts) {
        advance(arrival);
        projected = std::min(stock.capacity, projected + amount);
    }
    advance(now + horizonHours);
    response.predictedMissing = std::max(0.0, -minimum);
    const double required = std::min(response.predictedMissing,
        std::max(0.0, stock.capacity-stock.stored));
    if (required <= 0 || freeShips.empty()) return response;
    double maxCargo = 0, maxSpeed = 0;
    for (const auto& ship : freeShips) {
        maxCargo = std::max(maxCargo,ship.cargoCapacity);
        if (std::isfinite(ship.speed)) maxSpeed = std::max(maxSpeed, ship.speed);
    }
    auto offer = [&](Id donor) {
        if (refreshStock) refreshStock(donor);
        const auto& resources = snapshot.findPlanet(donor)->resources;
        const auto found = resources.find(resource);
        if (found == resources.end()) return 0.0;
        const auto& supply = found->second;
        const double consumptionReserve = std::max(0.0,
            supply.consumptionPerDay-supply.productionPerDay)*horizonHours/24.0;
        const double available = supply.stored - reserved[donor] - consumptionReserve;
        return std::min({required,maxCargo,available});
    };
    // Bounded donor and ship candidates: the kDonors donors with a positive
    // offer that are cheapest to ship from (reverse Dijkstra from the target,
    // pruned by the deadline at the fastest free ship's speed), each tried
    // with the kShips cheapest usable free ships. Checking every location with
    // every free ship cost O(V*S) shortest-path searches per event, which
    // dominated run time on large inputs. The best of the bounded set is not
    // guaranteed to be the global best response.
    constexpr std::size_t kDonors = 16, kShips = 8;
    std::vector<Id> donors;
    snapshot.reverseShortestTree(target, profiles.standard,
        std::max(0.0, (deadline - now) * maxSpeed), nullptr,
        [&](Id donor, const ReverseRouteTree::Node&) {
            if (donor != target && offer(donor) > 0) donors.push_back(donor);
            return donors.size() >= kDonors;
        });
    double bestAmount = 0, bestCost = std::numeric_limits<double>::infinity();
    // Reserve the committed cargo once; every donor trial reuses the map.
    std::unordered_map<Id, double> capacity;
    if (!donors.empty())
        for (const auto* assignment : capacityReservations)
            detail::reserveRouteCapacity(snapshot, capacity, assignment->cargoRouteIds,
                                         assignment->cargoAmount);
    for (const Id donor : donors) {
        const double amount = offer(donor);
        Mission proposal{newMissionId,donor,target,resource,amount,deadline,
            destination->strategicImportance,destination->strategicImportance,0};
        auto trial = scheduleMissionsGreedy(snapshot, freeShips, {proposal},now,
            profiles,{},false,true,nullptr,kShips,false,true,&capacity);
        response.candidates += trial.candidateAssignmentsChecked;
        response.nodes += trial.routeNodesExplored;
        if (trial.assignments.empty()) continue;
        const auto& assignment = trial.assignments.front();
        if (amount > bestAmount || (amount == bestAmount && assignment.routeCost < bestCost)) {
            bestAmount = amount;
            bestCost = assignment.routeCost;
            response.mission = proposal;
            response.assignment = assignment;
        }
    }
    return response;
}
} // namespace chronos
