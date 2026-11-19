#pragma once
#include "chronos/model.hpp"

namespace chronos {
enum class ResourceEventType { SetProduction, SetConsumption, ScaleProduction };
struct ResourceEvent {
    TimePoint time{};
    ResourceEventType type{};
    Id planet{};
    ResourceType resource{ResourceType::Food};
    double value{};
};
} // namespace chronos
