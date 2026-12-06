#!/usr/bin/env python3
"""Verify the order book and offline replay on synthetic Binance-shaped frames."""
import json
import math
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
KEYS = set("obi ofi spr mp mcp ti tr vwap_d b_sw a_sw dwi momo pvol".split())

def snapshot(uid, bid=60000, ask=60001):
    return {"stream":"btcusdt@snapshot","data":{
        "lastUpdateId":uid,"bids":[[str(bid),"50"],[str(bid-1),"10"]],
        "asks":[[str(ask),"1"],[str(ask+1),"1"]]}}
def depth(first,last,b=(),a=()):
    levels=lambda side: [[str(price),str(size)] for price,size in side]
    return {"stream":"btcusdt@depth","data":{"U":first,"u":last,"b":levels(b),"a":levels(a)}}
def fixture():
    # Prices and quantities are invented, not exchange observations.
    events = [depth(99,99),snapshot(100),depth(97,100),
              depth(98,101,[(60000,75)]),depth(101,101,[(60003,5)]),
              depth(102,102,[(59999,0)]),
              depth(104,104),depth(105,105,[(62000,3)]),
              snapshot(200),depth(201,201),
              depth(202,202,[(60002,4)]), depth(203,203),
              snapshot(300),depth(301,301),
              depth(302,302,[(60000,0),(59999,0),(60300,70)],[(60001,0),(60002,0),(60301,1)])]
    events += [depth(i,i,[(60300,70+i%2)]) for i in range(303,312)]
    return events
def run(*args, **kwargs):
    return subprocess.run(args,cwd=ROOT,check=True,timeout=90,**kwargs)
def main():
    with tempfile.TemporaryDirectory() as directory:
        d=Path(directory)
        compiler=os.environ.get("CXX","g++")
        flags=["-std=c++17","-O2","-Wall","-Wextra","-Werror", *shlex.split(os.environ.get("CPPFLAGS", ""))]
        run(compiler,*flags,"test_lob.cpp","-o",str(d/"book-tests"))
        run(str(d/"book-tests"))
        run(compiler,*flags,"main.cpp","-o",str(d/"engine"))
        raw="\n".join(json.dumps(event) for event in fixture())+"\n"
        engine=run(str(d/"engine"),input=raw,text=True,capture_output=True)
        assert "Sequencing gap" in engine.stderr
        assert "Locked or crossed book" in engine.stderr
        ticks=[json.loads(line) for line in engine.stdout.splitlines()]
        assert [t["book_update_id"] for t in ticks]==[101,102,201,*range(301,312)]
        assert ticks[0]["best_bid_qty"] == 75 and ticks[1]["bids"] == [[60000,75]]
        assert ticks[2]["resync_count"] == 1 and ticks[3]["resync_count"] == 2
        assert ticks[3]["features"]["ofi"]["value"] == 0
        assert all(t["best_bid"] < t["best_ask"] and t["is_synchronized"] for t in ticks)
        for t in ticks:
            assert set(t["features"]) == KEYS
            assert all(math.isfinite(v["value"]) for v in t["features"].values())
        print(f"PASS {len(ticks)} engine ticks with 13 finite features, no duplicate/stale/invalid output", flush=True)
if __name__ == "__main__":
    main()
