# Selective planner — 30 November 2026

The new selective method protects donor reserves, prioritizes weighted mission
utility and recipient deficits, and evaluates proposed schedules against an
explicit no-action quality reference. Future events remain hidden from initial
evaluation. No-action is a valid candidate, not a claimed successful delivery.

Single-run quality comparison on the same seed-42 input, horizon 240, two million
queue pops, 10,000 candidate checks and **eight candidate ships for both methods**:

| Size | Deadline greedy Q | Selective Q | Greedy completed | Selective completed |
|---|---:|---:|---:|---:|
| Small | 60.734 | 62.275 | 36 | 31 |
| Medium | 64.586 | 64.422 | 449 | 408 |
| Large | 56.351 | 59.308 | 1,142 | 1,173 |
| Extreme | 53.761 | 55.460 | 1,112 | 0 |

Raw timings, memory, search counts and outcomes are in
[selective-comparison.csv](selective-comparison.csv). These were development
measurements, one process per case, with background activity uncontrolled; they
do not establish timing improvements. The original 65-run matrix remains evidence
for its recorded earlier source snapshot, not a benchmark of this added method.

Small quality improves despite fewer completions, and Large gains both quality
and completed jobs. Medium loses some quality. Extreme rejects the attempted
plan because its transport/resource effects score below no-action. This improves
the defined score but supplies no missions; it does **not** resolve Extreme service
coverage. Better scalable admission/routing and score sensitivity remain useful
future improvements.

Verification: the new C++ suite checks useful delivery, donor protection,
no-action quality retention, budget exhaustion and full mission accounting.
All four CLI integration suites passed against the new executable.
The preceding 19-group suite is documented separately; it is not silently
relabelled as a full rerun of every old binary after this addition.
