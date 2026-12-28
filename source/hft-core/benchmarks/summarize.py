#!/usr/bin/env python3
"""Report median and spread of independent benchmark runs."""
import collections,csv,statistics,sys
groups=collections.defaultdict(list)
with open(sys.argv[1]) as f:
    for r in csv.DictReader(f):
        groups[r["depth_levels_per_side"],r["stage"]].append(r)
print("depth,stage,runs,rate_median,rate_min,rate_max,p50_ns_median,p95_ns_median,p99_ns_median,p99_ns_min,p99_ns_max")
for (depth,stage),rows in groups.items():
    def vals(k):return [float(r[k]) for r in rows]
    rates=vals("updates_per_second"); p99=vals("p99_ns")
    print(f"{depth},{stage},{len(rows)},",end="")
    print(",".join(f"{x:.2f}" for x in (statistics.median(rates),min(rates),max(rates),statistics.median(vals("p50_ns")),statistics.median(vals("p95_ns")),statistics.median(p99),min(p99),max(p99))))
