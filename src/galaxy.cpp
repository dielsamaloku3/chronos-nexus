#include "chronos/galaxy.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace chronos {
namespace {

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();
constexpr double kInfinity = std::numeric_limits<double>::infinity();

bool validProbability(double value) {
    return std::isfinite(value) && value >= 0.0 && value <= 1.0;
}

bool validRoute(const Route& route) {
    return std::isfinite(route.distance) && route.distance >= 0.0 &&
           std::isfinite(route.travelHours) && route.travelHours >= 0.0 &&
           std::isfinite(route.fuelCost) && route.fuelCost >= 0.0 &&
           std::isfinite(route.risk) && route.risk >= 0.0 &&
           std::isfinite(route.capacity) && route.capacity >= 0.0 &&
           validProbability(route.reliability) &&
           std::isfinite(route.maxDelayFraction) && route.maxDelayFraction >= 0.0 &&
           route.maxDelayFraction <= 10.0 &&
           std::isfinite(route.maxEarlyFraction) && route.maxEarlyFraction >= 0.0 &&
           route.maxEarlyFraction <= 0.9;
}

bool validWeights(const RouteWeights& weights) {
    for (const double weight : {weights.distance, weights.fuel, weights.time,
                                weights.risk, weights.unreliability})
        if (!std::isfinite(weight) || weight < 0.0) return false;
    return true;
}

bool sameWeights(const RouteWeights& a, const RouteWeights& b) {
    return a.distance == b.distance && a.fuel == b.fuel && a.time == b.time &&
           a.risk == b.risk && a.unreliability == b.unreliability;
}

void addToPlan(RoutePlan& plan, const Route& route) {
    plan.routeIds.push_back(route.id);
    plan.distance += route.distance;
    plan.travelHours += route.travelHours;
    plan.fuel += route.fuelCost;
    plan.risk += route.risk;
    plan.reliability *= route.reliability;
    plan.delayHours += route.travelHours * route.maxDelayFraction;
}

double edgeCost(const Route& route, const RouteWeights& weights) {
    return weights.distance * route.distance + weights.fuel * route.fuelCost +
           weights.time * route.travelHours + weights.risk * route.risk +
           weights.unreliability * (1.0 - route.reliability);
}

// Residual capacity of a route for a search, or the route's own capacity.
double capacityOf(const Route& route, const std::unordered_map<Id, double>* remaining) {
    if (!remaining) return route.capacity;
    const auto it = remaining->find(route.id);
    return it == remaining->end() ? route.capacity : it->second;
}

template <class Item, class Greater>
using MinQueue = std::priority_queue<Item, std::vector<Item>, Greater>;

} // namespace

// Borrows one scratch buffer for a search and starts a new generation on it.
class Galaxy::ScratchLease {
public:
    ScratchLease(ScratchPool& pool, std::size_t locations) : pool_(pool) {
        if (pool.inUse == pool.items.size()) pool.items.emplace_back();
        state_ = &pool.items[pool.inUse++];
        if (state_->stamp.size() < locations) {
            state_->stamp.resize(locations, 0);
            state_->cost.resize(locations);
            state_->via.resize(locations);
            state_->bound.resize(locations);
        }
        if (++state_->generation == 0) { // Wrapped: forget every old stamp.
            std::fill(state_->stamp.begin(), state_->stamp.end(), 0);
            state_->generation = 1;
        }
    }
    ~ScratchLease() { --pool_.inUse; }
    ScratchLease(const ScratchLease&) = delete;
    ScratchLease& operator=(const ScratchLease&) = delete;
    Scratch& operator*() const { return *state_; }
    Scratch* operator->() const { return state_; }
    // First touch in this generation resets the location's entries.
    bool touch(std::uint32_t i) const {
        if (state_->stamp[i] == state_->generation) return false;
        state_->stamp[i] = state_->generation;
        state_->cost[i] = kInfinity;
        state_->via[i] = kNone;
        return true;
    }
    [[nodiscard]] bool seen(std::uint32_t i) const { return state_->stamp[i] == state_->generation; }
private:
    ScratchPool& pool_;
    Scratch* state_{};
};

bool Galaxy::setPlanetDetails(Id id,double x,double y,double technology,double defense,LocationKind kind) {
    auto it=planets_.find(id);
    if(it==planets_.end() || !std::isfinite(x) || !std::isfinite(y) ||
       !std::isfinite(technology) || technology<0 || !std::isfinite(defense) || defense<0) return false;
    it->second.x=x; it->second.y=y; it->second.technology=technology;
    it->second.defense=defense; it->second.kind=kind;
    const std::uint32_t index = planetIndex_.at(id);
    planetX_[index] = x; planetY_[index] = y;
    ratioCache_.clear(); return true;
}

bool Galaxy::addPlanet(Planet planet) {
    if (planets_.contains(planet.id)) return false;
    const auto index = static_cast<std::uint32_t>(planetIdAt_.size());
    planetIndex_.emplace(planet.id, index);
    planetIdAt_.push_back(planet.id);
    planetX_.push_back(planet.x);
    planetY_.push_back(planet.y);
    out_.emplace_back();
    in_.emplace_back();
    adjacency_.try_emplace(planet.id);
    planets_.emplace(planet.id, std::move(planet));
    return true;
}

bool Galaxy::setResourceStock(Id planet, ResourceType resource, ResourceStock stock) {
    const auto location = planets_.find(planet);
    if (location == planets_.end()) return false;
    for (const double value : {stock.stored, stock.capacity,
        stock.productionPerDay, stock.consumptionPerDay, stock.importance})
        if (!std::isfinite(value) || value < 0) return false;
    if (stock.stored > stock.capacity) return false;
    location->second.resources[resource] = stock;
    return true;
}

bool Galaxy::addRoute(Route route) {
    if (routeIndex_.contains(route.id) || !planets_.contains(route.from) ||
        !planets_.contains(route.to) || !validRoute(route)) return false;
    const auto index = static_cast<std::uint32_t>(routeStore_.size());
    const std::uint32_t from = planetIndex_.at(route.from), to = planetIndex_.at(route.to);
    adjacency_[route.from].push_back(route.id);
    out_[from].push_back({index, to});
    in_[to].push_back({index, from});
    routeIndex_.emplace(route.id, index);
    routeStore_.push_back(std::move(route));
    routeChanged(nullptr, routeStore_.back());
    return true;
}

bool Galaxy::setRouteAvailability(Id routeId, bool available) {
    const auto it = routeIndex_.find(routeId);
    if (it == routeIndex_.end()) return false;
    Route& route = routeStore_[it->second];
    if (route.available != available) {
        route.available = available;
        ++route.version;
        refreshEdgeCost(it->second);
    }
    return true;
}

bool Galaxy::updateRoute(Id routeId, const Route& replacement) {
    const auto it = routeIndex_.find(routeId);
    if (it == routeIndex_.end()) return false;
    Route& route = routeStore_[it->second];
    if (replacement.id != routeId || replacement.from != route.from ||
        replacement.to != route.to || !validRoute(replacement)) return false;
    Route updated = replacement;
    updated.version = route.version + 1;
    const Route before = route;
    route = std::move(updated);
    routeChanged(&before, route);
    return true;
}

const Planet* Galaxy::findPlanet(Id id) const {
    const auto it = planets_.find(id);
    return it == planets_.end() ? nullptr : &it->second;
}

const Route* Galaxy::findRoute(Id id) const {
    const auto it = routeIndex_.find(id);
    return it == routeIndex_.end() ? nullptr : &routeStore_[it->second];
}

const std::vector<Id>& Galaxy::outgoingRoutes(Id planetId) const {
    static const std::vector<Id> empty;
    const auto it = adjacency_.find(planetId);
    return it == adjacency_.end() ? empty : it->second;
}

std::vector<Id> Galaxy::planetIds() const {
    std::vector<Id> ids = planetIdAt_;
    std::sort(ids.begin(), ids.end());
    return ids;
}

RouteSearchResult Galaxy::shortestRoute(
    Id source, Id destination, const RouteWeights& weights,
    const std::unordered_map<Id, double>* remainingCapacity,
    double requiredCapacity, SearchBudget* budget) const {
    RouteSearchResult result;
    if (!std::isfinite(requiredCapacity) || requiredCapacity < 0.0) return result;
    if (!validWeights(weights)) return result;
    const auto sourceIt = planetIndex_.find(source), destinationIt = planetIndex_.find(destination);
    if (sourceIt == planetIndex_.end() || destinationIt == planetIndex_.end()) return result;
    if (source == destination) {
        RoutePlan plan;
        plan.weightedCost = 0.0;
        result.plan = plan;
        return result;
    }
    if (remainingCapacity && remainingCapacity->empty()) remainingCapacity = nullptr;
    const std::uint32_t from = sourceIt->second, target = destinationIt->second;

    // A*: priority = cost so far + a lower bound on the remaining cost. Both
    // bounds (Euclidean and landmark) are admissible and consistent, so the
    // first time the destination is popped its cost is optimal.
    const bool guided = planning_.routeSearch != RouteSearch::Dijkstra;
    const double ratio = guided ? heuristicRatio(weights) : 0.0;
    const LandmarkTable* table =
        planning_.routeSearch == RouteSearch::Landmarks ? &landmarkTable(weights) : nullptr;
    auto bound = [&](std::uint32_t planet) {
        return guided ? indexBound(planet, target, ratio, table) : 0.0;
    };
    const double* costs = edgeCostTable(weights);
    struct QueueItem { double priority; double cost; std::uint32_t planet; };
    struct Greater { bool operator()(const QueueItem& a, const QueueItem& b) const {
        return a.priority > b.priority;
    }};
    std::vector<QueueItem> storage;
    storage.reserve(256);
    MinQueue<QueueItem, Greater> queue(Greater{}, std::move(storage));
    // Per reached location: best known cost and the route that reached it.
    ScratchLease state(scratch_, planetIdAt_.size());
    auto& cost = state->cost;
    auto& via = state->via;
    auto& h = state->bound;
    state.touch(from);
    cost[from] = 0.0;
    h[from] = bound(from);
    queue.push({h[from], 0.0, from});

    while (!queue.empty()) {
        if (budget && !budget->node()) return result;
        const auto [priority, here, current] = queue.top();
        (void)priority;
        queue.pop();
        if (here > cost[current]) continue;
        ++result.nodesExplored;
        if (current == target) break;
        for (const Edge& edge : out_[current]) {
            double weight;
            if (costs) {
                weight = costs[edge.route];
                if (!(weight < kInfinity)) continue; // Unavailable or invalid.
            } else {
                const Route& route = routeStore_[edge.route];
                if (!route.available) continue;
                weight = edgeCost(route, weights);
                if (!std::isfinite(weight) || weight < 0.0) continue;
            }
            const double candidate = here + weight;
            // Cheap test first: an edge that cannot improve its endpoint is
            // skipped before the route record and the residual-capacity hash
            // lookup are read (same result: a skipped edge changes nothing).
            if (state.seen(edge.other) && !(candidate < cost[edge.other])) continue;
            const Route& route = routeStore_[edge.route];
            const double routeCapacity = capacityOf(route, remainingCapacity);
            if (!std::isfinite(routeCapacity) ||
                routeCapacity + 1e-10 < requiredCapacity) continue;
            const bool fresh = state.touch(edge.other);
            if (fresh) h[edge.other] = bound(edge.other);
            if (fresh || candidate < cost[edge.other]) {
                cost[edge.other] = candidate;
                via[edge.other] = edge.route;
                queue.push({candidate + h[edge.other], candidate, edge.other});
            }
        }
    }

    if (!state.seen(target)) return result;
    RoutePlan plan;
    plan.weightedCost = cost[target];
    plan.nodesExplored = result.nodesExplored;
    for (std::uint32_t current = target; current != from;) {
        if (via[current] == kNone) return result;
        const Route& route = routeStore_[via[current]];
        addToPlan(plan, route);
        current = planetIndex_.at(route.from);
    }
    std::reverse(plan.routeIds.begin(), plan.routeIds.end());
    result.plan = std::move(plan);
    return result;
}

// Reverse Dijkstra over available routes toward `target`, on scratch arrays.
// onSettle(index, node) is called once per settled location; true stops.
template <class OnSettle>
void Galaxy::reverseSearch(std::uint32_t target, const RouteWeights& weights, double maxHours,
                           SearchBudget* budget, Scratch& state, std::uint64_t& explored,
                           OnSettle&& onSettle) const {
    using Node = ReverseRouteTree::Node;
    if (state.node.size() < state.stamp.size()) state.node.resize(state.stamp.size());
    const std::uint32_t generation = state.generation;
    auto touch = [&](std::uint32_t i) {
        if (state.stamp[i] == generation) return false;
        state.stamp[i] = generation;
        state.node[i] = Node{};
        return true;
    };
    const double* costs = edgeCostTable(weights);
    struct QueueItem { double cost; std::uint32_t planet; };
    struct Greater { bool operator()(const QueueItem& a, const QueueItem& b) const {
        return a.cost > b.cost;
    }};
    std::vector<QueueItem> storage;
    storage.reserve(256);
    MinQueue<QueueItem, Greater> queue(Greater{}, std::move(storage));
    touch(target);
    queue.push({0.0, target});
    while (!queue.empty()) {
        if (budget && !budget->node()) break;
        const auto [cost, current] = queue.top();
        queue.pop();
        Node& here = state.node[current];
        if (here.settled || cost > here.cost) continue;
        here.settled = true;
        ++explored;
        const Node snapshot = here;
        if (onSettle(current, snapshot)) break;
        for (const Edge& edge : in_[current]) {
            double weight;
            if (costs) {
                weight = costs[edge.route];
                if (!(weight < kInfinity)) continue; // Unavailable or invalid.
            } else {
                const Route& route = routeStore_[edge.route];
                if (!route.available) continue;
                weight = edgeCost(route, weights);
                if (!std::isfinite(weight) || weight < 0.0) continue;
            }
            const double candidate = cost + weight;
            // A settled or no-better location is skipped before the route
            // record is read (the update below would not happen anyway).
            if (state.stamp[edge.other] == generation &&
                (state.node[edge.other].settled || !(candidate < state.node[edge.other].cost))) continue;
            const Route& route = routeStore_[edge.route];
            const double hours = snapshot.hours + route.travelHours;
            if (hours > maxHours) continue; // Deadline pruning.
            const bool fresh = touch(edge.other);
            Node& next = state.node[edge.other];
            if (fresh || (!next.settled && candidate < next.cost)) {
                next = {candidate, hours, snapshot.fuel + route.fuelCost,
                        snapshot.reliability * route.reliability,
                        std::min(snapshot.bottleneck, route.capacity), route.id, false,
                        snapshot.delayHours + route.travelHours * route.maxDelayFraction};
                queue.push({candidate, edge.other});
            }
        }
    }
}

ReverseRouteTree Galaxy::reverseShortestTree(
    Id target, const RouteWeights& weights, double maxHours,
    SearchBudget* budget,
    const std::function<bool(Id, const ReverseRouteTree::Node&)>& onSettle) const {
    ReverseRouteTree tree;
    tree.target = target;
    if (!validWeights(weights)) return tree;
    const auto targetIt = planetIndex_.find(target);
    if (targetIt == planetIndex_.end() || std::isnan(maxHours) || maxHours < 0.0) return tree;
    // Only settled locations are stored: planToTarget needs nothing else.
    ScratchLease state(scratch_, planetIdAt_.size());
    reverseSearch(targetIt->second, weights, maxHours, budget, *state, tree.nodesExplored,
        [&](std::uint32_t index, const ReverseRouteTree::Node& node) {
            const Id id = planetIdAt_[index];
            tree.nodes.emplace(id, node);
            return onSettle(id, node);
        });
    return tree;
}

std::optional<RoutePlan> Galaxy::planToTarget(const ReverseRouteTree& tree, Id from) const {
    const auto known = tree.nodes.find(from);
    if (known == tree.nodes.end() || !known->second.settled) return std::nullopt;
    RoutePlan plan;
    plan.weightedCost = known->second.cost;
    Id current = from;
    std::size_t steps = 0;
    while (current != tree.target) {
        const auto node = tree.nodes.find(current);
        if (node == tree.nodes.end() || ++steps > tree.nodes.size()) return std::nullopt;
        const Route* route = findRoute(node->second.nextRoute);
        if (!route) return std::nullopt;
        addToPlan(plan, *route);
        current = route->to;
    }
    return plan;
}

namespace {
constexpr std::size_t kEdgeTableUses = 8, kEdgeTableWeights = 8;
double tableCost(const Route& route, const RouteWeights& weights) {
    if (!route.available) return kInfinity;
    const double weight = edgeCost(route, weights);
    return std::isfinite(weight) && weight >= 0.0 ? weight : kInfinity;
}
} // namespace

const double* Galaxy::edgeCostTable(const RouteWeights& weights) const {
    for (auto& table : edgeCosts_) {
        if (!sameWeights(table.weights, weights)) continue;
        if (table.cost.empty() && ++table.uses >= kEdgeTableUses) {
            table.cost.resize(routeStore_.size());
            for (std::size_t i = 0; i < routeStore_.size(); ++i) table.cost[i] = tableCost(routeStore_[i], weights);
        }
        return table.cost.empty() ? nullptr : table.cost.data();
    }
    // Only a few weight vectors are tracked: per-speed vectors of the
    // all-ships variant would otherwise fill memory with one-off tables.
    if (edgeCosts_.size() < kEdgeTableWeights) edgeCosts_.push_back({weights, 1, {}});
    return nullptr;
}

void Galaxy::refreshEdgeCost(std::uint32_t index) {
    for (auto& table : edgeCosts_) {
        if (table.cost.empty()) continue;
        if (table.cost.size() <= index) table.cost.resize(index + 1, kInfinity);
        table.cost[index] = tableCost(routeStore_[index], table.weights);
    }
}

void Galaxy::routeChanged(const Route* before, const Route& after) {
    refreshEdgeCost(routeIndex_.at(after.id));
    lowerRatios(after);
    // Landmark distances stay lower bounds when a route gets dearer or becomes
    // unavailable (tables ignore availability). A cheaper or new route can
    // shorten true distances, so drop the tables; they are rebuilt on demand.
    if (landmarks_.empty()) return;
    if (!before || before->from != after.from || before->to != after.to) { landmarks_.clear(); return; }
    for (const auto& table : landmarks_)
        if (edgeCost(after, table.weights) < edgeCost(*before, table.weights)) { landmarks_.clear(); return; }
}

// Full Dijkstra over every route (availability ignored), indexed by planet.
// The result is the minimum over all relaxations, so it does not depend on
// the order in which equal-cost locations leave the queue.
std::vector<double> Galaxy::allDistances(std::uint32_t root, const RouteWeights& weights,
                                         bool reverse) const {
    std::vector<double> distance(planetIdAt_.size(), kInfinity);
    using Item = std::pair<double, std::uint32_t>;
    MinQueue<Item, std::greater<Item>> queue;
    distance[root] = 0.0;
    queue.push({0.0, root});
    while (!queue.empty()) {
        const auto [cost, current] = queue.top();
        queue.pop();
        if (cost > distance[current]) continue;
        for (const Edge& edge : reverse ? in_[current] : out_[current]) {
            const double candidate = cost + edgeCost(routeStore_[edge.route], weights);
            double& known = distance[edge.other];
            if (candidate < known) { known = candidate; queue.push({candidate, edge.other}); }
        }
    }
    return distance;
}

// Landmarks by farthest-point selection: the first is the location farthest
// from the smallest ID, each next maximizes its smallest distance to the
// landmarks chosen so far (ties go to the smaller ID). Tables cover every
// route, available or not.
const Galaxy::LandmarkTable& Galaxy::landmarkTable(const RouteWeights& weights) const {
    for (const auto& table : landmarks_)
        if (sameWeights(table.weights, weights)) return table;
    LandmarkTable table;
    table.weights = weights;
    table.size = planetIdAt_.size();
    std::vector<std::uint32_t> order(table.size); // Planet indices by ascending ID.
    std::iota(order.begin(), order.end(), 0u);
    std::sort(order.begin(), order.end(),
              [&](std::uint32_t a, std::uint32_t b) { return planetIdAt_[a] < planetIdAt_[b]; });
    std::vector<double> nearest(table.size, kInfinity);
    std::uint32_t next = order.empty() ? 0 : order.front();
    const std::size_t count = std::min(planning_.landmarks, table.size);
    std::vector<std::vector<double>> fromLandmark, toLandmark;
    for (std::size_t k = 0; k < count; ++k) {
        if (k == 0) { // Farthest reachable location from the first ID.
            const auto start = allDistances(next, weights, false);
            double best = -1;
            for (const std::uint32_t i : order)
                if (std::isfinite(start[i]) && start[i] > best) { best = start[i]; next = i; }
        }
        fromLandmark.push_back(allDistances(next, weights, false));
        toLandmark.push_back(allDistances(next, weights, true));
        double best = -1; std::uint32_t chosen = 0;
        for (const std::uint32_t i : order) {
            const double d = fromLandmark.back()[i];
            if (std::isfinite(d)) nearest[i] = std::min(nearest[i], d);
            if (std::isfinite(nearest[i]) && nearest[i] > best) { best = nearest[i]; chosen = i; }
        }
        if (best <= 0) break;
        next = chosen;
    }
    table.count = fromLandmark.size();
    table.distances.resize(table.size * 2 * table.count);
    for (std::size_t v = 0; v < table.size; ++v)
        for (std::size_t k = 0; k < table.count; ++k) {
            table.distances[(v * table.count + k) * 2] = fromLandmark[k][v];
            table.distances[(v * table.count + k) * 2 + 1] = toLandmark[k][v];
        }
    landmarks_.push_back(std::move(table));
    return landmarks_.back();
}

// Euclidean bound (see heuristicRatio) and, with a landmark table, the ALT
// bound: by the triangle inequality d(v,t) >= d(v,L) - d(t,L) and
// d(v,t) >= d(L,t) - d(L,v) for every landmark L. Tables use all routes, so
// they underestimate distances in any subgraph (unavailable routes, residual
// capacity filters). The maximum of admissible, consistent bounds is both.
double Galaxy::indexBound(std::uint32_t v, std::uint32_t t, double ratio,
                          const LandmarkTable* table) const {
    double bound = 0.0;
    if (ratio > 0.0) bound = ratio * std::hypot(planetX_[v] - planetX_[t], planetY_[v] - planetY_[t]);
    if (!table || v >= table->size || t >= table->size) return bound; // Added after the tables.
    const double* atV = table->distances.data() + std::size_t(v) * 2 * table->count;
    const double* atT = table->distances.data() + std::size_t(t) * 2 * table->count;
    for (std::size_t k = 0; k < table->count; ++k) {
        const double lv = atV[2 * k], vl = atV[2 * k + 1], lt = atT[2 * k], tl = atT[2 * k + 1];
        if (std::isfinite(vl) && std::isfinite(tl)) bound = std::max(bound, vl - tl);
        if (std::isfinite(lt) && std::isfinite(lv)) bound = std::max(bound, lt - lv);
    }
    return bound;
}

double Galaxy::costLowerBound(Id from, Id to, const RouteWeights& weights) const {
    const auto v = planetIndex_.find(from), t = planetIndex_.find(to);
    if (v == planetIndex_.end() || t == planetIndex_.end()) return 0.0;
    const LandmarkTable* table =
        planning_.routeSearch == RouteSearch::Landmarks ? &landmarkTable(weights) : nullptr;
    return indexBound(v->second, t->second, heuristicRatio(weights), table);
}

void Galaxy::lowerRatios(const Route& route) {
    for (auto& [weights, ratio] : ratioCache_) ratio = std::min(ratio, routeRatio(route, weights));
}

double Galaxy::routeRatio(const Route& route, const RouteWeights& weights) const {
    const Planet& from = planets_.at(route.from);
    const Planet& to = planets_.at(route.to);
    const double length = std::hypot(from.x - to.x, from.y - to.y);
    if (!(length > 0.0)) return kInfinity;
    return edgeCost(route, weights) / length;
}

// For every route e=(u,v), edgeCost(e) >= ratio * |uv|. Along any path from v
// to t the straight-line lengths sum to at least |vt| (triangle inequality),
// so ratio * |vt| never overestimates the remaining cost (admissible), and
// h(u) <= c(u,v) + h(v) (consistent). Routes of zero length impose nothing.
// Route updates only lower the cached ratio (never raise it), so the bound
// stays a valid lower bound after costs change; unavailable or removed
// routes can only make true costs larger.
double Galaxy::heuristicRatio(const RouteWeights& weights) const {
    for (const auto& [cached, ratio] : ratioCache_)
        if (sameWeights(cached, weights)) return ratio;
    double ratio = kInfinity;
    bool anyLength = false;
    for (const Route& route : routeStore_) {
        const double value = routeRatio(route, weights);
        if (std::isfinite(value)) anyLength = true;
        ratio = std::min(ratio, value);
    }
    if (!anyLength || !std::isfinite(ratio) || ratio < 0.0) ratio = 0.0;
    ratioCache_.emplace_back(weights, ratio);
    return ratio;
}

ParetoSearchResult Galaxy::constrainedRoute(
    Id source, Id destination, const RouteWeights& weights,
    double maxRobustHours, double minReliability,
    const std::unordered_map<Id, double>* remainingCapacity,
    double requiredCapacity, SearchBudget* budget) const {
    ParetoSearchResult result;
    if (!validWeights(weights)) return result;
    const auto sourceIt = planetIndex_.find(source), destinationIt = planetIndex_.find(destination);
    if (sourceIt == planetIndex_.end() || destinationIt == planetIndex_.end() ||
        std::isnan(maxRobustHours) || std::isnan(minReliability) ||
        !std::isfinite(requiredCapacity) || requiredCapacity < 0.0) return result;
    if (remainingCapacity && remainingCapacity->empty()) remainingCapacity = nullptr;
    // Shortcut: if the scalar-cheapest path already meets both limits it is
    // also the cheapest feasible path (the constraints only remove paths).
    {
        auto plain = shortestRoute(source, destination, weights, remainingCapacity,
                                   requiredCapacity, budget);
        result.nodesExplored += plain.nodesExplored;
        if (!plain.plan) return result; // No capacity-feasible path at all.
        if (plain.plan->travelHours + planning_.robustness * plain.plan->delayHours <= maxRobustHours &&
            plain.plan->reliability >= minReliability) {
            result.plan = std::move(plain.plan);
            return result;
        }
    }
    const std::uint32_t from = sourceIt->second, target = destinationIt->second;
    const std::size_t locations = planetIdAt_.size();
    // Two reverse Dijkstras from the destination give, for every location, the
    // least raw hours and the least weighted cost still needed. Labels that
    // cannot reach the destination within the hour limit are pruned;
    // cost-to-go orders the queue (A*), so the first destination label popped
    // is still the cheapest feasible one. Settled values go to cost[].
    ScratchLease hours(scratch_, locations), costs(scratch_, locations), fronts(scratch_, locations);
    auto fill = [&](const ScratchLease& into, const RouteWeights& w, double maxHours, bool useHours) {
        ScratchLease work(scratch_, locations);
        reverseSearch(target, w, maxHours, budget, *work, result.nodesExplored,
            [&](std::uint32_t index, const ReverseRouteTree::Node& node) {
                into.touch(index);
                into->cost[index] = useHours ? node.hours : node.cost;
                return false;
            });
    };
    fill(hours, RouteWeights{.time = 1.0}, maxRobustHours, true);
    fill(costs, weights, kInfinity, false);
    if (!hours.seen(from) || !costs.seen(from)) return result;
    const double robustness = planning_.robustness;
    const std::size_t cap = std::max<std::size_t>(1, planning_.paretoLabels);
    struct Label {
        double cost, hours, reliability;
        std::uint32_t node, route;
        std::size_t parent;
        bool dominated;
    };
    std::vector<Label> labels;
    // Nondominated labels per location, reset on first touch.
    auto& frontOf = fronts->front;
    if (frontOf.size() < locations) frontOf.resize(locations);
    auto front = [&](std::uint32_t i) -> std::vector<std::uint32_t>& {
        if (fronts.touch(i)) frontOf[i].clear();
        return frontOf[i];
    };
    struct QueueItem { double priority; std::size_t label; };
    struct Greater { bool operator()(const QueueItem& a, const QueueItem& b) const {
        return a.priority > b.priority;
    }};
    MinQueue<QueueItem, Greater> queue;
    constexpr std::size_t none = std::numeric_limits<std::size_t>::max();
    labels.push_back({0.0, 0.0, 1.0, from, kNone, none, false});
    front(from).push_back(0);
    queue.push({costs->cost[from], 0});
    ++result.labelsCreated;
    std::size_t found = none;
    while (!queue.empty()) {
        if (budget && !budget->node()) return result;
        const auto [priority, index] = queue.top();
        (void)priority;
        queue.pop();
        if (labels[index].dominated) continue;
        ++result.nodesExplored;
        // Labels leave the queue in nondecreasing cost + cost-to-go (a
        // consistent bound) and every stored label already satisfies both
        // limits, so the first destination label is the cheapest feasible
        // path (unless the label cap discarded a better one).
        if (labels[index].node == target) { found = index; break; }
        const Label here = labels[index];
        for (const Edge& edge : out_[here.node]) {
            const Route& route = routeStore_[edge.route];
            if (!route.available) continue;
            const double routeCapacity = capacityOf(route, remainingCapacity);
            if (!std::isfinite(routeCapacity) || routeCapacity + 1e-10 < requiredCapacity) continue;
            const double weight = edgeCost(route, weights);
            if (!std::isfinite(weight) || weight < 0.0) continue;
            const Label next{here.cost + weight,
                here.hours + route.travelHours * (1.0 + robustness * route.maxDelayFraction),
                here.reliability * route.reliability, edge.other, edge.route,
                static_cast<std::size_t>(index), false};
            // Resource pruning: hours only grow and reliability only falls;
            // also drop labels that cannot reach the destination in time.
            if (!hours.seen(edge.other) || !costs.seen(edge.other) ||
                next.hours + hours->cost[edge.other] > maxRobustHours ||
                next.reliability < minReliability) continue;
            auto& existing = front(edge.other);
            bool dominated = false;
            for (const std::uint32_t other : existing) {
                const Label& o = labels[other];
                if (o.cost <= next.cost && o.hours <= next.hours && o.reliability >= next.reliability) {
                    dominated = true; break;
                }
            }
            if (dominated) { ++result.labelsDominated; continue; }
            std::erase_if(existing, [&](std::uint32_t other) {
                Label& o = labels[other];
                if (next.cost <= o.cost && next.hours <= o.hours && next.reliability >= o.reliability) {
                    o.dominated = true; ++result.labelsDominated; return true;
                }
                return false;
            });
            if (existing.size() >= cap) {
                // Full front: keep the cheaper label (the objective is cost),
                // evicting the costliest one. Optimality is no longer certain.
                result.truncated = true;
                auto worst = std::max_element(existing.begin(), existing.end(),
                    [&](std::uint32_t a, std::uint32_t b) { return labels[a].cost < labels[b].cost; });
                if (labels[*worst].cost <= next.cost) continue;
                labels[*worst].dominated = true;
                existing.erase(worst);
            }
            labels.push_back(next);
            existing.push_back(static_cast<std::uint32_t>(labels.size() - 1));
            queue.push({next.cost + costs->cost[edge.other], labels.size() - 1});
            ++result.labelsCreated;
        }
    }
    if (found == none) return result;
    RoutePlan plan;
    plan.weightedCost = labels[found].cost;
    plan.nodesExplored = result.nodesExplored;
    for (std::size_t at = found; labels[at].parent != none; at = labels[at].parent)
        addToPlan(plan, routeStore_[labels[at].route]);
    std::reverse(plan.routeIds.begin(), plan.routeIds.end());
    result.plan = std::move(plan);
    return result;
}

} // namespace chronos
