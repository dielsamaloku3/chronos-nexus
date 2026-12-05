#pragma once

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace chronos {

using Id = std::uint64_t;
using ResourceAmount = double;
using TimePoint = double; // Simulation hours from epoch.

enum class ResourceType : std::uint8_t {
    Food, Water, Energy, Fuel, Medicine, RareMinerals, ConstructionMaterials
};

enum class LocationKind : std::uint8_t { Planet, Colony, Station };

struct ResourceStock {
    ResourceAmount stored{};
    ResourceAmount capacity{};
    ResourceAmount productionPerDay{};
    ResourceAmount consumptionPerDay{};
    double importance{1.0};
};

struct Planet {
    Id id{};
    std::string name;
    double x{};
    double y{};
    std::uint64_t population{};
    std::unordered_map<ResourceType, ResourceStock> resources;
    double technology{};
    double defense{};
    double strategicImportance{};
    LocationKind kind{LocationKind::Planet};
};

struct Route {
    Id id{};
    Id from{};
    Id to{};
    double distance{};
    double travelHours{};
    double fuelCost{};
    double risk{};          // [0, 1]
    double capacity{};
    double reliability{1.0}; // [0, 1]
    bool available{true};
    std::uint64_t version{};
    bool wormhole{};
    // Travel time may run up to travelHours * (1 + maxDelayFraction); 0 means
    // deterministic. Read from the optional route-uncertainty.csv.
    double maxDelayFraction{};
    // Fastest realisation: travelHours * (1 - maxEarlyFraction), in [0, 0.9].
    // travelHours is the nominal (planned) time between the two bounds.
    double maxEarlyFraction{};
};

struct Spacecraft {
    Id id{};
    Id location{};
    double cargoCapacity{};
    double fuelCapacity{};
    double fuel{};
    double speed{}; // Positive multiplier of baseline route speed; 2 halves travel time.
    TimePoint availableAt{};
    double reliability{1.0};
    double operatingCostPerHour{};
    std::uint64_t capabilities{}; // Bit mask; all requested bits must be present.
    Id fleetId{};
    bool destroyed{};
};

struct Mission {
    Id id{};
    Id origin{};
    Id destination{};
    ResourceType cargoType{ResourceType::Food};
    double cargoAmount{};
    TimePoint deadline{};
    double priority{};
    double importance{};
    double requiredReliability{};
    std::uint64_t requiredCapabilities{};
};

struct FacilityOption {
    Id id{};
    Id planet{};
    std::string type;
    std::uint64_t constructionCost{};
    std::uint64_t constructionDays{};
    double resourceImpact{};
    double populationImpact{};
    double energyImpact{};
    double strategicValue{};
    ResourceType resource{ResourceType::Food}; // Production gained per day.
    double technologyImpact{};
    double defenseImpact{};
};

struct RouteWeights {
    double distance{0.0};
    double fuel{0.0};
    double time{1.0};
    double risk{0.0};
    double unreliability{0.0};
};

struct RoutePlan {
    std::vector<Id> routeIds;
    double distance{};
    double travelHours{};
    double fuel{};
    double risk{};
    double reliability{1.0};
    double delayHours{}; // Sum of travelHours * maxDelayFraction: worst extra delay.
    double weightedCost{std::numeric_limits<double>::infinity()};
    std::uint64_t nodesExplored{};
};

struct Metrics {
    double civilizationScore{};
    double populationSurvivalRate{};
    double deliveredResources{};
    double resourceShortages{};
    double resourceWaste{};
    std::uint64_t completedMissions{};
    std::uint64_t failedMissions{};
    double distanceTravelled{};
    double fuelConsumed{};
    double transportationCost{};
    double accumulatedRisk{};
    std::uint64_t graphNodesExplored{};
    std::uint64_t candidatesEvaluated{};
    std::uint64_t statesExplored{};
    double searchSpaceReductionPercent{};
    std::uint64_t eventsHandled{};
    double averageReplanningMilliseconds{};
    double executionMilliseconds{};
    std::uint64_t peakMemoryBytes{};
};

} // namespace chronos
