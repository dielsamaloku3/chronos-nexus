#pragma once
#include "chronos/mission_scheduler.hpp"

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
    const std::vector<ScheduledMission>& capacityReservations,
    const MissionRouteProfiles& profiles = {}) {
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
    double maxCargo = 0;
    for (const auto& ship : freeShips) maxCargo = std::max(maxCargo,ship.cargoCapacity);
    std::vector<Id> donors = snapshot.planetIds();
    std::sort(donors.begin(),donors.end());
    double bestAmount = 0, bestCost = std::numeric_limits<double>::infinity();
    for (const Id donor : donors) {
        if (donor == target) continue;
        const auto& resources = snapshot.findPlanet(donor)->resources;
        const auto found = resources.find(resource);
        if (found == resources.end()) continue;
        const auto& supply = found->second;
        const double consumptionReserve = std::max(0.0,
            supply.consumptionPerDay-supply.productionPerDay)*horizonHours/24.0;
        const double available = supply.stored - reserved[donor] - consumptionReserve;
        const double amount = std::min({required,maxCargo,available});
        if (amount <= 0) continue;
        Mission proposal{newMissionId,donor,target,resource,amount,deadline,
            destination->strategicImportance,destination->strategicImportance,0};
        auto trial = scheduleMissionsGreedy(snapshot, freeShips, {proposal},now,
            profiles,capacityReservations);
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
