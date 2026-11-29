#include "chronos/dataset.hpp"
#include "chronos/mission_scheduler.hpp"
#include <chrono>
#include <iostream>

namespace {
void check(bool condition,const char* message) { if(!condition) throw std::runtime_error(message); }
struct Fixture {
    std::filesystem::path path=std::filesystem::temp_directory_path()/
        ("chronos-metadata-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Fixture() {
        std::filesystem::create_directories(path);
        write("planets.csv","id,name,population,strategic_importance,food,storage,production_per_day,consumption_per_day\n1,Earth,100,1,100,200,10,10\n2,Mars,20,2,0,100,0,0\n");
        write("routes.csv","id,from,to,distance,travel_hours,fuel,risk,capacity,reliability\n1,1,2,10,2,1,0,100,1\n");
        write("spacecraft.csv","id,location,cargo_capacity,fuel_capacity,fuel,speed,available_at,reliability,operating_cost_per_hour\n1,1,20,100,100,1,0,1,0\n2,1,20,100,100,1,0,1,0\n");
        write("missions.csv","id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability\n1,1,2,Food,10,24,1,1,0\n");
    }
    ~Fixture() { std::error_code ignored; std::filesystem::remove_all(path,ignored); }
    void write(const char* name,const char* content) {
        std::ofstream out(path/name); out<<content; out.close();
        if(!out) throw std::runtime_error("Cannot write test fixture");
    }
    void expectRejected(const char* message) {
        bool rejected=false;
        try { (void)chronos::loadDataset(path); } catch(const std::exception&) {rejected=true;}
        check(rejected,message);
    }
};
}
int main() {
    using namespace chronos;
    Fixture f;
    f.write("location-details.csv","id,kind,x,y,technology,defense\n1,station,-2.5,7,4,6\n2,colony,4,-8,0,1\n");
    f.write("ship-details.csv","id,capabilities,fleet\n1,1,7\n2,7,8\n");
    f.write("mission-details.csv","id,required_capabilities\n1,3\n");
    f.write("route-details.csv","id,wormhole,available\n1,1,1\n");
    f.write("resource-details.csv","planet,resource,importance\n2,Food,5\n");
    f.write("facilities.csv","id,planet,type,cost,construction_days,resource,production_gain,population_gain,energy_gain,strategic_gain\n1,1,Lab,2,1,Food,0,0,0,1\n");
    f.write("facility-details.csv","id,technology_gain,defense_gain\n1,5,3\n");
    auto data=loadDataset(f.path);
    check(data.galaxy.findPlanet(1)->kind==LocationKind::Station,"Station kind lost");
    check(data.galaxy.findPlanet(2)->kind==LocationKind::Colony,"Colony kind lost");
    check(data.galaxy.findPlanet(1)->x==-2.5 && data.galaxy.findPlanet(1)->technology==4,"Location metadata lost");
    check(data.galaxy.findPlanet(2)->resources.at(ResourceType::Food).importance==5,"Resource importance lost");
    check(data.galaxy.findRoute(1)->wormhole,"Wormhole detail lost");
    check(data.ships[1].fleetId==8 && data.facilities[0].technologyImpact==5 && data.facilities[0].defenseImpact==3,"Ship or facility detail lost");
    auto schedule=scheduleMissionsGreedy(data.galaxy,data.ships,data.missions,0);
    check(schedule.assignments.size()==1 && schedule.assignments[0].spacecraftId==2,"Must require all capability bits");
    data.ships[1].destroyed=true;
    check(scheduleMissionsGreedy(data.galaxy,data.ships,data.missions,0).assignments.empty(),"Destroyed ship scheduled");
    f.write("colony-events.csv","time_hours,id,name,population,strategic_importance,food,storage,production_per_day,consumption_per_day\n5,3,New colony,10,1,0,100,0,1\n");
    f.write("route-additions.csv","time_hours,id,from,to,distance,travel_hours,fuel,risk,capacity,reliability\n5,2,2,3,2,1,1,0,100,1\n");
    f.write("population-events.csv","time_hours,planet,population\n6,3,20\n");
    f.write("mission-events.csv","time_hours,id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability,required_capabilities\n5,2,1,3,Food,10,24,10,5,0,3\n");
    f.write("ship-events.csv","time_hours,type,ship,until_hours\n10,fail_until,1,12\n12,restore,1,0\n");
    f.write("resource-availability.csv","time_hours,planet,resource,available\n7,3,Food,0\n8,3,Food,1\n");
    f.write("events.csv","time_hours,type,planet,resource,value\n5,set_production,3,Food,10\n");
    f.write("route-events.csv","time_hours,type,route,value\n5,risk,2,0.5\n");
    data=loadDataset(f.path);
    check(data.worldEvents.size()==8,"World event count mismatch");
    check(data.galaxy.planetCount()==2 && data.galaxy.routeCount()==1,"Future objects leaked into initial graph");
    check(data.events.size()==1 && data.routeEvents.size()==1,"Future object events missing");
    f.write("population-events.csv","time_hours,planet,population\n4,3,20\n");
    f.expectRejected("Population changed before colony release");
    f.write("population-events.csv","time_hours,planet,population\n6,3,20\n");
    f.write("route-events.csv","time_hours,type,route,value\n4,risk,2,0.5\n");
    f.expectRejected("Route changed before addition");
    f.write("route-events.csv","time_hours,type,route,value\n5,risk,2,0.5\n");
    f.write("events.csv","time_hours,type,planet,resource,value\n4,set_production,3,Food,10\n");
    f.expectRejected("Resource changed before colony release");
    f.write("events.csv","time_hours,type,planet,resource,value\n5,set_production,3,Food,10\n");
    f.write("mission-events.csv","time_hours,id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability,required_capabilities\n5,1,1,3,Food,10,24,10,5,0,3\n");
    f.expectRejected("Released mission duplicated initial ID");
    std::filesystem::remove(f.path/"mission-events.csv");
    f.write("location-details.csv","id,kind,x,y,technology,defense\n1,planet,nan,0,0,0\n");
    f.expectRejected("NaN coordinate accepted");
    f.write("location-details.csv","id,kind,x,y,technology,defense\n1,planet,0,0,0,0\n1,station,1,1,0,0\n");
    f.expectRejected("Duplicate metadata accepted");
    std::filesystem::remove(f.path/"location-details.csv");
    f.write("resource-details.csv","planet,resource,importance\n2,Water,5\n");
    f.expectRejected("Importance on unknown resource accepted");
    std::cout<<"Metadata and event dataset checks passed\n";
}
