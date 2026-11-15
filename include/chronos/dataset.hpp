#pragma once
#include "chronos/galaxy.hpp"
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
    return data;
}
} // namespace chronos
