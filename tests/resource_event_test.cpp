#include "chronos/delivery_execution.hpp"
#include <iostream>
#include <stdexcept>
void check(bool ok) { if (!ok) throw std::runtime_error("Resource event regression"); }
int main() {
    using namespace chronos;
    Galaxy galaxy;
    Planet p; p.id=1; p.resources[ResourceType::Food]={100,1000,100,100};
    galaxy.addPlanet(p);
    // Stable first day, production drops by 60%, stock falls by 60 next day.
    std::vector<ResourceEvent> events{
        {24,ResourceEventType::ScaleProduction,1,ResourceType::Food,0.4},
        {48,ResourceEventType::SetProduction,1,ResourceType::Food,40}};
    auto result=executeDeliveries(galaxy,{}, {}, nullptr, events);
    check(result.eventsHandled==2 && result.elapsedHours==48);
    check(result.stocks.at(1).at(ResourceType::Food).stored==40);
    check(result.unmetConsumption==0);
    events.push_back({72,ResourceEventType::SetConsumption,1,ResourceType::Food,0});
    result=executeDeliveries(galaxy,{}, {}, nullptr,events);
    check(result.unmetConsumption==20 && result.stocks.at(1).at(ResourceType::Food).stored==0);
    // Reversed file order must still execute chronologically.
    std::reverse(events.begin(),events.end());
    auto repeated=executeDeliveries(galaxy,{}, {}, nullptr,events);
    check(repeated.unmetConsumption==result.unmetConsumption);
    check(galaxy.findPlanet(1)->resources.at(ResourceType::Food).stored==100);
    events[0].planet=99;
    bool rejected=false;
    try { (void)executeDeliveries(galaxy,{}, {}, nullptr,events); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected);
    std::cout << "Resource event checks passed\n";
}
