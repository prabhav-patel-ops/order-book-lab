# C++ Market Microstructure Core

An offline C++17 snapshot of the C++ order book and feature engine behind Prabhav Jatin Patel's market-microstructure research project. The browser demo is a separate visualization; it does not run this C++ code.

- Rebuilds a BTC/USDT-style limit order book from a snapshot and ordered depth updates.
- Handles stale and duplicate frames, zero-size deletions, sequence gaps, and locked or crossed books. Recovery requires a new snapshot.
- Emits 13 exploratory microstructure features as JSON Lines, including spread, midprice, order-book imbalance and order-flow imbalance.

## Build and verify

Use Python 3 and a C++17 compiler. Install the separately licensed [nlohmann/json](https://github.com/nlohmann/json/tree/v3.12.0) headers (`brew install nlohmann-json` or `sudo apt install nlohmann-json3-dev`). Run the following from this directory:

```sh
python3 tests/verify.py
g++ -std=c++17 -O2 -Wall -Wextra -I/usr/local/include main.cpp -o order-book-core
./order-book-core < synthetic.jsonl
```

If the headers are in a nonstandard location, add `-I/path/to/include` to the compiler command and run the verifier with `CPPFLAGS="-I/path/to/include" python3 tests/verify.py`. Set `CXX=clang++` to use Clang in the verifier.

To try a minimal artificial snapshot and depth update:

```sh
./order-book-core <<'JSONL'
{"stream":"btcusdt@snapshot","data":{"lastUpdateId":100,"bids":[["60000","50"]],"asks":[["60001","1"]]}}
{"stream":"btcusdt@depth","data":{"U":101,"u":101,"b":[["60000","75"]],"a":[]}}
JSONL
```

The verifier creates its own fixtures and checks both the C++ book and the executable's JSON output. No exchange credentials, network access, recorded prices, database, or Node.js backend are used by the snapshot. It does not contain a live feeder, fee-aware execution, paper-trading backend, production latency benchmarks, or evidence of profitable performance.

The project code is MIT-licensed; nlohmann/json is a separate upstream MIT-licensed dependency and is not bundled.

## Offline benchmark evidence (review candidate)

See [correctness, isolated latency and execution-cost study](benchmarks/README.md) for the reproducible benchmark harness, measured bulk throughput and p50/p99 frame-processing latency, all independent run rows, six added recovery checks and a synthetic fee model. These are not exchange or order execution latencies, not a trading track record, and not live deployment evidence.
