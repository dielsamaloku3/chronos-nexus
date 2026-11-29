using System;
using System.Globalization;
using System.IO;
using System.Text;

public static class ChronosDatasets
{
    public static void Write(string directory, int planets, int routes, int missions, int seed, string topology = "ring")
    {
        if (topology != "ring" && topology != "random" && topology != "hub" && topology != "disconnected")
            throw new ArgumentException("Unknown topology");
        Directory.CreateDirectory(directory);
        var random = new Random(seed);
        using (var locations = Open(directory, "planets.csv"))
        {
            locations.WriteLine("id,name,population,strategic_importance,food,storage,production_per_day,consumption_per_day");
            for (int id = 1; id <= planets; id++)
                locations.WriteLine(FormattableString.Invariant(
                    $"{id},Planet-{id},{random.Next(1000, 1000000)},{random.Next(1, 11)},{random.Next(50, 3000)},3000,{random.Next(20, 201)},{random.Next(20, 201)}"));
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
                links.WriteLine(FormattableString.Invariant(
                    $"{index + 1},{from},{to},{distance},{distance / 5.0:0.0},{distance / 2.0:0.0},{random.Next(1, 21) / 100.0:0.00},{random.Next(100, 1001)},{random.Next(95, 101) / 100.0:0.00}"));
            }
        }
        using (var jobs = Open(directory, "missions.csv"))
        {
            jobs.WriteLine("id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability");
            for (int id = 1; id <= missions; id++)
            {
                int origin = random.Next(1, planets + 1);
                int offset = random.Next(1, Math.Min(planets, 12));
                int destination = 1 + (origin - 1 + offset) % planets;
                jobs.WriteLine(FormattableString.Invariant(
                    $"{id},{origin},{destination},Food,{random.Next(1, 101)},{random.Next(24, 169)},{random.Next(1, 11)},{random.Next(1, 11)},0.80"));
            }
        }
        using (var fleet = Open(directory, "spacecraft.csv"))
        {
            fleet.WriteLine("id,location,cargo_capacity,fuel_capacity,fuel,speed,available_at,reliability,operating_cost_per_hour");
            for (int id = 1; id <= Math.Max(2, missions / 5); id++)
                fleet.WriteLine(FormattableString.Invariant(
                    $"{id},{random.Next(1, planets + 1)},200,1000,1000,1,0,0.99,2"));
        }
    }

    private static StreamWriter Open(string directory, string name)
    {
        return new StreamWriter(Path.Combine(directory, name), false, new UTF8Encoding(false));
    }
}
