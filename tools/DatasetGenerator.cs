using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;

// Written in C# 5 syntax so Windows PowerShell 5.1 (Add-Type) can compile it.
public static class ChronosDatasets
{
    private static readonly CultureInfo Invariant = CultureInfo.InvariantCulture;

    private static readonly string[] ExtraResources =
        { "Water", "Energy", "Fuel", "Medicine", "RareMinerals", "ConstructionMaterials" };

    public static void Write(string directory, int planets, int routes, int missions, int seed, string topology)
    {
        Write(directory, planets, routes, missions, seed, topology, "basic");
    }

    // content "basic": Food only, identical ships, no events; byte-identical to
    // the inputs of the documented experiments. content "full" keeps every
    // basic draw (same graph, origins, amounts, ship locations) and adds, from a
    // separate random stream: seven resources, location metadata, mixed cargo,
    // heterogeneous ships with capabilities, wormholes, facilities and the
    // twelve dynamic event families of the specification.
    public static void Write(string directory, int planets, int routes, int missions, int seed, string topology, string content)
    {
        if (topology != "ring" && topology != "random" && topology != "hub" && topology != "disconnected")
            throw new ArgumentException("Unknown topology");
        if (content != "basic" && content != "full")
            throw new ArgumentException("Unknown content");
        bool full = content == "full";
        Directory.CreateDirectory(directory);
        var random = new Random(seed);
        var extra = new Random(unchecked(seed * 7919 + 17));
        int ships = Math.Max(2, missions / 5);
        var populations = new int[planets + 1];
        using (var locations = Open(directory, "planets.csv"))
        {
            locations.WriteLine("id,name,population,strategic_importance,food,storage,production_per_day,consumption_per_day");
            for (int id = 1; id <= planets; id++)
            {
                // Arguments are evaluated left to right, matching the original
                // interpolated string, so seeded output is unchanged.
                int population = random.Next(1000, 1000000), importance = random.Next(1, 11), food = random.Next(50, 3000);
                int production = random.Next(20, 201), consumption = random.Next(20, 201);
                populations[id] = population;
                locations.WriteLine(string.Format(Invariant, "{0},Planet-{0},{1},{2},{3},3000,{4},{5}",
                    id, population, importance, food, production, consumption));
            }
        }
        using (var links = Open(directory, "routes.csv"))
        {
            links.WriteLine("id,from,to,distance,travel_hours,fuel,risk,capacity,reliability");
            for (int index = 0; index < routes; index++)
            {
                int from = 1 + index % planets;
                int offset = 1 + index / planets;
                int to = 1 + (from - 1 + offset) % planets;
                if (topology == "random" && index >= planets) {
                    from = random.Next(1, planets + 1);
                    to = 1 + (from - 1 + random.Next(1, planets)) % planets;
                } else if (topology == "hub" && index < 2 * (planets - 1)) {
                    int leaf = 2 + index / 2;
                    from = index % 2 == 0 ? 1 : leaf;
                    to = index % 2 == 0 ? leaf : 1;
                } else if (topology == "disconnected") {
                    int half = planets / 2;
                    int start = from <= half ? 0 : half;
                    to = start + 1 + (from - start - 1 + 1 + index / planets % (half - 1)) % half;
                }
                int distance = random.Next(5, 101);
                double risk = random.Next(1, 21) / 100.0;
                int capacity = random.Next(100, 1001);
                double reliability = random.Next(95, 101) / 100.0;
                links.WriteLine(string.Format(Invariant, "{0},{1},{2},{3},{4:0.0},{5:0.0},{6:0.00},{7},{8:0.00}",
                    index + 1, from, to, distance, distance / 5.0, distance / 2.0, risk, capacity, reliability));
            }
        }
        var medicalMissions = new List<int>();
        using (var jobs = Open(directory, "missions.csv"))
        {
            jobs.WriteLine("id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability");
            for (int id = 1; id <= missions; id++)
            {
                int origin = random.Next(1, planets + 1);
                int offset = random.Next(1, Math.Min(planets, 12));
                int destination = 1 + (origin - 1 + offset) % planets;
                int amount = random.Next(1, 101), deadline = random.Next(24, 169);
                int priority = random.Next(1, 11), importance = random.Next(1, 11);
                string cargo = "Food";
                string reliability = "0.80";
                if (full)
                {
                    cargo = CargoType(extra.Next(100));
                    if (cargo == "Medicine")
                    {
                        // Emergency medical supply: short deadline, high
                        // priority, safer route and a medical-capable ship.
                        deadline = Math.Min(deadline, 24 + extra.Next(0, 49));
                        priority = Math.Max(priority, 8);
                        importance = Math.Max(importance, 8);
                        reliability = "0.85";
                        medicalMissions.Add(id);
                    }
                }
                jobs.WriteLine(string.Format(Invariant, "{0},{1},{2},{3},{4},{5},{6},{7},{8}",
                    id, origin, destination, cargo, amount, deadline, priority, importance, reliability));
            }
        }
        var shipClass = new int[ships + 1];
        using (var fleet = Open(directory, "spacecraft.csv"))
        {
            fleet.WriteLine("id,location,cargo_capacity,fuel_capacity,fuel,speed,available_at,reliability,operating_cost_per_hour");
            for (int id = 1; id <= ships; id++)
            {
                int location = random.Next(1, planets + 1);
                if (!full)
                {
                    fleet.WriteLine(string.Format(Invariant, "{0},{1},200,1000,1000,1,0,0.99,2", id, location));
                    continue;
                }
                // 0 standard (60%), 1 fast courier (25%), 2 heavy freighter (15%).
                int roll = extra.Next(100);
                shipClass[id] = roll < 60 ? 0 : roll < 85 ? 1 : 2;
                if (shipClass[id] == 0)
                    fleet.WriteLine(string.Format(Invariant, "{0},{1},200,1000,1000,1,0,0.99,2", id, location));
                else if (shipClass[id] == 1)
                    fleet.WriteLine(string.Format(Invariant, "{0},{1},100,800,800,1.5,0,0.97,4", id, location));
                else
                    fleet.WriteLine(string.Format(Invariant, "{0},{1},400,1500,1500,0.8,0,0.995,3", id, location));
            }
        }
        if (full) WriteFull(directory, planets, routes, missions, ships, shipClass, medicalMissions, populations, extra);
    }

    private static string CargoType(int roll)
    {
        if (roll < 35) return "Food";
        if (roll < 55) return "Water";
        if (roll < 70) return "Energy";
        if (roll < 80) return "Medicine";
        if (roll < 90) return "Fuel";
        if (roll < 95) return "RareMinerals";
        return "ConstructionMaterials";
    }

    private static void WriteFull(string directory, int planets, int routes, int missions, int ships,
                                  int[] shipClass, List<int> medicalMissions, int[] populations, Random r)
    {
        const int Horizon = 240;
        using (var stocks = Open(directory, "resources.csv"))
        {
            stocks.WriteLine("planet,resource,stored,capacity,production_per_day,consumption_per_day");
            for (int id = 1; id <= planets; id++)
                foreach (string resource in ExtraResources)
                {
                    int capacity = resource == "Medicine" ? 500 : 3000;
                    int scale = resource == "Medicine" ? 6 : 1;
                    int stored = r.Next(50 / scale, capacity);
                    int production = r.Next(20 / scale, 201 / scale);
                    int consumption = r.Next(20 / scale, 201 / scale);
                    if (resource == "RareMinerals" && r.Next(100) >= 20) production = 0; // mining worlds only
                    stocks.WriteLine(string.Format(Invariant, "{0},{1},{2},{3},{4},{5}",
                        id, resource, stored, capacity, production, consumption));
                }
        }
        using (var details = Open(directory, "location-details.csv"))
        {
            details.WriteLine("id,kind,x,y,technology,defense");
            for (int id = 1; id <= planets; id++)
            {
                int roll = r.Next(100);
                string kind = roll < 80 ? "planet" : roll < 95 ? "colony" : "station";
                double angle = 2 * Math.PI * (id - 1) / planets;
                details.WriteLine(string.Format(Invariant, "{0},{1},{2:0.00},{3:0.00},{4},{5}",
                    id, kind, 1000 * Math.Cos(angle), 1000 * Math.Sin(angle), r.Next(1, 11), r.Next(1, 11)));
            }
        }
        using (var details = Open(directory, "resource-details.csv"))
        {
            // Life support and medicine matter most for forecast supply priority.
            details.WriteLine("planet,resource,importance");
            for (int id = 1; id <= planets; id++)
            {
                details.WriteLine(string.Format(Invariant, "{0},Food,2", id));
                details.WriteLine(string.Format(Invariant, "{0},Water,2.5", id));
                details.WriteLine(string.Format(Invariant, "{0},Medicine,3", id));
            }
        }
        using (var details = Open(directory, "ship-details.csv"))
        {
            // Bit 1: medical; bit 2: heavy cargo. Fleets group 100 ships each.
            details.WriteLine("id,capabilities,fleet");
            for (int id = 1; id <= ships; id++)
            {
                int capabilities = (shipClass[id] == 2 ? 2 : 0) | (shipClass[id] != 2 && r.Next(100) < 40 ? 1 : 0);
                details.WriteLine(string.Format(Invariant, "{0},{1},{2}", id, capabilities, 1 + (id - 1) / 100));
            }
        }
        using (var details = Open(directory, "mission-details.csv"))
        {
            details.WriteLine("id,required_capabilities");
            foreach (int id in medicalMissions)
                details.WriteLine(string.Format(Invariant, "{0},1", id));
        }
        var wormholes = new List<int>();
        using (var details = Open(directory, "route-details.csv"))
        {
            details.WriteLine("id,wormhole,available");
            for (int id = 1; id <= routes; id++)
                if (r.Next(100) == 0)
                {
                    wormholes.Add(id);
                    details.WriteLine(string.Format(Invariant, "{0},1,1", id));
                }
        }
        int facilities = Math.Max(5, Math.Min(2000, planets / 50));
        string[] types = { "Farm", "WaterPlant", "EnergyPlant", "Hospital", "Factory", "Mine", "ResearchStation", "Spaceport", "DefenseSystem" };
        string[] produces = { "Food", "Water", "Energy", "Medicine", "ConstructionMaterials", "RareMinerals", "Energy", "Fuel", "Energy" };
        using (var options = Open(directory, "facilities.csv"))
        using (var extras = Open(directory, "facility-details.csv"))
        {
            options.WriteLine("id,planet,type,cost,construction_days,resource,production_gain,population_gain,energy_gain,strategic_gain");
            extras.WriteLine("id,technology_gain,defense_gain");
            for (int id = 1; id <= facilities; id++)
            {
                int kind = r.Next(types.Length);
                options.WriteLine(string.Format(Invariant, "{0},{1},{2},{3},{4},{5},{6},{7},{8},{9}",
                    id, r.Next(1, planets + 1), types[kind], r.Next(10, 101), r.Next(1, 8), produces[kind],
                    r.Next(5, 61), kind == 3 ? r.Next(100, 5000) : 0, kind == 2 ? r.Next(10, 80) : 0, r.Next(0, 11)));
                extras.WriteLine(string.Format(Invariant, "{0},{1},{2}",
                    id, kind == 6 ? r.Next(1, 4) : 0, kind == 8 ? r.Next(1, 4) : 0));
            }
        }

        // Dynamic events: k of each family, scaled with size but capped so
        // incremental repair is exercised without dominating run time.
        int k = Math.Max(3, Math.Min(40, planets / 250));
        using (var e = Open(directory, "route-events.csv"))
        {
            e.WriteLine("time_hours,type,route,value");
            for (int i = 0; i < k; i++)
            {
                // 1. Wormhole collapse (permanent).
                if (wormholes.Count > 0)
                    e.WriteLine(string.Format(Invariant, "{0},block,{1},0", r.Next(12, 200), wormholes[r.Next(wormholes.Count)]));
                // 2-3. Major route closure / pirate blockade, lifted later.
                int route = r.Next(1, routes + 1), start = r.Next(12, 160);
                e.WriteLine(string.Format(Invariant, "{0},block,{1},0", start, route));
                e.WriteLine(string.Format(Invariant, "{0},restore,{1},0", start + r.Next(12, 72), route));
                // 11. Route becomes significantly more dangerous.
                e.WriteLine(string.Format(Invariant, "{0},risk,{1},{2:0.00}", r.Next(12, 200), r.Next(1, routes + 1), 0.5 + r.Next(0, 40) / 100.0));
            }
        }
        using (var e = Open(directory, "ship-events.csv"))
        {
            e.WriteLine("time_hours,type,ship,until_hours");
            var used = new HashSet<int>();
            for (int i = 0; i < k * 2 && used.Count < ships; i++)
            {
                int ship = r.Next(1, ships + 1);
                if (!used.Add(ship)) continue;
                int time = r.Next(12, 160);
                if (i % 2 == 0) // 4. Spacecraft destroyed.
                    e.WriteLine(string.Format(Invariant, "{0},destroy,{1},{0}", time, ship));
                else            // 12. Mechanical failure until repaired.
                    e.WriteLine(string.Format(Invariant, "{0},fail_until,{1},{2}", time, ship, time + r.Next(12, 72)));
            }
        }
        using (var e = Open(directory, "events.csv"))
        {
            // 6. Production on a planet drops by 60%.
            e.WriteLine("time_hours,type,planet,resource,value");
            for (int i = 0; i < k; i++)
                e.WriteLine(string.Format(Invariant, "{0},scale_production,{1},{2},0.4",
                    r.Next(12, 200), r.Next(1, planets + 1), i % 2 == 0 ? "Food" : "Water"));
        }
        using (var e = Open(directory, "population-events.csv"))
        {
            // 8. Significant population increase (+30% to +80%).
            e.WriteLine("time_hours,planet,population");
            var used = new HashSet<int>();
            for (int i = 0; i < k; i++)
            {
                int planet = r.Next(1, planets + 1);
                if (!used.Add(planet)) continue;
                long grown = (long)populations[planet] * r.Next(130, 181) / 100;
                e.WriteLine(string.Format(Invariant, "{0},{1},{2}", r.Next(12, 200), planet, grown));
            }
        }
        using (var e = Open(directory, "resource-availability.csv"))
        {
            // 9. A resource becomes temporarily unavailable.
            e.WriteLine("time_hours,planet,resource,available");
            var used = new HashSet<long>();
            for (int i = 0; i < k; i++)
            {
                int planet = r.Next(1, planets + 1);
                string resource = ExtraResources[r.Next(ExtraResources.Length)];
                if (!used.Add(planet * 16L + Array.IndexOf(ExtraResources, resource))) continue;
                int start = r.Next(12, 160);
                e.WriteLine(string.Format(Invariant, "{0},{1},{2},0", start, planet, resource));
                e.WriteLine(string.Format(Invariant, "{0},{1},{2},1", start + r.Next(12, 72), planet, resource));
            }
        }
        int colonies = Math.Max(1, k / 2);
        using (var c = Open(directory, "colony-events.csv"))
        using (var a = Open(directory, "route-additions.csv"))
        {
            // 7. A new colony is discovered and connected both ways.
            c.WriteLine("time_hours,id,name,population,strategic_importance,food,storage,production_per_day,consumption_per_day");
            a.WriteLine("time_hours,id,from,to,distance,travel_hours,fuel,risk,capacity,reliability");
            for (int i = 0; i < colonies; i++)
            {
                int id = planets + 1 + i, time = r.Next(12, 160), near = r.Next(1, planets + 1);
                c.WriteLine(string.Format(Invariant, "{0},{1},Colony-{1},{2},{3},{4},2000,{5},{6}",
                    time, id, r.Next(500, 20000), r.Next(3, 11), r.Next(50, 500), r.Next(5, 40), r.Next(20, 80)));
                for (int way = 0; way < 2; way++)
                {
                    int distance = r.Next(5, 101);
                    a.WriteLine(string.Format(Invariant, "{0},{1},{2},{3},{4},{5:0.0},{6:0.0},{7:0.00},{8},{9:0.00}",
                        time, routes + 1 + 2 * i + way, way == 0 ? near : id, way == 0 ? id : near,
                        distance, distance / 5.0, distance / 2.0, r.Next(1, 21) / 100.0, r.Next(100, 1001), r.Next(95, 101) / 100.0));
                }
            }
        }
        using (var e = Open(directory, "mission-events.csv"))
        {
            // 5. Emergency medical requests and 10. new high-priority missions.
            e.WriteLine("time_hours,id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability,required_capabilities");
            for (int i = 0; i < k * 3; i++)
            {
                bool medical = i % 3 != 2;
                int time = r.Next(12, 160), origin = r.Next(1, planets + 1);
                int destination = 1 + (origin - 1 + r.Next(1, Math.Min(planets, 12))) % planets;
                e.WriteLine(string.Format(Invariant, "{0},{1},{2},{3},{4},{5},{6},10,10,{7},{8}",
                    time, missions + 1 + i, origin, destination, medical ? "Medicine" : CargoType(r.Next(100)),
                    r.Next(5, 51), Math.Min(Horizon, time + r.Next(24, 73)), medical ? "0.85" : "0.80", medical ? 1 : 0));
            }
        }
        // Travel-time uncertainty: a route takes up to travel_hours * (1 + f).
        // Drawn last, from its own stream, so every file above is unchanged.
        var u = new Random(r.Next());
        var unstable = new HashSet<int>(wormholes);
        using (var spread = Open(directory, "route-uncertainty.csv"))
        {
            spread.WriteLine("id,max_delay_fraction,max_early_fraction");
            for (int id = 1; id <= routes; id++)
            {
                int roll = u.Next(100);
                double f = unstable.Contains(id) ? 0.5 + 0.5 * u.NextDouble()
                    : roll < 70 ? 0.1 + 0.2 * u.NextDouble()
                    : roll < 95 ? 0.3 + 0.3 * u.NextDouble()
                    : 0.6 + 0.4 * u.NextDouble();
                // Early range from the same draw (no extra random numbers, so
                // every delay value is unchanged): 0.4 f, at most 0.3. A nominal
                // 10 h route with f = 0.5 takes 8 to 15 h, as in the specification.
                double e = Math.Min(0.3, 0.4 * f);
                spread.WriteLine(string.Format(Invariant, "{0},{1:0.00},{2:0.00}", id, f, e));
            }
        }
    }

    private static StreamWriter Open(string directory, string name)
    {
        return new StreamWriter(Path.Combine(directory, name), false, new UTF8Encoding(false));
    }
}
