# Market microstructure core — correctness and latency evidence

**Research question:** Can a local snapshot-plus-incremental order book fail closed after inconsistent market data, how much work can its existing implementation process in isolation, and why must a trading-signal study account for crossing costs and fees?

This is an offline benchmark of the public C++17 research core, baseline commit `709595ab4b1531332da85350c0c98ca19c32148c`. It is not an exchange-to-order latency measurement, a live trading validation, a broker/exchange connection, a profitable strategy, or a measurement of the separate dashboard/private backtester.

## Correctness

- Existing `tests/verify.py`: all four existing C++ unit tests passed; the executable emitted 14 expected JSON ticks with 13 finite features. No duplicate, stale, or invalid-book output.
- Added `verify_recovery.cpp`: all six fault scenarios passed (sequence gap, invalid range, NaN quantity, negative quantity, locked/crossed book, empty side). For each: reject stale duplicate; discard invalid book; suppress features and subsequent deltas while unsynchronized; recover from a valid new snapshot; compare complete book maps to a separate replay instance and deterministic known expected levels; resume at update 202; reset order-flow imbalance at the new epoch. No simulated recovery duration is represented as network resynchronization latency.

The unit check does not prove correctness for every possible exchange event, malformed JSON payload or concurrent feed.

## Isolated latency and throughput

Measured December 29, 2026 IST on a shared Linux x86-64 cloud environment; CPU reported AMD EPYC 7763, 9 available logical CPUs, ~9.7 GiB reported RAM, GCC 14.2.0; single application thread; no CPU pinning or exclusive machine access. Compiled `-std=c++17 -O3 -Wall -Wextra -Werror`, nlohmann/json 3.12.0. Dependency header SHA-256 `aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63`.

Fixture: deterministic LCG seed 42; initial 10, 100 or 1,000 levels per side, exactly four level changes per depth frame, including deletions/insertion and valid contiguous sequence; 110,000 prebuilt updates per depth/stage/run. No trade events generated, so trade-derived features remain neutral. This is not captured Binance data. The concatenated generated snapshot and JSONL updates for all three depths hash to the value in `fixture.sha256`. Prebuilding the input removes fixture creation and disk I/O from the measurement. Depth can decrease after zero-quantity deletions.

Five repetitions per depth and stage, 10,000 warm-up frames followed by 100,000 timed frames each. Throughput uses separate bulk timing without a clock call per frame. Latency times the single-frame process call with two steady-clock readings and reports nearest-rank p50/p95/p99/max; timing overhead is not subtracted. All updates accepted, end ID validated, feature checksum observed. The parsing stage uses the existing BinanceParser with a minimal handler, and excludes serialization, formatting, flushing, sockets, exchange scheduling, kernel/network latency, order submission, fill simulation and dashboard rendering.

| Initial depth/side | Stage | Median updates/sec | Median p50 | Median p99 |
|---:|---|---:|---:|---:|
| 10 | Book only | 8,314,318 | 80 ns | 251 ns |
| 10 | Book + 13 features | 489,107 | 1.393 µs | 3.126 µs |
| 10 | Parse + book + features | 105,165 | 7.163 µs | 42.800 µs |
| 100 | Book only | 5,665,407 | 160 ns | 452 ns |
| 100 | Book + 13 features | 497,701 | 1.483 µs | 2.875 µs |
| 100 | Parse + book + features | 114,039 | 7.233 µs | 46.868 µs |
| 1,000 | Book only | 3,085,248 | 240 ns | 551 ns |
| 1,000 | Book + 13 features | 378,764 | 1.703 µs | 3.717 µs |
| 1,000 | Parse + book + features | 75,680 | 7.754 µs | 54.531 µs |

Report medians across runs rather than the fastest run or an invalid aggregate percentile. At depth 100, the parse+book+features stage varied between 69,334 and 116,413 updates/sec, p99 between 40.296 and 56.145 µs. Full runs are in `benchmark-results.csv`; large max outliers exist in all stages due in part to shared-machine scheduling. The system is not shown to meet a particular production latency SLA. Benchmarking actual network ingestion and realistic trade/depth mix on pinned dedicated hardware is an important future step.

## Execution-cost sanity checks

`fee_replay.py` creates 2,000 synthetic quotes with separate pseudorandom draws for tilt and price shocks. Decisions depend only on observed tilt, enter one tick later (or two in the delayed replay), hold five ticks, and never overlap. One unit per trade, fixed 239 completed round trips in both timings; crossing spread at entry and exit, charge both entry and exit notional at 0/2/4/8 bps a side. No queue position, impact, borrow, exchange fees, funding, real-time execution or fill guarantee. Decimal arithmetic. Five unit checks passed (long, short, zero-fee crossing, fee-driven reversal, fixed causal nonoverlapping trades). Synthetic prices and signal have no financial representativeness.

At the baseline one-tick entry, mid-only P&L was 165.87 quote units, gross after crossing 17.73, and modeled fees 11,480.96778 at 4 bps/side; net –11,463.23778. This exaggerated one-unit simulation is a mechanics check, not an expected or observed loss. One additional tick delay changes these arbitrary synthetic outcomes (it happens to improve the sample; do not infer delay helps). Full sweep and tape digest in `synthetic-fee-results.csv`.

## How to reproduce

From `source/hft-core/` in the baseline checkout after applying this benchmark addition:

```sh
# nlohmann/json v3.12.0 headers must be visible to compiler (MIT dependency).
# Set CPPFLAGS to the include directory if installed elsewhere.
CPPFLAGS="-I/path/to/include" python3 tests/verify.py
g++ -std=c++17 -O2 -Wall -Wextra -Werror benchmarks/verify_recovery.cpp -o /tmp/hft-recovery
/tmp/hft-recovery
g++ -std=c++17 -O3 -Wall -Wextra -Werror -I/path/to/include benchmarks/bench.cpp -o /tmp/hft-bench
/tmp/hft-bench 110000 5 fixture | sha256sum
/tmp/hft-bench 110000 5 > benchmark-results-new.csv
python3 benchmarks/fee_replay.py > synthetic-fee-results-new.csv
python3 benchmarks/summarize.py benchmark-results-new.csv
```

The dependency is not bundled. Run on quiescent hardware and record configuration. Different operating systems, compilers, clocks and scheduling will yield different metrics.

## Engineering next steps

1. Include event-time trade-window expiration and investigate clock semantics for mixed trade/depth traffic. The current feature engine clears trades based on incoming trade timestamps, not depth-event time, so a depth-only benchmark cannot validate trade-window expiry during a quiet market.
2. Compare fixed-point integer ticks and allocation-aware structures against the existing `std::map<double,double>` under realistic heavy churn. Preserve rejection/recovery semantics and publish comparable before/after measurements.
3. Capture authorized public, timestamped data over several market sessions; validate signal research with forward/out-of-sample splits, fee/fill assumptions and a no-signal baseline. Do not reuse the single prior session as validation.
4. Measure feed receive-to-feature-output on isolated hardware before drawing any production latency conclusion. Production readiness also requires robust parser/schema checks, deterministic event sequencing, synchronized timestamp sources, monitoring, and independent risk/recovery tests.

**Accurate résumé evidence:** Built C++17 snapshot/delta order-book reconstruction, 13 features, sequence-gap invalidation and recovery. Added repeatable offline C++ benchmarks and six fault-injection tests; at 100 initial levels per side, median parse+book+features throughput was 114k updates/s, p50 7.23 µs and p99 46.87 µs across five 100k-update synthetic runs. Not network or execution latency; no proven live trading edge.
