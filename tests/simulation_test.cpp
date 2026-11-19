#include "chronos/delivery_execution.hpp"
#include <iostream>
#include <random>
#include <stdexcept>
void check(bool ok) {
    if (!ok) throw std::runtime_error("Simulation regression");
}
int main() {
    using namespace chronos;
    Galaxy galaxy;
    std::mt19937 random(42);
    std::unordered_map<Id, ResourceStock> reference;
    for (Id id = 1; id <= 100; ++id) {
        Planet planet; planet.id = id;
        ResourceStock stock{double(random()%80),100,double(random()%80),double(random()%80)};
        planet.resources[ResourceType::Food] = stock;
        reference[id] = stock;
        check(galaxy.addPlanet(planet));
    }
    std::vector<ResourceEvent> events;
    for (std::size_t i = 0; i < 100; ++i)
        events.push_back({double(i),ResourceEventType::SetProduction,
            1 + random()%100,ResourceType::Food,double(random()%80)});
    // Independent dense reference advances every stock at every event.
    double previous = 0, unmet = 0, waste = 0;
    auto advanceAll = [&](double time) {
        for (auto& [id, stock] : reference) {
            (void)id;
            double projected = stock.stored +
                (stock.productionPerDay-stock.consumptionPerDay)*(time-previous)/24.0;
            unmet += std::max(0.0,-projected);
            waste += std::max(0.0,projected-stock.capacity);
            stock.stored = std::clamp(projected,0.0,stock.capacity);
        }
        previous = time;
    };
    for (const auto& event : events) {
        advanceAll(event.time);
        reference.at(event.planet).productionPerDay=event.value;
    }
    advanceAll(120);
    auto result=executeDeliveries(galaxy,{}, {},nullptr,events,120);
    check(result.eventsHandled==100 && result.elapsedHours==120);
    check(std::abs(result.unmetConsumption-unmet)<1e-8);
    check(std::abs(result.waste-waste)<1e-8);
    for (const auto& [id, stock] : reference)
        check(std::abs(stock.stored-result.stocks.at(id).at(ResourceType::Food).stored)<1e-8);
    check(result.stockUpdates<=200); // Dense reference used 10,100 stock visits.
    auto noMissions=executeDeliveries(galaxy,{}, {},nullptr,{},24);
    check(noMissions.elapsedHours==24 && noMissions.stockUpdates==100);
    bool rejected=false;
    try { (void)executeDeliveries(galaxy,{}, {},nullptr,events,20); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected);
    std::cout << "Simulation checks passed; lazy updates " << result.stockUpdates
              << ", dense reference visits 10100\n";
}
