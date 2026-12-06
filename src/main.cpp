#include "chronos/selective_planner.hpp"
#include "chronos/exact_planner.hpp"
#include "chronos/plan_export.hpp"
#include "chronos/uncertainty.hpp"
#include "chronos/hybrid_planner.hpp"
#include "chronos/process_metrics.hpp"
#include "chronos/urgent_replanning.hpp"
#include "chronos/delivery_execution.hpp"
#include "chronos/dataset.hpp"
#include <chrono>
#include "chronos/breadth_first.hpp"
#include "chronos/depth_first.hpp"
#include "chronos/development_planner.hpp"
#include "chronos/event_replanning.hpp"
#include "chronos/infrastructure_network.hpp"
#include "chronos/mission_scheduler.hpp"
#include "chronos/shortage_missions.hpp"

#include <iomanip>
#include <sstream>
#include <iostream>
#include <unordered_set>
#include <utility>

namespace {

chronos::Planet makePlanet(chronos::Id id, std::string name,
                           double importance) {
    chronos::Planet planet;
    planet.id = id;
    planet.name = std::move(name);
    planet.strategicImportance = importance;
    return planet;
}

chronos::Route makeRoute(chronos::Id id, chronos::Id from, chronos::Id to,
                         double distance, double hours, double fuel,
                         double risk, double capacity, double reliability) {
    chronos::Route route;
    route.id = id;
    route.from = from;
    route.to = to;
    route.distance = distance;
    route.travelHours = hours;
    route.fuelCost = fuel;
    route.risk = risk;
    route.capacity = capacity;
    route.reliability = reliability;
    return route;
}

void printSchedule(const chronos::MissionSchedule& schedule) {
    for (const auto& assignment : schedule.assignments) {
        std::cout << "Mission " << assignment.missionId
                  << " | spacecraft " << assignment.spacecraftId
                  << " | departure " << assignment.departure
                  << " h | arrival " << assignment.arrival
                  << " h | cargo " << assignment.cargoAmount
                  << " | route IDs";
        for (const auto routeId : assignment.routeIds)
            std::cout << ' ' << routeId;
        std::cout << '\n';
    }
    for (const auto missionId : schedule.unscheduledMissionIds)
        std::cout << "Mission " << missionId << " | unscheduled\n";
}
} // namespace

int main(int argc, char** argv) {
    if(argc==2 && std::string(argv[1])=="--help") {
        std::cout << "Chronos Nexus: C++20 civilization planning and simulation\n"
          << "Usage: chronos_nexus --dataset DIRECTORY [options]\n"
          << "  --until-hours H --forecast-days D --react-to-events\n"
          << "  --construction-budget N --planner greedy|hybrid|selective|exact|auto\n"
          << "    (exact: Branch and Bound over mission orders, at most 12 missions)\n"
          << "  --objective civilization|operational (default civilization)\n"
          << "  --search-evaluations N --search-ms MS --seed N\n"
          << "  --candidate-ships K (0 = all) --no-route-cache\n"
          << "  --max-search-nodes N --max-candidates N --planner-ms MS --memory-mb MB\n"
          << "  --uncertainty-samples N --max-delay-fraction F --uncertainty-report FILE\n"
          << "  --plan-output DIRECTORY --report FILE --summary\n"
          << "  --route-search astar|dijkstra --robustness L (0..1) --pareto-labels N\n"
          << "  --forecast-allocation flow|greedy --metaheuristic annealing|hill-climbing|genetic\n"
          << "  --replan incremental|full (route events: repair affected ships or all)\n"
          << "  --score-weights A,B,G,D (competition score A*Q - B*seconds - G*MiB - D*R)\n"
          << "Search time/memory limits are cooperative; use tools/Run-Budgeted.ps1\n"
          << "for Windows process-tree time and committed-memory enforcement.\n"
          << "Without arguments: run the built-in teaching demonstration.\n";
        return 0;
    }
    if (argc > 1) {
        try {
            std::string datasetDirectory;
            std::string reportPath, planOutput;
            std::optional<double> forecastDays;
            std::optional<double> untilHours;
            std::optional<std::uint64_t> constructionBudget;
            std::size_t candidateShips=0;
            std::size_t uncertaintySamples=0;
            double maxDelay=0.5;
            std::string uncertaintyReport;
            std::string planner = "greedy";
            chronos::HybridOptions hybridOptions; hybridOptions.civilizationObjective=true; hybridOptions.stockAware=true; hybridOptions.weightedNearby=true;
            chronos::SearchBudget planningBudget;
            std::optional<double> plannerMilliseconds;
            bool hasPlanningBudget=false;
            bool summaryOnly = false;
            bool reactToEvents = false;
            bool cacheDeliveryRoutes = true;
            chronos::PlanningOptions planningOptions;
            std::string routeSearch = "auto";
            std::string forecastAllocation = "flow";
            std::string replanMode = "incremental";
            chronos::ScoreWeights scoreWeights;
            std::unordered_set<std::string> seen;
            for (int index = 1; index < argc; ++index) {
                const std::string option = argv[index];
                if (!seen.insert(option).second)
                    throw std::invalid_argument("Repeated option: " + option);
                if (option == "--react-to-events") {
                    reactToEvents = true;
                    continue;
                }
                if (option == "--no-route-cache") {
                    cacheDeliveryRoutes = false;
                    continue;
                }
                if (option == "--no-stock-check") {
                    hybridOptions.stockAware = false;
                    continue;
                }
                if (option == "--summary") {
                    summaryOnly = true;
                    continue;
                }
                if (option != "--dataset" && option != "--forecast-days" &&
                    option != "--until-hours" && option != "--report" && option != "--construction-budget" && option != "--planner" && option != "--search-evaluations" && option != "--search-ms" && option != "--seed" && option != "--max-search-nodes" && option != "--max-candidates" && option != "--planner-ms" && option != "--memory-mb" && option != "--uncertainty-samples" && option != "--max-delay-fraction" && option != "--uncertainty-report" && option != "--candidate-ships" && option != "--objective" && option != "--plan-output" && option != "--nearby-search" && option != "--route-search" && option != "--robustness" && option != "--pareto-labels" && option != "--forecast-allocation" && option != "--replan" && option != "--score-weights" && option != "--metaheuristic" && option != "--initial-temperature")
                    throw std::invalid_argument("Unknown option: " + option);
                if (++index == argc) throw std::invalid_argument("Missing value for " + option);
                if (option == "--dataset") datasetDirectory = argv[index];
                else if (option == "--plan-output") planOutput=argv[index];
                else if (option == "--objective") {
                    const std::string value=argv[index];
                    if(value!="civilization" && value!="operational") throw std::invalid_argument("Objective must be civilization or operational");
                    hybridOptions.civilizationObjective=value=="civilization";
                }
                else if (option == "--score-weights") {
                    std::stringstream values(argv[index]);
                    std::string part;
                    std::vector<double> parsed;
                    while (std::getline(values, part, ',')) {
                        std::size_t used = 0;
                        double value = 0;
                        try { value = std::stod(part, &used); } catch (const std::exception&) { used = 0; }
                        if (part.empty() || used != part.size() || !std::isfinite(value) || value < 0)
                            throw std::invalid_argument("Score weights must be four nonnegative numbers: alpha,beta,gamma,delta");
                        parsed.push_back(value);
                    }
                    if (parsed.size() != 4)
                        throw std::invalid_argument("Score weights must be four nonnegative numbers: alpha,beta,gamma,delta");
                    scoreWeights = {parsed[0], parsed[1], parsed[2], parsed[3]};
                }
                else if (option == "--nearby-search") {
                    const std::string value=argv[index];
                    if(value!="dijkstra" && value!="bfs") throw std::invalid_argument("Nearby search must be dijkstra or bfs");
                    hybridOptions.weightedNearby=value=="dijkstra";
                }
                else if (option == "--route-search") {
                    routeSearch=argv[index];
                    if(routeSearch!="auto" && routeSearch!="landmarks" && routeSearch!="astar" && routeSearch!="dijkstra")
                        throw std::invalid_argument("Route search must be auto, landmarks, astar or dijkstra");
                }
                else if (option == "--robustness") {
                    planningOptions.robustness=chronos::csv::number(argv[index]);
                    if(planningOptions.robustness>1) throw std::invalid_argument("Robustness must be in [0,1]");
                }
                else if (option == "--pareto-labels") {
                    planningOptions.paretoLabels=chronos::csv::integer(argv[index]);
                    if(planningOptions.paretoLabels==0 || planningOptions.paretoLabels>1000) throw std::invalid_argument("Pareto labels must be in [1,1000]");
                }
                else if (option == "--replan") {
                    replanMode=argv[index];
                    if(replanMode!="incremental" && replanMode!="full") throw std::invalid_argument("Replan mode must be incremental or full");
                }
                else if (option == "--forecast-allocation") {
                    forecastAllocation=argv[index];
                    if(forecastAllocation!="flow" && forecastAllocation!="greedy") throw std::invalid_argument("Forecast allocation must be flow or greedy");
                }
                else if (option == "--initial-temperature") {
                    hybridOptions.initialTemperature=chronos::csv::number(argv[index]);
                    if(!(hybridOptions.initialTemperature>0) || hybridOptions.initialTemperature>1000) throw std::invalid_argument("Initial temperature must be in (0,1000]");
                    hybridOptions.finalTemperature=hybridOptions.initialTemperature/100;
                }
                else if (option == "--metaheuristic") {
                    const std::string value=argv[index];
                    if(value!="annealing" && value!="hill-climbing" && value!="genetic") throw std::invalid_argument("Metaheuristic must be annealing, hill-climbing or genetic");
                    hybridOptions.annealing=value=="annealing";
                    hybridOptions.genetic=value=="genetic";
                }
                else if (option == "--candidate-ships") {
                    candidateShips=chronos::csv::integer(argv[index]);
                    if(candidateShips>10000) throw std::invalid_argument("Candidate ships must be at most 10000");
                }
                else if (option == "--uncertainty-samples") {
                    uncertaintySamples=chronos::csv::integer(argv[index]);
                    if(uncertaintySamples>1000) throw std::invalid_argument("At most 1000 uncertainty samples");
                }
                else if (option == "--max-delay-fraction") {
                    maxDelay=chronos::csv::number(argv[index]);
                    if(maxDelay>10) throw std::invalid_argument("Delay fraction must not exceed 10");
                }
                else if (option == "--uncertainty-report") uncertaintyReport=argv[index];
                else if (option == "--max-search-nodes") { planningBudget.maxNodes=chronos::csv::integer(argv[index]); hasPlanningBudget=true; }
                else if (option == "--max-candidates") { planningBudget.maxCandidates=chronos::csv::integer(argv[index]); hasPlanningBudget=true; }
                else if (option == "--planner-ms") {
                    plannerMilliseconds=chronos::csv::number(argv[index]);
                    if (*plannerMilliseconds > 86400000) throw std::invalid_argument("Planner milliseconds must not exceed one day");
                    hasPlanningBudget=true;
                }
                else if (option == "--memory-mb") {
                    const auto mb=chronos::csv::integer(argv[index]);
                    if(mb>UINT64_MAX/(1024*1024)) throw std::invalid_argument("Memory limit overflow");
                    planningBudget.memoryBytes=mb*1024*1024; hasPlanningBudget=true;
                }
                else if (option == "--planner") planner = argv[index];
                else if (option == "--search-evaluations") {
                    const auto count = chronos::csv::integer(argv[index]);
                    if (count == 0 || count > 1000) throw std::invalid_argument("Search evaluations must be in [1,1000]");
                    hybridOptions.evaluations = static_cast<std::size_t>(count);
                }
                else if (option == "--search-ms") hybridOptions.milliseconds = chronos::csv::number(argv[index]);
                else if (option == "--seed") {
                    const auto seed = chronos::csv::integer(argv[index]);
                    if (seed > UINT32_MAX) throw std::invalid_argument("Seed exceeds uint32");
                    hybridOptions.seed = static_cast<std::uint32_t>(seed);
                }
                else if (option == "--report") reportPath = argv[index];
                else if (option == "--construction-budget") constructionBudget = chronos::csv::integer(argv[index]);
                else if (option == "--forecast-days") forecastDays = chronos::csv::number(argv[index]);
                else untilHours = chronos::csv::number(argv[index]);
            }
            if (datasetDirectory.empty())
                throw std::invalid_argument("Use --dataset DIRECTORY [--forecast-days DAYS] [--until-hours HOURS] [--summary] [--report FILE] [--no-route-cache] [--react-to-events] [--construction-budget AMOUNT]");
            if (reactToEvents && !untilHours)
                throw std::invalid_argument("--react-to-events requires --until-hours");
            if (planner != "greedy" && planner != "hybrid" && planner != "selective" && planner != "exact" && planner != "auto")
                throw std::invalid_argument("Planner must be greedy, hybrid, selective, exact or auto");
            if(uncertaintySamples && !untilHours) throw std::invalid_argument("Uncertainty tests require --until-hours");
            if(!uncertaintyReport.empty() && !uncertaintySamples) throw std::invalid_argument("Uncertainty report requires positive sample count");
            if (planner != "greedy" && !untilHours)
                throw std::invalid_argument("Hybrid/auto planning requires --until-hours");
            const auto start = std::chrono::steady_clock::now();
            auto data = chronos::loadDataset(datasetDirectory);
            // Meta-layer rule for route search: landmark tables cost 2 full
            // Dijkstras per landmark and weight vector, so auto builds them only
            // up to 20,000 locations, where they pay for themselves.
            if(routeSearch=="auto") routeSearch=data.galaxy.planetCount()<=20000 ? "landmarks" : "dijkstra";
            planningOptions.routeSearch=routeSearch=="landmarks" ? chronos::RouteSearch::Landmarks :
                routeSearch=="astar" ? chronos::RouteSearch::AStar : chronos::RouteSearch::Dijkstra;
            data.galaxy.setPlanningOptions(planningOptions);
            const auto loaded = std::chrono::steady_clock::now();
            std::vector<chronos::FacilityOption> eligibleFacilities;
            std::vector<chronos::FacilityOption> selectedFacilities;
            chronos::DevelopmentPlan development;
            if (constructionBudget) {
                for (const auto& facility : data.facilities)
                    if (!untilHours || static_cast<double>(facility.constructionDays)*24 <= *untilHours)
                        eligibleFacilities.push_back(facility);
                if (!eligibleFacilities.empty()) {
                    development = chronos::planDevelopmentAdaptive(eligibleFacilities,*constructionBudget);
                    const std::unordered_set<chronos::Id> selected(
                        development.selection.facilityIds.begin(),development.selection.facilityIds.end());
                    for (const auto& facility : eligibleFacilities)
                        if (selected.contains(facility.id)) selectedFacilities.push_back(facility);
                }
            }
            const auto constructionPlanned = std::chrono::steady_clock::now();
            const auto suppliedMissions = data.missions.size();
            std::size_t predictedShortages = 0;
            std::vector<chronos::ResourceForecast> initialForecasts;
            chronos::SearchBudget forecastBudget;
            chronos::ForecastFlowStats forecastStats;
            const bool boundedForecast=data.galaxy.planetCount()>1000;
            if (forecastDays) {
                const double horizon = *forecastDays;
                initialForecasts = chronos::forecastResources(data.galaxy, horizon);
                for (const auto& forecast : initialForecasts)
                    if (forecast.projectedStock < 0) ++predictedShortages;
                std::unordered_set<chronos::Id> reservedIds;
                for(const auto& event : data.worldEvents)
                    if(const auto* added = std::get_if<chronos::MissionEvent>(&event.change))
                        reservedIds.insert(added->mission.id);
                if(boundedForecast) {
                    forecastBudget.maxNodes=200000;forecastBudget.maxCandidates=10000;
                    forecastBudget.deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
                }
                if(forecastAllocation=="flow") {
                    forecastStats=chronos::appendShortageMissionsFlow(data.galaxy, initialForecasts, data.ships,
                        0.0, horizon, data.missions, reservedIds, boundedForecast ? &forecastBudget : nullptr, 16);
                } else {
                    const auto before=data.missions.size();
                    chronos::appendShortageMissions(
                        data.galaxy, initialForecasts, data.ships, 0.0, data.missions,reservedIds,
                        boundedForecast ? &forecastBudget : nullptr,boundedForecast ? 16 : 0);
                    for(const auto& forecast:initialForecasts) if(forecast.projectedStock<0 && std::isfinite(forecast.daysUntilShortage)) {
                        const auto& stock=data.galaxy.findPlanet(forecast.planet)->resources.at(forecast.resource);
                        forecastStats.requested+=std::min(-forecast.projectedStock,stock.capacity);
                    }
                    for(auto i=before;i<data.missions.size();++i) {
                        const auto& mission=data.missions[i];
                        forecastStats.planned+=mission.cargoAmount;
                        forecastStats.weightedCovered+=mission.priority*mission.cargoAmount;
                        ++forecastStats.missions;
                    }
                }
            }
            const auto predicted = std::chrono::steady_clock::now();
            // Meta-optimization layer: a documented cost-model selector, not a
            // learned one. It picks the algorithm from the instance size, the
            // time budget and the measured cost of one evaluation:
            //   exact   <= 8 missions: Branch and Bound
            //           (proven optimum over mission orders within --search-ms);
            //   hybrid  when the budget pays for >= 4 full schedule+execution
            //           evaluations (measured by one probe evaluation, for up to
            //           2,000 missions); annealing when >= 100 evaluations run,
            //           otherwise hill climbing (docs/experiments/metaheuristic.csv:
            //           equal at 40 evaluations, annealing ahead on the default
            //           ring datasets at 150);
            //   greedy  otherwise, one bounded pass.
            // Large instances also get a bounded candidate-ship search, and
            // route search was chosen above by graph size.
            std::string autoReason;
            if (planner == "auto") {
                const std::size_t missionCount=data.missions.size();
                if(missionCount>200 && !seen.contains("--candidate-ships"))
                    candidateShips=missionCount>=10000 ? 2 : 4; // Weighted reverse search finds usable ships directly; small K suffices.
                if(missionCount<=8) {
                    planner="exact"; autoReason="at most 8 missions: exact Branch and Bound";
                } else if(hybridOptions.milliseconds<=0 || missionCount>2000 || data.galaxy.routeCount()>20000) {
                    planner="greedy"; autoReason="large instance or no search time: one greedy pass";
                } else {
                    auto probe=hybridOptions; probe.evaluations=1;
                    const auto probeStart=std::chrono::steady_clock::now();
                    (void)chronos::planHybrid(data.galaxy,data.ships,data.missions,*untilHours,probe,
                        cacheDeliveryRoutes,selectedFacilities,nullptr,candidateShips);
                    const double evaluationMs=std::max(1e-3,std::chrono::duration<double,std::milli>(
                        std::chrono::steady_clock::now()-probeStart).count());
                    const auto affordable=static_cast<std::size_t>(hybridOptions.milliseconds/evaluationMs);
                    std::ostringstream why;
                    why << "one evaluation " << std::fixed << std::setprecision(1) << evaluationMs
                        << " ms, budget fits " << affordable;
                    if(affordable>=4) {
                        planner="hybrid";
                        hybridOptions.evaluations=std::min(hybridOptions.evaluations,affordable);
                        if(!seen.contains("--metaheuristic")) hybridOptions.annealing=hybridOptions.evaluations>=100;
                        why << ": hybrid with " << hybridOptions.evaluations << " evaluations, "
                            << (hybridOptions.genetic ? "genetic algorithm" : hybridOptions.annealing ? "annealing" : "hill climbing");
                    } else { planner="greedy"; why << ": greedy"; }
                    autoReason=why.str();
                }
                std::cout << "Auto: " << autoReason << '\n';
            }
            if(plannerMilliseconds) planningBudget.deadline=std::chrono::steady_clock::now()+
                std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double,std::milli>(*plannerMilliseconds));
            auto* budget=hasPlanningBudget ? &planningBudget : nullptr;
            chronos::HybridResult search;
            chronos::MissionSchedule schedule;
            if (planner == "selective") {
                search=chronos::planSelective(data.galaxy,data.ships,data.missions,*untilHours,hybridOptions,cacheDeliveryRoutes,selectedFacilities,budget,candidateShips);
                schedule=std::move(search.schedule);
            } else if (planner == "exact") {
                if(data.missions.size()>12) throw std::invalid_argument("The exact planner handles at most 12 missions");
                chronos::ExactOptions exactOptions;
                exactOptions.milliseconds=hybridOptions.milliseconds>0 ? hybridOptions.milliseconds : 60000;
                exactOptions.stockAware=hybridOptions.stockAware; exactOptions.weightedNearby=hybridOptions.weightedNearby;
                exactOptions.civilizationObjective=hybridOptions.civilizationObjective;
                auto exact=chronos::planExact(data.galaxy,data.ships,data.missions,*untilHours,exactOptions,selectedFacilities);
                search.baselineScore=exact.baselineScore; search.bestScore=exact.bestScore;
                search.evaluations=exact.leaves; search.nodes=exact.nodes; search.timeLimitReached=!exact.optimal;
                std::cout << "Branch and Bound: " << exact.nodes << " prefixes, " << exact.leaves << " complete orders, "
                          << exact.pruned << " pruned, " << (exact.optimal ? "proven optimal" : "stopped by the limit") << '\n';
                schedule=std::move(exact.schedule);
            } else if (planner == "hybrid") {
                search = chronos::planHybrid(data.galaxy,data.ships,data.missions,*untilHours,
                    hybridOptions,cacheDeliveryRoutes,selectedFacilities,budget,candidateShips);
                schedule = std::move(search.schedule);
            } else {
                auto boundedMissions = data.missions;
                if (untilHours) for (auto& mission : boundedMissions)
                    mission.deadline = std::min(mission.deadline,*untilHours);
                schedule = chronos::scheduleMissionsGreedy(data.galaxy,data.ships,boundedMissions,
                    0.0,{}, {},false,cacheDeliveryRoutes,budget,candidateShips,hybridOptions.stockAware,hybridOptions.weightedNearby);
            }
            const auto scheduled = std::chrono::steady_clock::now();
            const auto deliveries = chronos::executeDeliveries(data.galaxy, data.missions, schedule, &data.ships, data.events, untilHours,
                chronos::ResponseOptions{reactToEvents,forecastDays.value_or(5.0),{},replanMode=="full"},selectedFacilities,data.routeEvents,data.worldEvents);
            auto evaluatedMissions = data.missions;
            evaluatedMissions.insert(evaluatedMissions.end(),deliveries.responseMissions.begin(),deliveries.responseMissions.end());
            evaluatedMissions.insert(evaluatedMissions.end(),deliveries.eventMissions.begin(),deliveries.eventMissions.end());
            const auto quality = chronos::evaluatePlan(evaluatedMissions,deliveries);
            const auto executed=std::chrono::steady_clock::now();
            chronos::UncertaintyResult stress;
            if(uncertaintySamples) {
                stress=chronos::stressTestPlan(data.galaxy,data.ships,data.missions,schedule,
                    *untilHours,uncertaintySamples,maxDelay,hybridOptions.seed,data.events,selectedFacilities,data.routeEvents,data.worldEvents,hybridOptions.civilizationObjective);
                std::cout << "Uncertainty: samples " << stress.samples.size() << " | mean score "
                          << stress.meanScore << " | worst score " << stress.worstScore
                          << " | common horizon " << stress.commonHorizon << '\n';
                if(!uncertaintyReport.empty()) {
                    std::ofstream out(uncertaintyReport);
                    if(!out) throw std::runtime_error("Cannot write uncertainty report");
                    out << "sample,score,completed,failed,delivered,shortage,horizon\n" << std::setprecision(17);
                    for(std::size_t i=0;i<stress.samples.size();++i) {
                        const auto& row=stress.samples[i];
                        out << i << ',' << row.score << ',' << row.completed << ',' << row.failed << ','
                            << row.delivered << ',' << row.shortage << ',' << stress.commonHorizon << '\n';
                    }
                    out.flush(); if(!out) throw std::runtime_error("Uncertainty report write failed");
                }
            }
            const auto peakMemory = chronos::peakResidentBytes();
            const auto finished = std::chrono::steady_clock::now();
            const auto civilization=chronos::scoreCivilization(data.galaxy,evaluatedMissions,deliveries,
                std::chrono::duration<double,std::milli>(finished-start).count(),peakMemory);
            if(!planOutput.empty()) chronos::exportCivilizationPlan(planOutput,evaluatedMissions,schedule,deliveries,selectedFacilities,civilization,search.convergence,initialForecasts);
            std::unordered_set<chronos::Id> assignedIds;
            for(const auto& a:schedule.assignments) assignedIds.insert(a.missionId);
            for(const auto& a:deliveries.responseAssignments) assignedIds.insert(a.missionId);
            for(const auto& a:deliveries.repairedAssignments) assignedIds.insert(a.missionId);
            const auto unscheduledCount=evaluatedMissions.size()-assignedIds.size();
            const double allCandidates=static_cast<double>(data.missions.size())*data.ships.size();
            const double reduction=allCandidates>0 ? 100*std::max(0.0,1-schedule.candidateAssignmentsChecked/allCandidates) : 0;
            const auto replanAttempts=deliveries.responseAttempts+deliveries.repairAttempts;
            const double meanReplan=replanAttempts ? (deliveries.responseMilliseconds+deliveries.repairMilliseconds)/replanAttempts : 0;
            const auto exploredStates=(search.evaluations?search.nodes:schedule.routeNodesExplored)+deliveries.responseNodes+deliveries.repairNodes;
            const auto totalCandidates=(search.evaluations?search.candidates:schedule.candidateAssignmentsChecked)+deliveries.responseCandidates+deliveries.repairCandidates;
            const double totalSeconds=std::chrono::duration<double>(finished-start).count();
            const double peakMiB=static_cast<double>(peakMemory)/(1024.0*1024.0);
            const double competition=chronos::competitionScore(scoreWeights,civilization.quality,totalSeconds,peakMiB,civilization.operationalCost);
            std::cout << "Competition score: " << competition << " = " << scoreWeights.alpha << "*Q(" << civilization.quality
                      << ") - " << scoreWeights.beta << "*T(" << totalSeconds << " s) - " << scoreWeights.gamma << "*M("
                      << peakMiB << " MiB) - " << scoreWeights.delta << "*R(" << civilization.operationalCost << ")\n";
            std::cout << "Civilization score: " << civilization.score << " | survival: " << civilization.survival
                      << " | resource security: " << civilization.security << " | new missions: " << deliveries.eventMissions.size() << '\n';
            std::cout << "Construction: selected " << selectedFacilities.size()
                      << " | method " << (development.approximate ? "density-half-approximation" : "exact-knapsack") << " | cost " << development.selection.totalCost
                      << " | completed " << deliveries.completedFacilities.size() << '\n';
            if (!summaryOnly)
                for (const auto& facility : selectedFacilities)
                    std::cout << "Facility " << facility.id << " | planet " << facility.planet
                              << " | completes at " << facility.constructionDays*24.0 << " h\n";
            std::cout << "Inventory execution: completed " << deliveries.completed
                      << " | failed " << deliveries.failed << " | delivered " << deliveries.delivered
                      << " | unmet consumption " << deliveries.unmetConsumption
                      << " | resource events " << deliveries.eventsHandled << " | fuel consumed " << deliveries.fuelConsumed << " | waste " << deliveries.waste << '\n';
            std::cout << "Loaded " << data.galaxy.planetCount() << " planets, "
                      << data.galaxy.routeCount() << " routes, " << data.ships.size()
                      << " spacecraft, " << data.missions.size() << " missions\n";
            std::cout << "Input missions: " << suppliedMissions
                      << " | predicted shortages: " << predictedShortages
                      << " | generated supply missions: "
                      << data.missions.size() - suppliedMissions << '\n';
            std::cout << "Event responses: " << deliveries.responseAttempts
                      << " | new supply missions: " << deliveries.responseMissions.size()
                      << " | response time ms: " << deliveries.responseMilliseconds << '\n';
            if (!summaryOnly) {
                chronos::MissionSchedule responseSchedule;
                responseSchedule.assignments = deliveries.responseAssignments;
                printSchedule(responseSchedule);
                printSchedule(schedule);
                chronos::MissionSchedule repairs;
                repairs.assignments=deliveries.repairedAssignments;
                if(!repairs.assignments.empty()) std::cout << "Replacement assignments after route events:\n";
                printSchedule(repairs);
                for (const auto& initialShip : data.ships) {
                    const auto& finalShip = deliveries.spacecraft.at(initialShip.id);
                    std::cout << "Spacecraft " << finalShip.id << " | final planet "
                              << finalShip.location << " | fuel " << finalShip.fuel
                              << " | available at " << finalShip.availableAt << " h\n";
                }
                for (const auto& assignment : schedule.assignments) {
                    const auto reason = deliveries.failureReasons.find(assignment.missionId);
                    if (reason != deliveries.failureReasons.end())
                        std::cout << "Mission " << assignment.missionId << " failed: "
                                  << reason->second << '\n';
                }
            }
            std::cout << "Planner: " << planner << " | evaluated plans: " << search.evaluations
                      << " | planning score: " << quality.score
                      << " | peak resident bytes: " << peakMemory << " | planning stop: " << (planningBudget.stopReason.empty() ? "complete" : planningBudget.stopReason) << '\n';
            std::cout << "Assigned: " << assignedIds.size()
                      << " | never assigned: " << unscheduledCount
                      << "\nLoad ms: " << std::chrono::duration<double, std::milli>(loaded - start).count()
                      << "\nConstruction planning ms: " << std::chrono::duration<double,std::milli>(constructionPlanned-loaded).count()
                      << "\nForecast ms: " << std::chrono::duration<double, std::milli>(predicted - constructionPlanned).count()
                      << "\nScheduling ms: " << std::chrono::duration<double, std::milli>(scheduled - predicted).count()
                      << "\nInventory execution ms: " << std::chrono::duration<double, std::milli>(executed - scheduled).count()
                      << "\nTotal compute ms: " << std::chrono::duration<double, std::milli>(finished - start).count()
                      << "\nNodes explored: " << schedule.routeNodesExplored
                      << "\nCandidates checked: " << schedule.candidateAssignmentsChecked
                      << "\nRoute cache hits: " << schedule.routeCacheHits
                      << "\nStock updates: " << deliveries.stockUpdates
                      << "\nResponse nodes: " << deliveries.responseNodes
                      << "\nResponse candidates: " << deliveries.responseCandidates
                      << "\nDistance travelled: " << deliveries.distanceTravelled
                      << "\nTransportation cost: " << deliveries.transportationCost
                      << "\nAccumulated route risk: " << deliveries.accumulatedRisk
                      << "\nFlight hours: " << deliveries.flightHours
                      << "\nSimulated hours: " << deliveries.elapsedHours << '\n';
            if (!reportPath.empty()) {
                std::ofstream report(reportPath);
                if (!report) throw std::runtime_error("Cannot open report: " + reportPath);
                report << "planets,routes,ships,input_missions,generated_missions,assigned,unscheduled,completed,failed,delivered,unmet_consumption,waste,fuel,events,simulated_hours,stock_updates,nodes,candidates,route_cache_hits,load_ms,forecast_ms,schedule_ms,execution_ms,total_ms,response_attempts,response_missions,response_ms,response_nodes,response_candidates,facility_count,construction_cost,completed_facilities,construction_ms,distance_travelled,transportation_cost,accumulated_risk,flight_hours,planning_score,peak_memory_bytes,search_evaluations,search_nodes,search_candidates,duplicate_orders,search_time_limit,search_baseline_score,search_best_score,budget_queue_pops,budget_candidates,planner,budget_stop,uncertainty_samples,uncertainty_mean,uncertainty_worst,uncertainty_stddev,uncertainty_ms,invalidated_plans,repaired_assignments,repair_ms,repair_nodes,civilization_score,civilization_quality,survival_rate,resource_security,economic_growth,scientific_progress,territorial_expansion,energy_consumed,population_lost,event_missions,states_explored,candidate_reduction_percent,mean_replan_ms,repair_candidates,total_candidates,candidate_solutions_evaluated,objective,forecast_search_nodes,forecast_candidates,forecast_stop,route_search,robustness,pareto_searches,pareto_repairs,forecast_allocation,forecast_requested,forecast_planned,forecast_weighted,worse_accepted,pareto_abandoned,replan,competition_score,score_alpha,score_beta,score_gamma,score_delta,operational_cost_index,mission_success,quality_penalty\n";
                report << std::setprecision(17)
                       << data.galaxy.planetCount() << ',' << data.galaxy.routeCount() << ','
                       << data.ships.size() << ',' << suppliedMissions << ','
                       << data.missions.size() - suppliedMissions + deliveries.responseMissions.size() << ','
                       << assignedIds.size() << ','
                       << unscheduledCount << ',' << deliveries.completed << ','
                       << deliveries.failed << ',' << deliveries.delivered << ',' << deliveries.unmetConsumption << ','
                       << deliveries.waste << ',' << deliveries.fuelConsumed << ',' << deliveries.eventsHandled << ','
                       << deliveries.elapsedHours << ',' << deliveries.stockUpdates << ',' << schedule.routeNodesExplored << ','
                       << schedule.candidateAssignmentsChecked << ',' << schedule.routeCacheHits << ','
                       << std::chrono::duration<double, std::milli>(loaded-start).count() << ','
                       << std::chrono::duration<double, std::milli>(predicted-constructionPlanned).count() << ','
                       << std::chrono::duration<double, std::milli>(scheduled-predicted).count() << ','
                       << std::chrono::duration<double, std::milli>(executed-scheduled).count() << ','
                                              << std::chrono::duration<double, std::milli>(finished-start).count() << ','
                       << deliveries.responseAttempts << ',' << deliveries.responseMissions.size() << ','
                       << deliveries.responseMilliseconds << ',' << deliveries.responseNodes << ','
                                              << deliveries.responseCandidates << ',' << selectedFacilities.size() << ','
                       << development.selection.totalCost << ',' << deliveries.completedFacilities.size() << ','
                       << std::chrono::duration<double,std::milli>(constructionPlanned-loaded).count() << ','
                       << deliveries.distanceTravelled << ',' << deliveries.transportationCost << ','
                       << deliveries.accumulatedRisk << ',' << deliveries.flightHours << ',' << quality.score << ','
                       << peakMemory << ',' << search.evaluations << ',' << search.nodes << ','
                       << search.candidates << ',' << search.duplicateOrdersSkipped << ','
                       << search.timeLimitReached << ',' << search.baselineScore << ',' << search.bestScore << ','
                       << planningBudget.nodes << ',' << planningBudget.candidates << ',' << planner << ','
                       << (planningBudget.stopReason.empty() ? "complete" : planningBudget.stopReason) << ','
                       << uncertaintySamples << ',' << stress.meanScore << ',' << stress.worstScore << ','
                       << stress.scoreStdDev << ',' << std::chrono::duration<double,std::milli>(finished-executed).count() << ','
                       << deliveries.invalidatedPlans << ',' << deliveries.repairedAssignments.size() << ','
                       << deliveries.repairMilliseconds << ',' << deliveries.repairNodes << ',' << civilization.score << ',' << civilization.quality << ','
                       << civilization.survival << ',' << civilization.security << ',' << civilization.economy << ',' << civilization.science << ','
                       << civilization.expansion << ',' << deliveries.energyConsumed << ',' << deliveries.populationLost << ',' << deliveries.eventMissions.size() << ','
                       << exploredStates << ',' << reduction << ',' << meanReplan << ',' << deliveries.repairCandidates << ','
                       << totalCandidates << ',' << (search.evaluations ? search.evaluations : 1) << ','
                       << (hybridOptions.civilizationObjective ? "civilization" : "operational") << ','
                       << forecastBudget.nodes << ',' << forecastBudget.candidates << ','
                       << (!forecastDays ? "disabled" : forecastBudget.stopReason.empty() ? "complete" : forecastBudget.stopReason) << ','
                       << routeSearch << ',' << planningOptions.robustness << ','
                       << schedule.paretoSearches << ',' << schedule.paretoRepairs << ','
                       << (forecastDays ? forecastAllocation : std::string("disabled")) << ','
                       << forecastStats.requested << ',' << forecastStats.planned << ',' << forecastStats.weightedCovered << ','
                       << search.worseAccepted << ',' << schedule.paretoAbandoned << ',' << replanMode << ','
                       << competition << ',' << scoreWeights.alpha << ',' << scoreWeights.beta << ','
                       << scoreWeights.gamma << ',' << scoreWeights.delta << ',' << civilization.operationalCost << ','
                       << civilization.missions << ',' << civilization.penalty << '\n';
                report.flush();
                if (!report) throw std::runtime_error("Failed writing report: " + reportPath);
            }
            return 0;
        } catch (const std::exception& error) {
            std::cerr << "Dataset error: " << error.what() << '\n';
            return 1;
        }
    }
    using namespace chronos;

    Galaxy galaxy;
    Planet aurelia = makePlanet(1, "Aurelia", 9.0);
    aurelia.resources[ResourceType::Food] = {1000, 2000, 150, 50};
    galaxy.addPlanet(std::move(aurelia));
    galaxy.addPlanet(makePlanet(2, "Borealis", 6.0));
    galaxy.addPlanet(makePlanet(3, "Cinder", 5.0));
    Planet haven = makePlanet(4, "Haven", 10.0);
    haven.resources[ResourceType::Food] = {25, 600, 0, 25};
    galaxy.addPlanet(std::move(haven));

    Route links[] = {
        makeRoute(101, 1, 2, 4, 5, 5, 0.04, 300, 0.98),
        makeRoute(102, 2, 1, 4, 5, 5, 0.04, 300, 0.98),
        makeRoute(103, 2, 3, 3, 4, 3, 0.03, 200, 0.97),
        makeRoute(104, 3, 2, 3, 4, 3, 0.03, 200, 0.97),
        makeRoute(105, 3, 4, 4, 5, 4, 0.02, 200, 0.98),
        makeRoute(106, 4, 3, 4, 5, 4, 0.02, 200, 0.98),
        makeRoute(107, 1, 3, 10, 8, 9, 0.08, 150, 0.92),
        makeRoute(108, 3, 1, 10, 8, 9, 0.08, 150, 0.92),
        makeRoute(109, 2, 4, 9, 9, 8, 0.06, 180, 0.94),
        makeRoute(110, 4, 2, 9, 9, 8, 0.06, 180, 0.94),
        makeRoute(111, 1, 4, 13, 11, 12, 0.10, 100, 0.90),
        makeRoute(112, 4, 1, 13, 11, 12, 0.10, 100, 0.90)
    };
    for (const Route& route : links) galaxy.addRoute(route);

    const auto breadthFirst = breadthFirstTraversal(galaxy, 1);
    const auto depthFirst = depthFirstTraversal(galaxy, 1);
    const RouteWeights routeWeights{
        .distance = 0.2, .fuel = 1.0, .time = 0.5,
        .risk = 2.0, .unreliability = 2.0};
    const auto shortest = galaxy.shortestRoute(1, 4, routeWeights);
    const auto backbone = planInfrastructureBackbone(galaxy);

    std::cout << "Chronos Nexus - course algorithm demonstration\n";
    std::cout << "BFS reachable planets: " << breadthFirst.visitOrder.size() << '\n';
    std::cout << "DFS explored planets: " << depthFirst.visitOrder.size() << '\n';
    if (shortest.plan) {
        std::cout << "Dijkstra 1 -> 4: " << shortest.plan->travelHours
                  << " hours, " << shortest.plan->fuel << " fuel\n";
    }
    std::cout << "Kruskal backbone: " << backbone.selectedRouteIds.size()
              << " routes, total distance " << backbone.totalDistance
              << (backbone.connectsEveryPlanet ? " (connected)\n" : " (disconnected)\n");

    const auto forecast = forecastResources(galaxy, 5.0);
    for (const ResourceForecast& item : forecast) {
        if (item.resource == ResourceType::Food) {
            std::cout << "Food forecast at planet " << item.planet << ": "
                      << item.projectedStock << " units after 5 days; waste risk "
                      << item.predictedWaste << '\n';
        }
    }

    const std::vector<FacilityOption> facilities = {
        {201, 2, "Farm", 40, 5, 12, 1, 2, 5},
        {202, 4, "Hospital", 30, 4, 2, 8, 4, 9},
        {203, 1, "Energy Plant", 55, 8, 7, 1, 12, 6},
        {204, 3, "Defense Grid", 45, 6, 1, 0, 3, 10}
    };
    const auto development = planDevelopment(facilities, 100);
    std::cout << "Facilities chosen: " << development.selection.facilityIds.size()
              << ", budget used " << development.selection.totalCost
              << ", estimated value " << development.selection.totalValue << '\n';

    std::vector<Spacecraft> ships = {
        {501, 1, 100, 120, 100, 1.0, 0.0, 0.96, 2.0},
        {502, 2, 200, 100, 90, 1.0, 0.0, 0.94, 1.5}
    };
    std::vector<Mission> missions = {
        {7001, 1, 4, ResourceType::Medicine, 25, 30, 10, 9, 0.85},
        {7002, 2, 3, ResourceType::ConstructionMaterials, 80, 30, 6, 5, 0.80}
    };
    const auto manualMissionCount = missions.size();
    appendShortageMissions(galaxy, forecast, ships, 0.0, missions);
    for (std::size_t index = manualMissionCount; index < missions.size(); ++index) {
        const auto& mission = missions[index];
        std::cout << "Forecast mission " << mission.id << ": " << mission.cargoAmount
                  << " units from planet " << mission.origin << " to planet "
                  << mission.destination << " by hour " << mission.deadline << '\n';
    }
    const MissionRouteProfiles routeProfiles;
    const auto schedule = scheduleMissionsGreedy(
        galaxy, ships, missions, 0.0, routeProfiles);
    std::cout << "Mission schedule: " << schedule.assignments.size()
              << " assigned, " << schedule.unscheduledMissionIds.size()
              << " unscheduled; candidates "
              << schedule.candidateAssignmentsChecked << '\n';

    printSchedule(schedule);

    RouteDecisionIndex decisionIndex;
    for (const ScheduledMission& assignment : schedule.assignments)
        decisionIndex.registerPlan(galaxy, assignment);
    if (!schedule.assignments.empty() && !schedule.assignments.front().routeIds.empty()) {
        const Id changedRoute = schedule.assignments.front().routeIds.back();
        const auto event = applyRouteEvent(
            galaxy, decisionIndex, {RouteEventType::BlockRoute, changedRoute, 0.0});
        std::cout << "Route event handled: " << std::boolalpha << event.applied
                  << "; missions needing re-plan: "
                  << event.missionsToReplan.size() << '\n';

        std::unordered_set<Id> affected(event.missionsToReplan.begin(),
                                        event.missionsToReplan.end());
        std::unordered_set<Id> shipsToReplan;
        for (const auto& assignment : schedule.assignments) {
            if (affected.contains(assignment.missionId))
                shipsToReplan.insert(assignment.spacecraftId);
            if (shipsToReplan.contains(assignment.spacecraftId))
                affected.insert(assignment.missionId);
        }
        std::unordered_set<Id> shipsReservedByUnaffectedPlans;
        std::vector<ScheduledMission> retainedAssignments;
        for (const ScheduledMission& assignment : schedule.assignments) {
            if (!affected.contains(assignment.missionId)) {
                shipsReservedByUnaffectedPlans.insert(assignment.spacecraftId);
                retainedAssignments.push_back(assignment);
            }
        }
        std::vector<Mission> affectedMissions;
        for (const Mission& mission : missions) {
            if (affected.contains(mission.id)) {
                affectedMissions.push_back(mission);
                decisionIndex.removePlan(mission.id);
            }
        }
        std::vector<Spacecraft> availableShips;
        for (const Spacecraft& ship : ships) {
            if (!shipsReservedByUnaffectedPlans.contains(ship.id))
                availableShips.push_back(ship);
        }
        const auto repair = repairUrgentMissions(
            galaxy, availableShips, affectedMissions, 0.0, 32, routeProfiles, retainedAssignments);
        const auto& replanned = repair.schedule;
        std::cout << "Deferred repair missions: " << repair.deferredMissionIds.size() << '\n';
        printSchedule(replanned);
        for (const ScheduledMission& assignment : replanned.assignments)
            decisionIndex.registerPlan(galaxy, assignment);
        std::cout << "Affected missions replanned: "
                  << replanned.assignments.size() << ", still unscheduled: "
                  << replanned.unscheduledMissionIds.size() << '\n';
    }

    Metrics metrics;
    metrics.graphNodesExplored = shortest.nodesExplored +
                                 schedule.routeNodesExplored;
    metrics.candidatesEvaluated = schedule.candidateAssignmentsChecked;
    metrics.statesExplored = breadthFirst.visitOrder.size() +
                             depthFirst.visitOrder.size();
    std::cout << "Counters: graph nodes " << metrics.graphNodesExplored
              << ", candidates " << metrics.candidatesEvaluated
              << ", traversal visits " << metrics.statesExplored << '\n';
    std::cout << "Note: greedy scheduling/allocation are heuristics, not proofs of a global optimum.\n";
}
