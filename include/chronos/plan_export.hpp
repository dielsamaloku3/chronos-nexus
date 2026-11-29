#pragma once
#include "chronos/civilization_score.hpp"
#include "chronos/optimization.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
namespace chronos {
inline std::string csvText(const std::string& value) {
    std::string result="\"";
    for(char ch:value) {if(ch=='"') result+='"'; result+=ch;}
    return result+'"';
}
inline void exportCivilizationPlan(const std::filesystem::path& directory,
    const std::vector<Mission>& missions,const MissionSchedule& initial,
    const DeliveryResults& result,const std::vector<FacilityOption>& facilities,
    const CivilizationScore& score,const std::vector<double>& convergence,
    const std::vector<ResourceForecast>& forecasts = {}) {
    std::filesystem::create_directories(directory);
    auto open=[&](const char* name) {std::ofstream f(directory/name); if(!f) throw std::runtime_error("Cannot export plan"); f<<std::setprecision(17); return f;};
    auto flush=[](auto& f) {f.flush(); if(!f) throw std::runtime_error("Plan export failed");};
    std::map<Id,ScheduledMission> assignments;
    for(const auto& a:initial.assignments) assignments[a.missionId]=a;
    for(const auto& a:result.responseAssignments) assignments[a.missionId]=a;
    for(const auto& a:result.repairedAssignments) assignments[a.missionId]=a;
    std::unordered_set<Id> completed(result.completedMissionIds.begin(),result.completedMissionIds.end());
    auto out=open("missions.csv");
    out<<"mission,origin,destination,resource,amount,ship,departure,arrival,status,route_ids,reason\n";
    for(const auto& m:missions) {
        const auto a=assignments.find(m.id); const auto failure=result.failureReasons.find(m.id);
        const auto status=completed.contains(m.id)?"completed":failure!=result.failureReasons.end()?"failed":"unscheduled";
        std::string routes;
        if(a!=assignments.end()) for(auto id:a->second.routeIds) {if(!routes.empty()) routes+=';';routes+=std::to_string(id);}
        out<<m.id<<','<<m.origin<<','<<m.destination<<','<<static_cast<int>(m.cargoType)<<','<<m.cargoAmount<<',';
        if(a!=assignments.end()) out<<a->second.spacecraftId<<','<<a->second.departure<<','<<a->second.arrival;
        else out<<",,";
        out<<','<<status<<','<<csvText(routes)<<','<<csvText(failure==result.failureReasons.end()?"":failure->second)<<'\n';
    }
    flush(out);
    auto stocks=open("resources.csv"); stocks<<"planet,resource,stored,capacity,production_per_day,consumption_per_day,days_until_shortage\n";
    auto population=open("population.csv"); population<<"planet,expected_survivors,integer_population,technology,defense\n";
    std::vector<Id> ids; for(const auto& [id,data]:result.stocks){(void)data;ids.push_back(id);} std::sort(ids.begin(),ids.end());
    for(auto id:ids) {
        population<<id<<','<<result.populationExpected.at(id)<<','<<result.population.at(id)<<','<<result.technology.at(id)<<','<<result.defense.at(id)<<'\n';
        for(int r=0;r<7;++r) {
            const auto it=result.stocks.at(id).find(static_cast<ResourceType>(r)); if(it==result.stocks.at(id).end()) continue;
            const auto& s=it->second;
            stocks<<id<<','<<r<<','<<s.stored<<','<<s.capacity<<','<<s.productionPerDay<<','<<s.consumptionPerDay<<',';
            if(s.consumptionPerDay>s.productionPerDay) stocks<<s.stored/(s.consumptionPerDay-s.productionPerDay); else stocks<<"inf";
            stocks<<'\n';
        }
    }
    flush(stocks); flush(population);
    auto buildings=open("construction.csv"); buildings<<"facility,planet,type,cost,completion_hours,completed\n";
    std::unordered_set<Id> finished(result.completedFacilities.begin(),result.completedFacilities.end());
    for(const auto& f:facilities) buildings<<f.id<<','<<f.planet<<','<<csvText(f.type)<<','<<f.constructionCost<<','<<f.constructionDays*24.0<<','<<finished.contains(f.id)<<'\n';
    flush(buildings);
    auto fleet=open("spacecraft.csv");
    fleet<<"ship,planet,fuel,available_at,destroyed,capabilities,fleet\n";
    std::vector<Id> shipIds; for(const auto& [id,ship]:result.spacecraft){(void)ship;shipIds.push_back(id);} std::sort(shipIds.begin(),shipIds.end());
    for(auto id:shipIds) {
        const auto& ship=result.spacecraft.at(id);
        fleet<<id<<','<<ship.location<<','<<ship.fuel<<','<<ship.availableAt<<','<<ship.destroyed<<','<<ship.capabilities<<','<<ship.fleetId<<'\n';
    }
    flush(fleet);
    auto prediction=open("forecasts.csv"); prediction<<"planet,resource,projected_stock,days_until_shortage\n";
    for(const auto& f:forecasts) prediction<<f.planet<<','<<static_cast<int>(f.resource)<<','<<f.projectedStock<<','<<f.daysUntilShortage<<'\n';
    flush(prediction);
    auto repairs=open("replanning.csv"); repairs<<"kind,mission,ship,departure,arrival,route_ids\n";
    auto writeRepair=[&](const char* kind,const auto& assignments) {
        for(const auto& a:assignments) {
            std::string routes;
            for(auto id:a.routeIds) {if(!routes.empty()) routes+=';';routes+=std::to_string(id);}
            repairs<<kind<<','<<a.missionId<<','<<a.spacecraftId<<','<<a.departure<<','<<a.arrival<<','<<csvText(routes)<<'\n';
        }
    };
    writeRepair("resource_response",result.responseAssignments);
    writeRepair("event_repair",result.repairedAssignments);
    flush(repairs);
    auto scores=open("score.csv"); scores<<"score,quality,survival,resource_security,economy,science,expansion,mission_success\n";
    scores<<score.score<<','<<score.quality<<','<<score.survival<<','<<score.security<<','<<score.economy<<','<<score.science<<','<<score.expansion<<','<<score.missions<<'\n'; flush(scores);
    auto trace=open("convergence.csv"); trace<<"evaluation,best_score\n";
    for(std::size_t i=0;i<convergence.size();++i) trace<<i+1<<','<<convergence[i]<<'\n';
    flush(trace);
}
}
