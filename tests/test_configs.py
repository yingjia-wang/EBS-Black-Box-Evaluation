"""Exercise the public plans without launching a benchmark."""

import contextlib
import io
import json
import unittest
from pathlib import Path
from unittest.mock import patch

import run
from benchmarks.configs.devices import BUDGETS, CAPACITY_GIB
from benchmarks.configs.fio import BUDGET, MAIN, MIX, REFILL
from benchmarks.fio import runner as fio
from benchmarks.rocksdb import runner as rock


def preview(*args):
    with contextlib.redirect_stdout(io.StringIO()) as out:
        run.main(["--experiment", *args])
    return json.loads(out.getvalue())


class TestPlans(unittest.TestCase):
    def test_all_fio_grids(self):
        total = 0
        for name, devices in [
            ("latency-access", MAIN),
            ("read-write-mix", MIX),
            ("garbage-collection", CAPACITY_GIB),
            ("performance-budget", BUDGET),
            ("refill-interval", REFILL),
        ]:
            for dev in devices:
                plan = preview(name, "--device", dev)
                for segment in plan["plans"]:
                    cases = segment["cases"]
                    self.assertEqual(len(cases), len({c["id"] for c in cases}))
                    self.assertEqual([c["repetition"] for c in cases], [1, 2, 3] * (len(cases) // 3))
                    for c in cases:
                        options = c["options"]
                        self.assertEqual((options["ioengine"], options["direct"]), ("io_uring", 1))
                        if name == "garbage-collection":
                            self.assertEqual(
                                options["io_size"] * options["numjobs"], options["size"] * 3
                            )
                    total += len(cases)
        self.assertEqual(total, 1623)

    def test_local_address_span(self):
        size = 999 * 1024**3
        config = preview("garbage-collection", "--device", "SSD", "--ssd-capacity-bytes", str(size))
        self.assertEqual(config["plans"][0]["cases"][0]["options"]["io_size"] * 4, 3 * size)
        with self.assertRaises(ValueError):
            fio.main("gc", ["--device", "AM1", "--ssd-capacity-bytes", str(size)])

    def test_ycsb_matrix(self):
        for provider, (bw, iops, delay) in BUDGETS.items():
            plan = preview("rate-limiting", "--provider", provider)
            self.assertEqual(len(plan["cases"]), 90)
            for case in plan["cases"]:
                p = case["properties"]
                self.assertEqual(p["count"], 64)
                self.assertEqual(p["operationcount"], 500000 if case["workload"] == "E" else 1000000)
                self.assertAlmostEqual(sum(v for k, v in p.items() if k.endswith("proportion")), 1.0)
                if case["scheme"].startswith("dual_"):
                    self.assertEqual(
                        (p["bytes_per_sec"], p["iops_per_sec"], p["rocksdb.delayed_write_rate"]),
                        (bw, iops, delay),
                    )
                elif case["scheme"] == "rocksdb":
                    self.assertEqual((p["bytes_per_sec"], p["iops_per_sec"]), (0, 0))
                else:
                    self.assertEqual((p["iops_per_sec"], p["refill_period_us"]), (iops, 1000000))
            for wl in ("A", "C"):
                for block in (4, 64):
                    cases = preview(
                        "compression",
                        "--provider",
                        provider,
                        "--block-size",
                        str(block),
                        "--workload",
                        wl,
                    )["cases"]
                    self.assertEqual(len(cases), 27)
                    self.assertEqual({c["compression"] for c in cases}, {"none", "lz4", "zstd"})
                    self.assertEqual(
                        {c["properties"]["rocksdb.block_size"] for c in cases}, {block * 1024}
                    )

    def test_refuse_unconfirmed_device_and_ambiguous_segment(self):
        with patch.object(fio, "execute") as start:
            args = ["--device", "AM1", "--execute", "--target", "/dev/INVALID"]
            with self.assertRaisesRegex(ValueError, "allow-device-overwrite"):
                fio.main("main", args)
            with self.assertRaisesRegex(ValueError, "one original AM1"):
                fio.main("refill", args + ["--allow-device-overwrite"])
            with self.assertRaisesRegex(ValueError, "Unknown segment"):
                fio.main("refill", args + ["--segment", "bad"])
            start.assert_not_called()

    def test_preview_never_runs(self):
        with patch.object(rock, "execute") as start:
            preview("rate-limiting", "--data-root", "/invalid")
            start.assert_not_called()

    def test_job_file_path_validation(self):
        case = fio.make_cases("main", "AM1")[0]
        for name in ("relative", "/tmp/a\nb", "/tmp/a:b", "/tmp/a[#]"):
            with self.assertRaises(ValueError):
                fio.job_text(case, name, Path("/tmp"))
