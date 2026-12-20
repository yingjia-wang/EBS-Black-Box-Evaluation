"""Small deterministic inputs for the measurement and integrity checks."""

import json
import tempfile
import unittest
from pathlib import Path

from benchmarks.common.results import bandwidth_series, metrics, require_inputs, triples
from benchmarks.common.runner import reset_directory, start_output
from benchmarks.common.validation import parse_result, validate_measurement


def native():
    return {
        "global options": {"runtime": "1"},
        "jobs": [
            {
                "error": 0,
                "write": {
                    "total_ios": 1,
                    "runtime": 1000,
                    "bw_bytes": 4096,
                    "iops": 1,
                    "io_bytes": 4096,
                    "lat_ns": {"mean": 1500000, "percentile": {"99.000000": 2000000}},
                    "clat_ns": {"mean": 200000, "percentile": {"99.000000": 500000}},
                },
            }
        ],
    }


class TestResults(unittest.TestCase):
    def test_total_latency(self):
        parsed = parse_result("header\n" + json.dumps(native()) + "\nsummary", {"runtime": 1})
        point = metrics(parsed)
        self.assertEqual((point["mean_ms"], point["P99_ms"]), (1.5, 2.0))

    def test_detect_corrupt_or_truncated_fio(self):
        for item in ("bad", "{}", json.dumps({"jobs": [{"error": 5}]})):
            with self.assertRaises(ValueError):
                parse_result(item, {})
        with self.assertRaises(ValueError):
            parse_result(json.dumps(native()), {"runtime": 2})
        with self.assertRaises(ValueError):
            parse_result(json.dumps(native()), {"io_size": 4096, "numjobs": 4})

    def test_three_distinct_repetitions(self):
        rows = [{"repetition": r} for r in (1, 2, 3)]
        self.assertEqual(triples(rows[::-1], lambda r: "p")["p"], rows)
        for bad in (rows[:2], rows + rows[:1]):
            with self.assertRaises(ValueError):
                triples(bad, lambda r: "p")

    def test_gc_four_stream_window(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for i in range(4):
                (root / f"bw_bw.{i}.log").write_text("1000,1,1,0\n" + ("1500,2,1,0\n" if i == 0 else ""))
            series = bandwidth_series(root, 1, "SSD", 1024)
            self.assertEqual(series[-1]["cumulative_bytes"], 5120)
            self.assertEqual(series[-1]["common_end_seconds"], 1)
            self.assertEqual(series[-1]["active_streams"], 1)

    def test_missing_or_partial_figure_inputs(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for i in range(2, 12):
                with self.assertRaises(ValueError):
                    require_inputs(root, i, "AWS")
            (root / "case-study").mkdir()
            for name in ("main-phases", "main-operations"):
                (root / "case-study" / f"{name}.csv").write_text("provider\nAlibaba\n")
            with self.assertRaisesRegex(ValueError, "AWS"):
                require_inputs(root, 8, "AWS")

    def test_incomplete_ycsb_rejected(self):
        with self.assertRaises(ValueError):
            validate_measurement({"schema_version": 1, "status": "ok"}, {})

    def test_existing_results_are_safe(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder).resolve()
            keep = root / "existing"
            keep.write_text("keep")
            with self.assertRaises(ValueError):
                reset_directory(root, "derived-plot-data")
            with self.assertRaises(ValueError):
                start_output(root, {"family": "main"}, keep)
            self.assertEqual(keep.read_text(), "keep")
