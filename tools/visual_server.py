"""Local UI bridge. All optimization and simulation are performed by C++.
Run: python tools/visual_server.py --executable build/chronos_nexus.exe
"""
import argparse
import csv
import itertools
import json
import os
from pathlib import Path
import subprocess
import threading
import uuid
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = Path(__file__).resolve().parents[1]
LOCK = threading.Lock()

def rows(path, limit=None):
    if not path.exists():
        return []
    with path.open(encoding="utf-8-sig", newline="") as stream:
        return list(itertools.islice(csv.DictReader(stream), limit)) if limit else list(csv.DictReader(stream))

def presets():
    cases = {"civilization": ROOT / "examples/civilization", "kaggle": ROOT / "datasets/kaggle-openflights"}
    for name in ("small", "medium", "large", "extreme"):
        for directory in (ROOT / "datasets" / name.capitalize(), ROOT.parent / f"dataset-{name}"):
            if (directory / "planets.csv").exists():
                cases[name] = directory
                break
    return cases

def scene(directory):
    planets = rows(directory / "planets.csv", 120)
    # Released colonies are labelled with release time, not presented as initial state.
    colonies = rows(directory / "colony-events.csv", 120)
    planets = (planets + colonies)[:120]
    ids = {p["id"] for p in planets}
    routes = rows(directory / "routes.csv", 5000) + rows(directory / "route-additions.csv", 120)
    routes = [r for r in routes if r["from"] in ids and r["to"] in ids][:800]
    events = []
    for name in ("events", "route-events", "ship-events", "population-events", "colony-events", "mission-events", "resource-availability", "route-additions"):
        for row in rows(directory / f"{name}.csv", 100):
            events.append({"family": name, **row})
    return {"planets": planets, "routes": routes, "events": sorted(events, key=lambda e: float(e["time_hours"]))}

class Handler(BaseHTTPRequestHandler):
    def send(self, status, payload, content_type="application/json; charset=utf-8"):
        data = json.dumps(payload, ensure_ascii=False, allow_nan=False).encode() if content_type.startswith("application/json") else payload
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.headers.get("Host") not in (f"127.0.0.1:{self.server.server_port}", f"localhost:{self.server.server_port}"):
            return self.send(403, {"error": "Host rejected"})
        if self.path == "/api/presets":
            return self.send(200, {"presets": list(presets()), "scene": scene(presets()["civilization"])})
        assets = {"/": ("index.html", "text/html"), "/app.js": ("app.js", "text/javascript"), "/style.css": ("style.css", "text/css")}
        if self.path not in assets:
            return self.send(404, {"error": "Not found"})
        name, kind = assets[self.path]
        self.send(200, (ROOT / "visual" / name).read_bytes(), kind + "; charset=utf-8")

    def do_POST(self):
        if self.headers.get("Host") not in (f"127.0.0.1:{self.server.server_port}", f"localhost:{self.server.server_port}"):
            return self.send(403, {"error": "Host rejected"})
        if self.path != "/api/run":
            return self.send(404, {"error": "Not found"})
        if self.headers.get("Origin") not in (None, f"http://{self.headers.get('Host')}"):
            return self.send(403, {"error": "Origin rejected"})
        if not LOCK.acquire(blocking=False):
            return self.send(409, {"error": "Një ekzekutim është duke punuar. Prit përfundimin."})
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= 4096:
                raise ValueError("Invalid request size")
            data = json.loads(self.rfile.read(length))
            if not isinstance(data, dict) or not isinstance(data.get("dataset"), str):
                raise ValueError("Invalid dataset request")
            directory = presets()[data["dataset"]]
            planner = data["planner"]
            if planner not in ("greedy", "hybrid", "selective"):
                raise ValueError("Unknown planner")
            horizon = 48 if data["dataset"] == "civilization" else 240
            run = ROOT / "work" / "visual-runs" / uuid.uuid4().hex
            run.mkdir(parents=True)
            command = [str(self.server.executable), "--dataset", str(directory), "--until-hours", str(horizon),
                "--planner", planner, "--candidate-ships", "0" if planner != "selective" else "8",
                "--max-search-nodes", "2000000", "--max-candidates", "10000", "--search-evaluations", "12",
                "--search-ms", "5000", "--objective", "civilization", "--summary", "--report", str(run / "report.csv"), "--plan-output", str(run / "plan")]
            if data["dataset"] == "civilization":
                command += ["--forecast-days", "2", "--react-to-events", "--construction-budget", "20"]
            completed = subprocess.run(command, capture_output=True, text=True, timeout=45, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            if completed.returncode:
                raise ValueError(completed.stderr.strip() or "Programi C++ nuk përfundoi")
            self.send(200, {"run": run.name, "planner": planner, "dataset": data["dataset"],
                "report": rows(run / "report.csv")[0], "missions": rows(run / "plan/missions.csv", 500),
                "resources": rows(run / "plan/resources.csv", 840), "convergence": rows(run / "plan/convergence.csv"),
                "scene": scene(directory)})
        except subprocess.TimeoutExpired:
            self.send(408, {"error": "Ekzekutimi kaloi 45 sekonda dhe u ndal."})
        except (ValueError, KeyError, OSError, IndexError) as error:
            self.send(400, {"error": str(error)})
        finally:
            LOCK.release()

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()
    executable = args.executable.resolve(strict=True)
    server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    server.executable = executable
    print(f"Chronos Nexus: http://127.0.0.1:{args.port}", flush=True)
    server.serve_forever()
