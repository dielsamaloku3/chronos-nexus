"""Integration checks against a running local visual_server.py."""
import json
import unittest
from urllib.request import Request, urlopen
from urllib.error import HTTPError

class VisualIntegration(unittest.TestCase):
    def request(self, path, data=None, headers=None):
        req = Request("http://127.0.0.1:8765" + path,
                      data=json.dumps(data).encode() if data is not None else None,
                      headers={"Content-Type": "application/json", **(headers or {})})
        return urlopen(req, timeout=50)

    def test_real_cpp_execution(self):
        with self.request("/api/run", {"dataset": "civilization", "planner": "selective"}) as response:
            data = json.load(response)
        self.assertEqual(data["report"]["completed"], "3")
        self.assertEqual(data["report"]["events"], "17")
        self.assertEqual(len(data["missions"]), 4)
        self.assertEqual(len(data["scene"]["planets"]), 4)
        self.assertEqual(data["report"]["planner"], "selective")

    def test_invalid_requests(self):
        for data in ({"dataset": "../../", "planner": "greedy"}, {"dataset": "civilization", "planner": "shell"}, []):
            with self.assertRaises(HTTPError) as error:
                self.request("/api/run", data)
            self.assertEqual(error.exception.code, 400)

    def test_origin_and_static_paths(self):
        with self.assertRaises(HTTPError) as error:
            self.request("/api/run", {"dataset": "civilization", "planner": "greedy"}, {"Origin": "https://unrelated.example"})
        self.assertEqual(error.exception.code, 403)
        with self.assertRaises(HTTPError) as error:
            self.request("/../README.md")
        self.assertEqual(error.exception.code, 404)

if __name__ == "__main__":
    unittest.main()
