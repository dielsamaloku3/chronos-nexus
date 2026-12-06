#pragma once
#include "chronos/delivery_execution.hpp"
#include "chronos/civilization_score.hpp"
#include <cmath>
#include <random>
#include <set>

namespace chronos {
// Operational objective, not a population-survival or scientific-progress model.
struct PlanningQuality {
    double score{};
    double missionFraction{};
    double deliveryFraction{};
};
inline PlanningQuality evaluatePlan(const std::vector<Mission>& missions,
                                    const DeliveryResults& result) {
    double requested = 0;
    double missionWeight=0,completedWeight=0;
    const std::unordered_set<Id> completed(result.completedMissionIds.begin(),result.completedMissionIds.end());
    for (const auto& mission : missions) {
        requested += mission.cargoAmount;
        const double weight=(1+mission.priority)*(1+mission.importance);
        if(!std::isfinite(weight) || weight<0) throw std::invalid_argument("Invalid mission utility");
        missionWeight+=weight;
        if(completed.contains(mission.id)) completedWeight+=weight;
    }
    if(!std::isfinite(requested) || !std::isfinite(missionWeight)) throw std::invalid_argument("Planning score overflow");
    PlanningQuality quality;
    quality.missionFraction = missionWeight==0 ? 1.0 : completedWeight/missionWeight;
    quality.deliveryFraction = requested == 0 ? 1.0 :
        std::clamp(result.delivered/requested,0.0,1.0);
    // Normalize resource quantities by requested cargo; cost penalties are bounded.
    const double scale = std::max(1.0,requested);
    quality.score = 100 * (0.65*quality.missionFraction + 0.35*quality.deliveryFraction)
        - 20*result.unmetConsumption/scale - 5*result.waste/scale
        - 2*result.fuelConsumed/(scale+result.fuelConsumed)
        - 2*result.transportationCost/(scale+result.transportationCost)
        - 2*result.accumulatedRisk/(1+result.accumulatedRisk);
    return quality;
}
struct HybridOptions {
    std::size_t evaluations{24}; // Includes the baseline, always evaluated once.
    double milliseconds{1000}; // Cooperative limit between evaluations.
    std::uint32_t seed{42};
    bool civilizationObjective{};
    bool stockAware{}; // Reject assignments the conservative inventory ledger cannot support.
    bool weightedNearby{}; // Nearby ships by reverse Dijkstra instead of hop-count BFS.
    // Simulated annealing over mission orders: a worse neighbour is accepted
    // with probability exp(delta / T), T cooling geometrically from
    // initialTemperature to finalTemperature. false = strict hill climbing.
    bool annealing{true};
    double initialTemperature{0.05}; // Tuned on Small: typical score deltas are 0.01-1.
    double finalTemperature{0.0005};
    // Genetic algorithm instead of the single-walk search (annealing is then
    // ignored). populationSize 0 = automatic: evaluations/4 clamped to [4,16].
    bool genetic{};
    std::size_t populationSize{};
};
struct HybridResult {
    MissionSchedule schedule;
    double baselineScore{};
    double bestScore{};
    std::size_t evaluations{};
    std::size_t duplicateOrdersSkipped{};
    std::size_t worseAccepted{}; // Annealing moves to a worse current order.
    std::size_t generations{};   // Genetic algorithm: children bred.
    std::size_t childrenKept{};  // Genetic algorithm: children that entered the population.
    std::uint64_t nodes{};
    std::uint64_t candidates{};
    bool timeLimitReached{};
    std::vector<double> convergence;
};
// Greedy construction + deterministic priority seed + simulated annealing over
// mission orders (swap and relocate moves). Every candidate is rebuilt through
// the feasibility-checking greedy scheduler (constraint repair) and evaluated
// by inventory/fleet execution. Future resource events are NOT visible here.
// The annealing walk may move to worse orders to escape local optima, but the
// returned incumbent is replaced only by a strict score improvement.
inline HybridResult planHybrid(const Galaxy& galaxy,
    const std::vector<Spacecraft>& fleet, const std::vector<Mission>& missions,
    double horizon, const HybridOptions& options = {}, bool cache = true,
    const std::vector<FacilityOption>& construction = {}, SearchBudget* budget = nullptr,
    std::size_t candidateShips = 0) {
    if (!std::isfinite(horizon) || horizon < 0 || options.evaluations == 0 ||
        !std::isfinite(options.milliseconds) || options.milliseconds < 0)
        throw std::invalid_argument("Invalid hybrid horizon or budget");
    const auto start = std::chrono::steady_clock::now();
    HybridResult result;
    auto order = missions;
    // A mission after the horizon cannot contribute to this experiment.
    for (auto& mission : order) mission.deadline = std::min(mission.deadline,horizon);
    mergeSortMissionsByDeadline(order);
    std::mt19937 random(options.seed);
    auto uniform = [&] { return static_cast<double>(random()) / 4294967296.0; };
    double currentScore = 0.0; // Score of the order the walk stands on (`order`).
    double lastEvaluated = 0.0; // Score of the most recently evaluated order.
    auto temperature = [&] {
        if (!options.annealing || options.genetic || options.evaluations <= 1) return 0.0;
        const double progress = double(result.evaluations) / double(options.evaluations);
        return options.initialTemperature *
            std::pow(options.finalTemperature / options.initialTemperature, progress);
    };
    auto evaluate = [&](const std::vector<Mission>& candidate) {
        auto schedule = scheduleMissionsGreedy(galaxy,fleet,candidate,0,{}, {},true,cache,budget,candidateShips,options.stockAware,options.weightedNearby);
        const auto execution = executeDeliveries(galaxy,missions,schedule,&fleet,{},horizon,{},construction);
        auto quality = evaluatePlan(missions,execution);
        if(options.civilizationObjective) quality.score=scoreCivilization(galaxy,missions,execution).quality;
        result.nodes += schedule.routeNodesExplored;
        result.candidates += schedule.candidateAssignmentsChecked;
        lastEvaluated = quality.score;
        const double t = temperature();
        ++result.evaluations;
        if (result.evaluations == 1) {
            result.baselineScore = quality.score;
            result.bestScore = quality.score;
            currentScore = quality.score;
            result.schedule = std::move(schedule);
            order = candidate;
        } else {
            const double delta = quality.score - currentScore;
            const bool improves = delta > 1e-10;
            if (improves || (t > 0 && uniform() < std::exp(delta / t))) {
                if (!improves) ++result.worseAccepted;
                currentScore = quality.score;
                order = candidate;
            }
            if (quality.score > result.bestScore + 1e-10) {
                result.bestScore = quality.score;
                result.schedule = std::move(schedule);
            }
        }
        result.convergence.push_back(result.bestScore);
    };
    evaluate(order);
    auto key = [](const auto& candidate) {
        std::vector<Id> ids;
        for (const auto& mission : candidate) ids.push_back(mission.id);
        return ids;
    };
    std::set<std::vector<Id>> seen{key(order)};
    auto outOfTime = [&] {
        if (budget && !budget->check()) return true;
        if (std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count() >= options.milliseconds) {
            result.timeLimitReached = true; return true;
        }
        return false;
    };
    if (options.genetic) {
        // Steady-state genetic algorithm over mission orders (permutations).
        //   population: the deadline order (greedy baseline), the priority
        //     order, then copies of the baseline with a few random swaps
        //     (random permutations decode to very poor plans);
        //   selection: binary tournament;
        //   crossover: order crossover (OX): a random slice of parent A keeps
        //     its positions, the rest follows parent B's relative order, so a
        //     child is always a valid permutation;
        //   mutation: one swap or relocate with probability 0.5;
        //   replacement: the child replaces the worst member if it is better
        //     (elitism: the best order is never lost).
        // Every child is decoded by the same feasibility-checking greedy
        // scheduler and scored by execution, exactly like annealing, and the
        // evaluation budget is the same. Duplicate orders are not re-scored.
        struct Member { std::vector<Mission> order; double score; };
        std::vector<Member> population{{order, result.baselineScore}};
        const std::size_t size = options.populationSize ? options.populationSize
            : std::clamp<std::size_t>(options.evaluations / 4, 4, 16);
        auto mutate = [&](std::vector<Mission>& candidate) {
            const auto a = random() % candidate.size();
            auto b = random() % candidate.size();
            if (a == b) b = (b + 1) % candidate.size();
            if (random() % 2) std::swap(candidate[a], candidate[b]);
            else {
                const Mission moved = candidate[a];
                candidate.erase(candidate.begin() + static_cast<std::ptrdiff_t>(a));
                candidate.insert(candidate.begin() + static_cast<std::ptrdiff_t>(std::min(b, candidate.size())), moved);
            }
        };
        auto add = [&](std::vector<Mission> candidate) {
            if (!seen.insert(key(candidate)).second) { ++result.duplicateOrdersSkipped; return false; }
            evaluate(candidate);
            population.push_back({std::move(candidate), lastEvaluated});
            return true;
        };
        if (order.size() > 1) {
            auto priority = order;
            std::stable_sort(priority.begin(), priority.end(), [](const Mission& a, const Mission& b) {
                if (a.priority != b.priority) return a.priority > b.priority;
                if (a.importance != b.importance) return a.importance > b.importance;
                return a.deadline < b.deadline;
            });
            if (!outOfTime() && result.evaluations < options.evaluations) add(std::move(priority));
            for (std::size_t tries = 0; population.size() < size && tries < 10 * size &&
                 result.evaluations < options.evaluations && !outOfTime(); ++tries) {
                auto candidate = population.front().order;
                const std::size_t swaps = 1 + candidate.size() / 10;
                for (std::size_t k = 0; k < swaps; ++k) mutate(candidate);
                add(std::move(candidate));
            }
        }
        auto tournament = [&]() -> const Member& {
            const auto& a = population[random() % population.size()];
            const auto& b = population[random() % population.size()];
            return a.score >= b.score ? a : b;
        };
        const auto attempts = options.evaluations > 100000 ? 1000000 : options.evaluations * 10;
        for (std::size_t attempt = 0; attempt < attempts && result.evaluations < options.evaluations &&
             order.size() > 1 && population.size() > 1; ++attempt) {
            if (outOfTime()) break;
            const auto& first = tournament();
            const auto& second = tournament();
            // Order crossover (OX).
            const std::size_t n = first.order.size();
            std::size_t from = random() % n, to = random() % n;
            if (from > to) std::swap(from, to);
            std::vector<Mission> child;
            child.reserve(n);
            std::unordered_set<Id> taken;
            for (std::size_t i = from; i <= to; ++i) taken.insert(first.order[i].id);
            std::size_t next = 0;
            for (std::size_t position = 0; position < n; ++position) {
                if (position >= from && position <= to) { child.push_back(first.order[position]); continue; }
                while (taken.contains(second.order[next].id)) ++next;
                child.push_back(second.order[next++]);
            }
            if (random() % 2) mutate(child);
            ++result.generations;
            if (!seen.insert(key(child)).second) { ++result.duplicateOrdersSkipped; continue; }
            evaluate(child);
            auto worst = std::min_element(population.begin(), population.end(),
                [](const Member& a, const Member& b) { return a.score < b.score; });
            if (lastEvaluated > worst->score + 1e-10) {
                *worst = {std::move(child), lastEvaluated};
                ++result.childrenKept;
            }
        }
        return result;
    }
    // Bound attempts too: duplicate permutations must never create an infinite loop.
    const auto attempts = options.evaluations > 100000 ? 1000000 : options.evaluations*10;
    for (std::size_t attempt=0; attempt<attempts && result.evaluations<options.evaluations && order.size()>1; ++attempt) {
        if (budget && !budget->check()) break;
        if (std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count() >= options.milliseconds) {
            result.timeLimitReached = true; break;
        }
        auto candidate = order;
        if (attempt == 0) {
            std::stable_sort(candidate.begin(),candidate.end(),[](const Mission& a,const Mission& b) {
                if (a.priority != b.priority) return a.priority > b.priority;
                if (a.importance != b.importance) return a.importance > b.importance;
                return a.deadline < b.deadline;
            });
        } else {
            const auto a = random()%candidate.size();
            auto b = random()%candidate.size();
            if (a == b) b = (b+1)%candidate.size();
            if (attempt % 2) std::swap(candidate[a],candidate[b]);
            else { // Relocate: move one mission to another queue position.
                const Mission moved = candidate[a];
                candidate.erase(candidate.begin() + static_cast<std::ptrdiff_t>(a));
                candidate.insert(candidate.begin() + static_cast<std::ptrdiff_t>(std::min(b, candidate.size())), moved);
            }
        }
        if (!seen.insert(key(candidate)).second) { ++result.duplicateOrdersSkipped; continue; }
        evaluate(candidate);
    }
    return result;
}
} // namespace chronos
