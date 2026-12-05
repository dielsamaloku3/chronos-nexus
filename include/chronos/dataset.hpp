#pragma once
#include "chronos/galaxy.hpp"
#include "chronos/resource_event.hpp"
#include "chronos/timed_route_event.hpp"
#include "chronos/world_event.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <unordered_set>

namespace chronos {
struct Dataset {
    Galaxy galaxy;
    std::vector<Spacecraft> ships;
    std::vector<Mission> missions;
    std::vector<ResourceEvent> events;
    std::vector<FacilityOption> facilities;
    std::vector<TimedRouteEvent> routeEvents;
    std::vector<WorldEvent> worldEvents;
};

namespace csv {
inline std::vector<std::string> fields(const std::string& line) {
    std::vector<std::string> result;
    std::string field;
    bool quoted = false;
    bool closed = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (quoted) {
            if (ch == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    field += '"';
                    ++i;
                } else { quoted = false; closed = true; }
            } else field += ch;
        } else if (ch == ',') {
            result.push_back(field);
            field.clear();
            closed = false;
        } else if (ch == '"' && field.empty() && !closed) {
            quoted = true;
        } else {
            if (closed || ch == '"') throw std::runtime_error("Invalid CSV quoting");
            field += ch;
        }
    }
    if (quoted) throw std::runtime_error("Unclosed CSV quote");
    result.push_back(field);
    return result;
}

inline double number(const std::string& text) {
    double value{};
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() ||
        !std::isfinite(value) || value < 0)
        throw std::runtime_error("Expected finite nonnegative number: " + text);
    return value;
}
inline Id integer(const std::string& text) {
    Id value{};
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size())
        throw std::runtime_error("Expected unsigned integer: " + text);
    return value;
}
inline double probability(const std::string& text) {
    const double value = number(text);
    if (value > 1) throw std::runtime_error("Probability must be between 0 and 1");
    return value;
}
inline double coordinate(const std::string& text) {
    double value{};
    auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),value);
    if(error!=std::errc{} || end!=text.data()+text.size() || !std::isfinite(value))
        throw std::runtime_error("Expected finite coordinate: " + text);
    return value;
}
inline bool flag(const std::string& text) {
    if(text=="0") return false;
    if(text=="1") return true;
    throw std::runtime_error("Expected Boolean 0 or 1: " + text);
}
inline ResourceType resource(const std::string& text) {
    const std::vector<std::string> names = {"Food", "Water", "Energy", "Fuel",
        "Medicine", "RareMinerals", "ConstructionMaterials"};
    for (std::size_t i = 0; i < names.size(); ++i)
        if (names[i] == text) return static_cast<ResourceType>(i);
    throw std::runtime_error("Unknown resource: " + text);
}

template<class Consumer>
void read(const std::filesystem::path& path, const std::string& header, Consumer consume) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Cannot open " + path.string());
    std::string line;
    std::size_t lineNumber = 1;
    std::getline(input, line);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.starts_with("\xEF\xBB\xBF")) line.erase(0, 3);
    if (line != header) throw std::runtime_error(path.string() + ": unexpected CSV header");
    const auto count = fields(header).size();
    while (std::getline(input, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        try {
            const auto row = fields(line);
            if (row.size() != count) throw std::runtime_error("Incorrect column count");
            consume(row);
        } catch (const std::exception& error) {
            throw std::runtime_error(path.string() + ":" + std::to_string(lineNumber) +
                ": " + error.what());
        }
    }
    if (input.bad()) throw std::runtime_error("Read failed: " + path.string());
}
} // namespace csv

inline Dataset loadDataset(const std::filesystem::path& directory) {
    Dataset data;
    using namespace csv;
    read(directory / "planets.csv",
        "id,name,population,strategic_importance,food,storage,production_per_day,consumption_per_day",
        [&](const auto& row) {
            Planet planet;
            planet.id = integer(row[0]);
            planet.name = row[1];
            planet.population = integer(row[2]);
            planet.strategicImportance = number(row[3]);
            ResourceStock stock{number(row[4]), number(row[5]), number(row[6]), number(row[7])};
            if (stock.stored > stock.capacity) throw std::runtime_error("Stock exceeds storage");
            planet.resources[ResourceType::Food] = stock;
            if (!data.galaxy.addPlanet(std::move(planet)))
                throw std::runtime_error("Duplicate or invalid planet");
        });
    read(directory / "routes.csv",
        "id,from,to,distance,travel_hours,fuel,risk,capacity,reliability",
        [&](const auto& row) {
            Route route;
            route.id = integer(row[0]); route.from = integer(row[1]); route.to = integer(row[2]);
            route.distance = number(row[3]); route.travelHours = number(row[4]);
            route.fuelCost = number(row[5]); route.risk = probability(row[6]);
            route.capacity = number(row[7]); route.reliability = probability(row[8]);
            if (!data.galaxy.addRoute(route))
                throw std::runtime_error("Duplicate route or unknown endpoint");
        });
    std::unordered_set<Id> shipIds;
    read(directory / "spacecraft.csv",
        "id,location,cargo_capacity,fuel_capacity,fuel,speed,available_at,reliability,operating_cost_per_hour",
        [&](const auto& row) {
            Spacecraft ship{integer(row[0]), integer(row[1]), number(row[2]), number(row[3]),
                number(row[4]), number(row[5]), number(row[6]), probability(row[7]), number(row[8])};
            if (!shipIds.insert(ship.id).second || !data.galaxy.findPlanet(ship.location) ||
                ship.fuel > ship.fuelCapacity || ship.speed <= 0)
                throw std::runtime_error("Duplicate or invalid spacecraft");
            data.ships.push_back(ship);
        });
    std::unordered_set<Id> missionIds;
    read(directory / "missions.csv",
        "id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability",
        [&](const auto& row) {
            Mission mission{integer(row[0]), integer(row[1]), integer(row[2]), resource(row[3]),
                number(row[4]), number(row[5]), number(row[6]), number(row[7]), probability(row[8])};
            if (!missionIds.insert(mission.id).second ||
                !data.galaxy.findPlanet(mission.origin) || !data.galaxy.findPlanet(mission.destination))
                throw std::runtime_error("Duplicate mission or unknown endpoint");
            data.missions.push_back(mission);
        });
    if (std::filesystem::exists(directory / "resources.csv")) {
        std::unordered_map<Id, std::unordered_set<ResourceType>> seen;
        read(directory / "resources.csv",
            "planet,resource,stored,capacity,production_per_day,consumption_per_day",
            [&](const auto& row) {
                const Id planet = integer(row[0]);
                const ResourceType type = resource(row[1]);
                if (!seen[planet].insert(type).second)
                    throw std::runtime_error("Duplicate planet/resource row");
                ResourceStock stock{number(row[2]), number(row[3]), number(row[4]), number(row[5])};
                if (!data.galaxy.setResourceStock(planet, type, stock))
                    throw std::runtime_error("Unknown planet or invalid resource stock");
            });
    }
    if (std::filesystem::exists(directory / "resource-details.csv")) {
        std::unordered_map<Id,std::unordered_set<ResourceType>> seen;
        read(directory / "resource-details.csv","planet,resource,importance",[&](const auto& row) {
            const Id id=integer(row[0]); const auto type=resource(row[1]);
            const auto* planet=data.galaxy.findPlanet(id);
            if(!seen[id].insert(type).second || !planet || !planet->resources.contains(type))
                throw std::runtime_error("Duplicate or unknown resource detail");
            auto stock=planet->resources.at(type); stock.importance=number(row[2]);
            if(!data.galaxy.setResourceStock(id,type,stock)) throw std::runtime_error("Invalid resource detail");
        });
    }
    if (std::filesystem::exists(directory / "facilities.csv")) {
        std::unordered_set<Id> facilityIds;
        read(directory / "facilities.csv",
            "id,planet,type,cost,construction_days,resource,production_gain,population_gain,energy_gain,strategic_gain",
            [&](const auto& row) {
                FacilityOption facility;
                facility.id = integer(row[0]);
                facility.planet = integer(row[1]);
                facility.type = row[2];
                facility.constructionCost = integer(row[3]);
                facility.constructionDays = integer(row[4]);
                facility.resource = resource(row[5]);
                facility.resourceImpact = number(row[6]);
                const auto population = integer(row[7]);
                if (population > 9007199254740991ULL)
                    throw std::runtime_error("Population gain exceeds exact integer range");
                facility.populationImpact = static_cast<double>(population);
                facility.energyImpact = number(row[8]);
                facility.strategicValue = number(row[9]);
                const auto* planet = data.galaxy.findPlanet(facility.planet);
                if (!facilityIds.insert(facility.id).second || !planet ||
                    (facility.resourceImpact > 0 && !planet->resources.contains(facility.resource)) ||
                    (facility.energyImpact > 0 && !planet->resources.contains(ResourceType::Energy)))
                    throw std::runtime_error("Duplicate facility or missing target resource storage");
                data.facilities.push_back(facility);
            });
    }
    if (std::filesystem::exists(directory / "location-details.csv")) {
        std::unordered_set<Id> seen;
        read(directory / "location-details.csv","id,kind,x,y,technology,defense",[&](const auto& row) {
            const Id id=integer(row[0]);
            LocationKind kind;
            if(row[1]=="planet") kind=LocationKind::Planet;
            else if(row[1]=="colony") kind=LocationKind::Colony;
            else if(row[1]=="station") kind=LocationKind::Station;
            else throw std::runtime_error("Unknown location kind");
            if(!seen.insert(id).second || !data.galaxy.setPlanetDetails(id,coordinate(row[2]),
                coordinate(row[3]),number(row[4]),number(row[5]),kind))
                throw std::runtime_error("Duplicate or unknown location detail");
        });
    }
    if (std::filesystem::exists(directory / "ship-details.csv")) {
        std::unordered_map<Id,std::size_t> index;
        for(std::size_t i=0;i<data.ships.size();++i) index.emplace(data.ships[i].id,i);
        std::unordered_set<Id> seen;
        read(directory / "ship-details.csv","id,capabilities,fleet",[&](const auto& row) {
            const Id id=integer(row[0]);
            if(!seen.insert(id).second || !index.contains(id)) throw std::runtime_error("Duplicate or unknown ship detail");
            auto& ship=data.ships[index.at(id)]; ship.capabilities=integer(row[1]); ship.fleetId=integer(row[2]);
        });
    }
    if (std::filesystem::exists(directory / "mission-details.csv")) {
        std::unordered_map<Id,std::size_t> index;
        for(std::size_t i=0;i<data.missions.size();++i) index.emplace(data.missions[i].id,i);
        std::unordered_set<Id> seen;
        read(directory / "mission-details.csv","id,required_capabilities",[&](const auto& row) {
            const Id id=integer(row[0]);
            if(!seen.insert(id).second || !index.contains(id)) throw std::runtime_error("Duplicate or unknown mission detail");
            data.missions[index.at(id)].requiredCapabilities=integer(row[1]);
        });
    }
    if (std::filesystem::exists(directory / "facility-details.csv")) {
        std::unordered_map<Id,std::size_t> index;
        for(std::size_t i=0;i<data.facilities.size();++i) index.emplace(data.facilities[i].id,i);
        std::unordered_set<Id> seen;
        read(directory / "facility-details.csv","id,technology_gain,defense_gain",[&](const auto& row) {
            const Id id=integer(row[0]);
            if(!seen.insert(id).second || !index.contains(id)) throw std::runtime_error("Duplicate or unknown facility detail");
            auto& facility=data.facilities[index.at(id)];
            facility.technologyImpact=number(row[1]); facility.defenseImpact=number(row[2]);
        });
    }
    if (std::filesystem::exists(directory / "route-details.csv")) {
        std::unordered_set<Id> seen;
        read(directory / "route-details.csv","id,wormhole,available",[&](const auto& row) {
            const Id id=integer(row[0]); const auto* existing=data.galaxy.findRoute(id);
            if(!seen.insert(id).second || !existing) throw std::runtime_error("Duplicate or unknown route detail");
            Route route=*existing; route.wormhole=flag(row[1]); route.available=flag(row[2]);
            if(!data.galaxy.updateRoute(id,route)) throw std::runtime_error("Invalid route detail");
        });
    }
    // Optional travel-time uncertainty: a route takes between
    // travel_hours * (1 - max_early_fraction) and travel_hours * (1 + max_delay_fraction).
    // The early column is optional (older files have two columns).
    if (std::filesystem::exists(directory / "route-uncertainty.csv")) {
        std::unordered_set<Id> seen;
        std::string header;
        {
            std::ifstream peek(directory / "route-uncertainty.csv");
            std::getline(peek, header);
            if (!header.empty() && header.back() == '\r') header.pop_back();
            if (header.starts_with("\xEF\xBB\xBF")) header.erase(0, 3);
        }
        const bool early = header == "id,max_delay_fraction,max_early_fraction";
        read(directory / "route-uncertainty.csv",
            early ? "id,max_delay_fraction,max_early_fraction" : "id,max_delay_fraction",
            [&](const auto& row) {
            const Id id=integer(row[0]); const auto* existing=data.galaxy.findRoute(id);
            if(!seen.insert(id).second || !existing) throw std::runtime_error("Duplicate or unknown route uncertainty");
            Route route=*existing; route.maxDelayFraction=number(row[1]);
            if(early) route.maxEarlyFraction=number(row[2]);
            if(!data.galaxy.updateRoute(id,route)) throw std::runtime_error("Invalid route uncertainty");
        });
    }

    // Validate references against their release times without revealing future objects
    // to the initial planning graph. Same-time colonies precede routes and other events.
    std::unordered_map<Id,double> colonyRelease, routeRelease;
    if (std::filesystem::exists(directory / "colony-events.csv")) {
        read(directory / "colony-events.csv",
            "time_hours,id,name,population,strategic_importance,food,storage,production_per_day,consumption_per_day",
            [&](const auto& row) {
                const double time=number(row[0]);
                Planet planet; planet.id=integer(row[1]); planet.name=row[2]; planet.population=integer(row[3]);
                planet.strategicImportance=number(row[4]); planet.kind=LocationKind::Colony;
                ResourceStock stock{number(row[5]),number(row[6]),number(row[7]),number(row[8])};
                if(stock.stored>stock.capacity || data.galaxy.findPlanet(planet.id) ||
                    !colonyRelease.emplace(planet.id,time).second)
                    throw std::runtime_error("Duplicate colony or invalid stock");
                planet.resources.emplace(ResourceType::Food,stock);
                data.worldEvents.push_back({time,ColonyEvent{std::move(planet)}});
            });
    }
    auto knownPlanet=[&](Id id,double time) {
        const auto it=colonyRelease.find(id);
        return data.galaxy.findPlanet(id) || (it!=colonyRelease.end() && it->second<=time);
    };
    auto knownResource=[&](Id id,ResourceType type,double time) {
        const auto* planet=data.galaxy.findPlanet(id);
        if(planet) return planet->resources.contains(type);
        return type==ResourceType::Food && knownPlanet(id,time);
    };
    if (std::filesystem::exists(directory / "route-additions.csv")) {
        read(directory / "route-additions.csv",
            "time_hours,id,from,to,distance,travel_hours,fuel,risk,capacity,reliability",[&](const auto& row) {
                const double time=number(row[0]);
                Route route{integer(row[1]),integer(row[2]),integer(row[3]),number(row[4]),number(row[5]),
                    number(row[6]),probability(row[7]),number(row[8]),probability(row[9])};
                if(data.galaxy.findRoute(route.id) || !routeRelease.emplace(route.id,time).second ||
                    !knownPlanet(route.from,time) || !knownPlanet(route.to,time))
                    throw std::runtime_error("Duplicate route addition or endpoint not yet available");
                data.worldEvents.push_back({time,RouteAdditionEvent{route}});
            });
    }
    if (std::filesystem::exists(directory / "ship-events.csv")) {
        read(directory / "ship-events.csv","time_hours,type,ship,until_hours",[&](const auto& row) {
            const double time=number(row[0]); ShipEvent event;
            if(row[1]=="destroy") event.change=ShipChange::Destroy;
            else if(row[1]=="fail_until") event.change=ShipChange::FailUntil;
            else if(row[1]=="restore") event.change=ShipChange::Restore;
            else throw std::runtime_error("Unknown ship event type");
            event.ship=integer(row[2]); event.until=number(row[3]);
            if(!shipIds.contains(event.ship) || (event.change==ShipChange::FailUntil && event.until<time))
                throw std::runtime_error("Unknown spacecraft or repair before failure");
            data.worldEvents.push_back({time,event});
        });
    }
    if (std::filesystem::exists(directory / "population-events.csv")) {
        read(directory / "population-events.csv","time_hours,planet,population",[&](const auto& row) {
            const double time=number(row[0]); PopulationEvent event{integer(row[1]),integer(row[2])};
            if(!knownPlanet(event.planet,time)) throw std::runtime_error("Population target not yet available");
            data.worldEvents.push_back({time,event});
        });
    }
    if (std::filesystem::exists(directory / "mission-events.csv")) {
        read(directory / "mission-events.csv",
            "time_hours,id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability,required_capabilities",
            [&](const auto& row) {
                const double time=number(row[0]);
                Mission mission{integer(row[1]),integer(row[2]),integer(row[3]),resource(row[4]),number(row[5]),
                    number(row[6]),number(row[7]),number(row[8]),probability(row[9]),integer(row[10])};
                if(!missionIds.insert(mission.id).second || !knownPlanet(mission.origin,time) ||
                    !knownPlanet(mission.destination,time) || mission.deadline<time)
                    throw std::runtime_error("Duplicate mission, unknown endpoint or deadline before release");
                data.worldEvents.push_back({time,MissionEvent{mission}});
            });
    }
    if (std::filesystem::exists(directory / "resource-availability.csv")) {
        read(directory / "resource-availability.csv","time_hours,planet,resource,available",[&](const auto& row) {
            const double time=number(row[0]); ResourceAvailabilityEvent event{integer(row[1]),resource(row[2]),flag(row[3])};
            if(!knownResource(event.planet,event.resource,time)) throw std::runtime_error("Resource target not yet available");
            data.worldEvents.push_back({time,event});
        });
    }
    if (std::filesystem::exists(directory / "events.csv")) {
        read(directory / "events.csv", "time_hours,type,planet,resource,value",
            [&](const auto& row) {
                ResourceEvent event;
                event.time = number(row[0]);
                if (row[1] == "set_production") event.type = ResourceEventType::SetProduction;
                else if (row[1] == "set_consumption") event.type = ResourceEventType::SetConsumption;
                else if (row[1] == "scale_production") event.type = ResourceEventType::ScaleProduction;
                else throw std::runtime_error("Unknown event type: " + row[1]);
                event.planet = integer(row[2]);
                event.resource = resource(row[3]);
                event.value = number(row[4]);
                if (!knownResource(event.planet,event.resource,event.time))
                    throw std::runtime_error("Event refers to unknown planet or resource stock");
                data.events.push_back(event);
            });
    }
    if (std::filesystem::exists(directory / "route-events.csv")) {
        read(directory / "route-events.csv","time_hours,type,route,value",[&](const auto& row) {
            TimedRouteEvent event;
            event.time=number(row[0]); event.change.routeId=integer(row[2]);
            event.change.newRisk=probability(row[3]);
            if(row[1]=="block") event.change.type=RouteEventType::BlockRoute;
            else if(row[1]=="restore") event.change.type=RouteEventType::RestoreRoute;
            else if(row[1]=="risk") event.change.type=RouteEventType::ChangeRouteRisk;
            else throw std::invalid_argument("Unknown route event type");
            const auto addition=routeRelease.find(event.change.routeId);
            if(!data.galaxy.findRoute(event.change.routeId) &&
                (addition==routeRelease.end() || addition->second>event.time))
                throw std::invalid_argument("Event route not yet available");
            data.routeEvents.push_back(event);
        });
    }
    return data;
}
} // namespace chronos
