"""Configured resources. Device labels are not system device paths."""

# Volume address spans in units of 2**30 bytes. Check actual capacity before use.
CAPACITY_GIB = {"AM1": 2048, "AL1": 2048, "AM2": 256, "AL2": 256, "SSD": 1024}

# Limiter bytes/s, IOPS, and the separate RocksDB delayed_write_rate (bytes/s).
BUDGETS = {"AWS": (131072000, 5000, 117964800), "Alibaba": (171966464, 4872, 169869312)}
