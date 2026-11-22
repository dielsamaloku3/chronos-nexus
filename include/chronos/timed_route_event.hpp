#pragma once
#include "chronos/event_replanning.hpp"
namespace chronos {
struct TimedRouteEvent { double time{}; RouteEvent change; };
}
