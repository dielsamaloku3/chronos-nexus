# Chronos Nexus requirements checklist

Source: professor's full problem description supplied in this conversation.
A requirement is complete only when its implementation, relevant tests, and
report evidence have been verified. Partial demos do not establish full coverage.
All boxes below remain open until the complete requirement has been audited.

## Core requirements

- [ ] 1. Large weighted dynamic graph with efficient storage and updates.
- [ ] 2. Model planets, colonies, stations, spacecraft, resources, routes, missions, events.
- [ ] 3. Efficient routing between locations.
- [ ] 4. Simultaneous distance, fuel, time, risk, reliability objectives.
- [ ] 5. Allocate limited resources among competing settlements.
- [ ] 6. Schedule spacecraft and missions respecting capacity, availability, priority, deadlines.
- [ ] 7. Choose infrastructure within a construction budget.
- [ ] 8. Handle changes to routes, resources, spacecraft, and missions.
- [ ] 9. Detect decisions invalidated by events.
- [ ] 10. Recompute affected decisions and preserve valid decisions.
- [ ] 11. Predict shortages and proactively schedule prevention.
- [ ] 12. Model route failure probabilities and variable travel times.
- [ ] 13. Implement at least three fundamentally different meaningful techniques.
- [ ] 14. Design or significantly modify at least one algorithm; document the contribution.
- [ ] 15. Analyze theoretical time and space complexity.
- [ ] 16. Run experiments on increasing dataset sizes.
- [ ] 17. Implement and measure pruning, approximation, or search reduction.
- [ ] 18. Respect predefined computation time and memory budgets.

## Model completeness

- [ ] Routes: distance, travel time, fuel, risk, capacity, reliability/failure, availability.
- [ ] Planets: population, production, consumption, storage, technology, defense, importance, location.
- [ ] Resources: food, water, energy, fuel, medicine, rare minerals, construction materials.
- [ ] Spacecraft: location, cargo/fuel capacity, current fuel, speed, availability, reliability, operating cost.
- [ ] Missions: origin, destination, resource and amount, deadline, priority, importance, required capabilities.
- [ ] Infrastructure: cost, construction time, resource/population/energy impacts, strategic value.
- [ ] State: consistent inventory, reservations, spacecraft timelines, operational constraints.
- [ ] Units and assumptions documented, including capacity windows and probability assumptions.

## Planning and events

- [ ] Allocation objective includes transportation, shortage penalties, risk, waste.
- [ ] Mission-dependent routing weights justified and evaluated.
- [ ] Missions can be assigned, delayed, or prioritized under feasible constraints.
- [ ] Infrastructure selection optimizes justified benefit within budget.
- [ ] Civilization objective defines exact components, normalization, and justified weights.
- [ ] Wormhole collapse and route closure.
- [ ] Pirate blockade.
- [ ] Spacecraft destruction and mechanical failure.
- [ ] Emergency medical supply request.
- [ ] Production decline, including the example 60 percent decline.
- [ ] New colony and population growth.
- [ ] Temporary resource unavailability.
- [ ] New urgent mission and increased route danger.
- [ ] Event time, affected object, severity, and event processing.
- [ ] Dependency structures and cascading invalidation across ship schedules.
- [ ] Release and restore reservations consistently when replanning.
- [ ] Explain which decisions survive, which change, and update complexity.
- [ ] Prediction includes stock evolution and scheduled deliveries.
- [ ] Uncertainty influences route and assignment decisions.

## Algorithms and report evidence

- [ ] Core algorithms implemented by students rather than delegated to optimization libraries.
- [ ] Formal definition, assumptions, mathematical formulation.
- [ ] Data structures, algorithm designs, pseudocode.
- [ ] Correctness arguments where formal guarantees apply.
- [ ] For heuristics: guarantees, assumptions, motivation, failure cases.
- [ ] Identify NP-hard components and justify exact/approximate choices.
- [ ] Best, average where meaningful, worst time and space bounds for major algorithms.
- [ ] Distinguish measured behavior from theoretical complexity.
- [ ] Establish reproducible baselines and controlled comparisons.
- [ ] Measure effectiveness of pruning and heuristics with comparable unpruned baselines.
- [ ] Worst-case behavior and scalability analysis.
- [ ] Results, tables, graphs, limitations, conclusions in GitHub README.

## Input and output

- [ ] Input covers graph, coordinates, wormholes, planets, resources, spacecraft, missions, infrastructure, events.
- [ ] Input validation and documented schema; hidden evaluation format adapted when provided.
- [ ] Output civilization plan, assignments, allocations, schedule, routes, infrastructure choices.
- [ ] Output predicted shortages, replanning decisions, overall score, detailed statistics.
- [ ] Distinguish planned deliveries from completed deliveries and mission outcomes.

## Required performance statistics

- [ ] Civilization score and population survival rate.
- [ ] Delivered resources, shortages, waste.
- [ ] Completed and failed missions.
- [ ] Total distance, fuel, transportation cost, risk.
- [ ] Graph nodes, candidate solutions, states explored.
- [ ] Search-space reduction percentage with defined denominator.
- [ ] Events handled and average replanning time.
- [ ] Total execution time and peak memory.

## Dataset and evaluation requirements

- [ ] Small: 100 planets, 500 routes, 50 missions.
- [ ] Medium: 1,000 planets, 10,000 routes, 500 missions.
- [ ] Large: 10,000 planets, 100,000 routes, 5,000 missions.
- [ ] Extreme: 100,000+ planets, 1,000,000+ routes, 50,000+ missions.
- [ ] Repeatable seeds, documented hardware/configuration, repeated measurements.
- [ ] Compare quality, runtime, memory, event handling, replanning.
- [ ] Prepare for unseen topology, unknown future events, and equal computation budgets.
- [ ] Adapt to official scoring coefficients when supplied.
- [ ] Kaggle dataset selection, license, citation, preprocessing, and mapping if used.
      Kaggle was mentioned verbally; the supplied written specification does not mandate it.

## Advanced challenges included in the requested full scope

- [ ] Meta-optimization selects algorithms by size, urgency, budget, uncertainty, and quality needs.
- [ ] Hybrid optimization combines techniques with constraint repair.
- [ ] Compare hybrid quality, runtime, memory, convergence, and states against baselines.

## Delivery

- [ ] Complete modular source code.
- [ ] Build and execution instructions verified from a clean checkout.
- [ ] Meaningful automated tests, including edge cases and regressions.
- [ ] Complete technical report in README.
- [ ] Reproducible experimental evaluation and results.
- [ ] Final audit of every requirement and evidence.
- [ ] Git author name dielsamaloku3; preserve user's configured email.
