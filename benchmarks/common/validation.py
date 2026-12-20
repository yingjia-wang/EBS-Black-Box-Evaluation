import json
import math
import re
from pathlib import Path

from benchmarks.common.runner import finite, require, sha


def parse_result(text, expected):
    decoder = json.JSONDecoder()
    value = None
    for match in re.finditer(r"(?m)^\s*\{", text):
        try:
            candidate, _ = decoder.raw_decode(text[match.start() :].lstrip())
            if isinstance(candidate, dict) and "jobs" in candidate:
                value = candidate
                break
        except ValueError:
            continue
    require(value is not None and value.get("jobs"), "No complete native FIO JSON")
    for job in value["jobs"]:
        require(job.get("error") == 0, "FIO reported an I/O error")
        effective = {**value.get("global options", {}), **job.get("job options", {})}
        for key, wanted in expected.items():
            if key in ("resource", "write_bw_log", "write_iops_log"):
                continue
            require(str(effective.get(key)) == str(wanted), f"Effective FIO option differs: {key}")
        if expected.get("time_based") == 1:
            active = [job.get(op, {}) for op in ("read", "write") if job.get(op, {}).get("total_ios", 0)]
            require(active, "FIO completed no I/O")
            for op in active:
                require(
                    op.get("runtime", 0) >= expected["runtime"] * 1000 - 250,
                    "FIO measurement ended early",
                )
                require(
                    "99.000000" in op.get("lat_ns", {}).get("percentile", {}),
                    "Missing total-latency P99",
                )
    if "io_size" in expected:
        require(
            sum(job["write"]["io_bytes"] for job in value["jobs"])
            == expected["io_size"] * expected["numjobs"],
            "GC did not write exactly three times capacity",
        )
    return value


ZERO_PROPERTIES = (
    "rocksdb.num-entries-active-mem-table",
    "rocksdb.num-immutable-mem-table",
    "rocksdb.num-entries-imm-mem-tables",
    "rocksdb.mem-table-flush-pending",
    "rocksdb.num-running-flushes",
    "rocksdb.compaction-pending",
    "rocksdb.num-running-compactions",
    "rocksdb.background-errors",
)


def validate_measurement(value, expected):
    require(
        value.get("schema_version") == 1 and value.get("status") == "ok" and not value.get("errors"),
        "Native benchmark did not report a complete error-free measurement",
    )
    for key, wanted in expected.items():
        require(
            value.get("config", {}).get(key) == str(wanted), f"Effective YCSB property differs: {key}"
        )
    transition = value.get("phase_transition", {})
    require(
        transition.get("policy") == "wait_for_compaction_v1"
        and transition.get("status") == "complete"
        and transition.get("completed") is True
        and transition.get("timeout_sec") == 1800,
        "Load-to-measurement compaction barrier is incomplete",
    )
    require(
        all(transition.get("after", {}).get(key) == 0 for key in ZERO_PROPERTIES),
        "Compaction barrier is not quiescent",
    )
    for phase_name, count in [("load", expected["recordcount"]), ("run", expected["operationcount"])]:
        phase = value["phases"][phase_name]
        require(
            phase.get("valid") is True and phase.get("failed_operations") == 0, "Native phase is invalid"
        )
        require(
            all(
                phase.get(k) == count
                for k in ("requested_operations", "attempted_operations", "successful_operations")
            ),
            "Global request counts differ",
        )
        require(finite(phase["runtime_sec"]) and phase["runtime_sec"] > 0, "Invalid phase duration")
        require(
            math.isclose(phase["throughput_ops_sec"], count / phase["runtime_sec"], rel_tol=1e-8),
            "Throughput and request counts differ",
        )
        cpu = phase["cpu"]
        require(
            all(
                finite(cpu.get(k))
                for k in (
                    "user_sec",
                    "system_sec",
                    "total_sec",
                    "wall_sec",
                    "core_equivalents",
                    "microseconds_per_successful_operation",
                )
            ),
            "Invalid CPU measurements",
        )
        require(
            math.isclose(
                cpu["user_sec"] + cpu["system_sec"], cpu["total_sec"], rel_tol=1e-8, abs_tol=1e-8
            ),
            "CPU total differs from user plus system time",
        )
        require(
            math.isclose(
                cpu["microseconds_per_successful_operation"],
                cpu["total_sec"] * 1e6 / count,
                rel_tol=1e-8,
            ),
            "CPU cost denominator is not successful top-level requests",
        )
        threads = phase["threads"]
        require(
            len(threads) == 64 and {t["id"] for t in threads} == set(range(64)),
            "Expected 64 client threads",
        )
        for thread in threads:
            quota = count // 64 + (thread["id"] < count % 64)
            records = expected["recordcount"] // 64 + (thread["id"] < expected["recordcount"] % 64)
            require(
                all(thread.get(k) == quota for k in ("assigned_operations", "attempted", "successful"))
                and thread.get("failed") == 0
                and thread.get("keyspace_records") == records,
                "Per-thread quotas or keyspaces differ",
            )
        require(phase.get("operations"), "Missing native operation histograms")
        for op in phase["operations"].values():
            require(
                op["failures"] == 0
                and op["attempts"]
                == op["successes"]
                == op["latency_us"]["count"]
                == op["histogram"]["total_count"],
                "Operation/histogram counts differ",
            )
            require(
                sum(b["count"] for b in op["histogram"]["recorded_values"])
                == op["histogram"]["total_count"],
                "Histogram buckets do not cover successful operations",
            )
            require(
                all(
                    isinstance(b["count"], int)
                    and not isinstance(b["count"], bool)
                    and b["count"] > 0
                    and isinstance(b["value"], int)
                    and not isinstance(b["value"], bool)
                    and b["value"] >= 0
                    for b in op["histogram"]["recorded_values"]
                ),
                "Invalid histogram buckets",
            )
    validate_hdr(value)


def options_evidence(directory, case):
    paths = sorted(Path(directory).glob("OPTIONS-*"))
    if not paths:
        raise ValueError("no actual OPTIONS evidence")
    expected_codec = {"none": "kNoCompression", "lz4": "kLZ4Compression", "zstd": "kZSTD"}[
        case["compression"]
    ]
    result = []
    for p in paths:
        section = None
        sections = {}
        for line in p.read_text().splitlines():
            line = line.strip()
            if line.startswith("[") and line.endswith("]"):
                section = line[1:-1]
                if section in sections:
                    raise ValueError("duplicate OPTIONS section")
                sections[section] = {}
            elif section and "=" in line and (not line.startswith("#")):
                k, v = line.split("=", 1)
                if k.strip() in sections[section]:
                    raise ValueError("duplicate OPTIONS key")
                sections[section][k.strip()] = v.strip()
        table = sections.get('TableOptions/BlockBasedTable "default"', {})
        cf = sections.get('CFOptions "default"', {})
        db = sections.get("DBOptions", {})
        if (
            db.get("use_direct_reads") != "true"
            or db.get("use_direct_io_for_flush_and_compaction") != "true"
        ):
            raise ValueError("actual OPTIONS DirectIO differs")
        if table.get("block_size") != str(case["block_size_bytes"]):
            raise ValueError("actual OPTIONS block_size mismatch")
        if cf.get("compression") != "kNoCompression":
            raise ValueError("fallback codec mismatch")
        per = cf.get("compression_per_level", "")
        if case["compression"] == "none":
            if per and any((x != "kNoCompression" for x in per.split(":"))):
                raise ValueError("none has a compressed level")
        elif per.split(":") != [expected_codec] * 7:
            raise ValueError("actual level codecs differ")
        if (
            cf.get("level0_slowdown_writes_trigger") != "20"
            or cf.get("level0_stop_writes_trigger") != "36"
        ):
            raise ValueError("actual L0 thresholds differ")
        if db.get("delayed_write_rate") != str(case["expected_delayed_write_rate_Bps"]):
            raise ValueError("actual OPTIONS delayed_write_rate mismatch")
        result.append(
            {
                "name": p.name,
                "sha256": sha(p),
                "block_size_bytes": int(table["block_size"]),
                "fallback_compression": cf["compression"],
                "compression_per_level": per,
                "delayed_write_rate_Bps": int(db["delayed_write_rate"]),
            }
        )
    return result


def validate_hdr(value):
    for phase in value["phases"].values():
        for op in phase["operations"].values():
            h = op["histogram"]
            lat = op["latency_us"]
            bins = h["recorded_values"]
            n = h["total_count"]
            if (h.get("unit"), h.get("lowest_discernible_value"), h.get("significant_figures")) != (
                "ns",
                1,
                3,
            ):
                raise ValueError("unexpected HDR resolution")
            values = [x["value"] for x in bins]
            if values != sorted(set(values)):
                raise ValueError("unordered/duplicate HDR buckets")
            if (
                op["failed_histogram"]["total_count"]
                or op["failed_histogram"]["recorded_values"]
                or op["failed_latency_us"]["count"]
            ):
                raise ValueError("failed samples present")
            if not n:
                if bins or any((lat[k] for k in ("count", "avg", "p99", "max"))):
                    raise ValueError("nonzero empty HDR")
                continue

            def width(v):
                return 1 << max(0, int(v).bit_length() - 11)

            avg = sum(((x["value"] + (width(x["value"]) >> 1)) * x["count"] for x in bins)) / n / 1000
            maximum = (bins[-1]["value"] + width(bins[-1]["value"]) - 1) / 1000
            quota = max(1, int(n * 0.99 + 0.5))
            cumulative = 0
            p99 = None
            for x in bins:
                cumulative += x["count"]
                if cumulative >= quota:
                    p99 = (x["value"] + width(x["value"]) - 1) / 1000
                    break
            for k, expected in [("avg", avg), ("p99", p99), ("max", maximum)]:
                if not math.isclose(lat[k], expected, rel_tol=1e-12, abs_tol=1e-09):
                    raise ValueError("HDR statistic does not reconstruct: " + k)
