import hashlib
import hmac
import io
import json
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parents[1] / "edge"))
from sweac_edge import AnomalyEngine, Reading, prototype_grant_mac, run_advisory_stream


class EdgeTests(unittest.TestCase):
    def test_grant_matches_sha256(self):
        key = bytes([0x0B] * 32)
        nonce = bytes(range(1, 17))
        self.assertEqual(
            hmac.new(key, b"Hi There", hashlib.sha256).hexdigest(),
            "198a607eb44bfbc69903a0f1cf2bbdc5ba0aa3f3d9ae3c1c7a3b1696a0b68cf7",
        )
        self.assertEqual(prototype_grant_mac(key, nonce, 1, 250, 5),
                         hmac.new(key, b"\x01" + nonce +
                                  bytes.fromhex("0000000100fa05"), hashlib.sha256).digest())
        self.assertNotEqual(prototype_grant_mac(key, nonce, 1, 250, 5),
                            prototype_grant_mac(key, bytes([17]*16), 1, 250, 5))
        for duration in (0, 501):
            with self.assertRaises(ValueError):
                prototype_grant_mac(key, nonce, 1, duration, 5)
        with self.assertRaises(ValueError):
            prototype_grant_mac(key, bytes(16), 1, 250, 5)

    def test_advisory_only_and_stale_and_faults(self):
        engine = AnomalyEngine()
        self.assertFalse(engine.observe(Reading(0, 1, 200, 20), 1100)["safe_for_decisions"])
        for n in range(8):
            self.assertTrue(engine.observe(Reading(n * 100, 1, 200, 20), n * 100)["safe_for_decisions"])
        self.assertIn("turbidity_outlier",
                      engine.observe(Reading(800, 80, 200, 20), 800)["advice"])
        self.assertFalse(engine.observe(Reading(800, 1, 200, 20), 800)["safe_for_decisions"])
        self.assertFalse(engine.observe(Reading(900, math.nan, 200, 20), 900)["safe_for_decisions"])

    def test_stream_never_actuates(self):
        row = {"now_ms": 5, "reading": {"timestamp_ms": 5,
                "turbidity_ntu": 2, "conductivity_us_cm": 300,
                "temperature_c": 22}}
        output = io.StringIO()
        nonfinite = dict(row)
        nonfinite["reading"] = dict(row["reading"])
        nonfinite["reading"]["turbidity_ntu"] = float("nan")
        run_advisory_stream(io.StringIO(json.dumps(row) + "\ninvalid\n" +
                                       json.dumps(nonfinite) + "\n"), output)
        records = [json.loads(line) for line in output.getvalue().splitlines()]
        self.assertEqual(len(records), 3)
        self.assertIn("nonfinite_sensor", records[2]["analysis"]["advice"])
        self.assertTrue(all(not record["actuation_enabled"] and record["output_mask"] == 0
                            for record in records))

if __name__ == "__main__":
    unittest.main()
