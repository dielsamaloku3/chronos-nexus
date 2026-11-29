#pragma once
#include "chronos/model.hpp"
#include <variant>

namespace chronos {
enum class ShipChange { Destroy, FailUntil, Restore };
struct ShipEvent { Id ship{}; ShipChange change{}; double until{}; };
struct PopulationEvent { Id planet{}; std::uint64_t population{}; };
struct ColonyEvent { Planet planet; };
struct MissionEvent { Mission mission; };
struct RouteAdditionEvent { Route route; };
struct ResourceAvailabilityEvent { Id planet{}; ResourceType resource{}; bool available{}; };
using WorldChange = std::variant<ShipEvent, PopulationEvent, ColonyEvent, MissionEvent,
    RouteAdditionEvent, ResourceAvailabilityEvent>;
struct WorldEvent { double time{}; WorldChange change; };
} // namespace chronos
