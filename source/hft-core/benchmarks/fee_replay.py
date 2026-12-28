#!/usr/bin/env python3
"""Offline fee arithmetic and latency sensitivity on synthetic quotes only."""
from decimal import Decimal as D
from pathlib import Path
from hashlib import sha256
import json
import unittest
import csv
import sys

def pnl(entry, exit, side, fee_bps):
    """Quantity=1, quote units. Crossing the spread, no market impact."""
    entry_bid,entry_ask=map(D,entry)
    exit_bid,exit_ask=map(D,exit)
    if side==1:
        buy,sell=entry_ask,exit_bid
        gross=sell-buy
    elif side==-1:
        sell,buy=entry_bid,exit_ask
        gross=sell-buy
    else:
        raise ValueError("side must be +/-1")
    fees=(buy+sell)*D(fee_bps)/D(10000)
    mid=((exit_bid+exit_ask)-(entry_bid+entry_ask))/2*side
    return mid,gross,fees,gross-fees

def fixture(n=2000):
    """Deterministic integer arithmetic; price change and tilt use separate pseudorandom draws."""
    state=42
    def u():
        nonlocal state
        state=(state*6364136223846793005+1442695040888963407)&((1<<64)-1)
        return state>>32
    mid_cents=6000000
    tape=[]
    for i in range(n):
        mid_cents+=int(u()%2001)-1000
        half_spread_cents=10+int(u()%40)
        tilt=int(u()%201)-100
        tape.append((i,str(D(mid_cents-half_spread_cents)/100),str(D(mid_cents+half_spread_cents)/100),tilt))
    return tape

def decisions(tape,hold=5,maxdelay=1):
    # Tilt alone, observed at t; next-tick entry; fixed holding horizon;
    # reserve room for max latency and do not overlap trades in either variant.
    out=[]
    t=0
    while t+1+hold+maxdelay<len(tape):
        tilt=tape[t][3]
        if abs(tilt)>=30:
            out.append((t,1 if tilt>0 else -1))
            t+=1+hold+maxdelay+1
        else:
            t+=1
    return out

def replay(tape,trades,fee_bps,delay,hold=5):
    vals=[D(0)]*4
    for t,side in trades:
        entry=t+1+delay
        exit=entry+hold
        parts=pnl(tape[entry][1:3],tape[exit][1:3],side,fee_bps)
        vals=[old+new for old,new in zip(vals,parts)]
    return vals

class Tests(unittest.TestCase):
    def test_long(self):
        self.assertEqual(pnl(("100","101"),("103","104"),1,4),(D(3),D(2),D(".0816"),D("1.9184")))
    def test_short(self):
        self.assertEqual(pnl(("103","104"),("100","101"),-1,4),(D(3),D(2),D(".0816"),D("1.9184")))
    def test_fee_reversal(self):
        mid,gross,fees,net=pnl(("60000","60001"),("60002","60003"),1,4)
        self.assertEqual(gross,D(1)); self.assertGreater(fees,gross); self.assertLess(net,0)
        self.assertEqual(net,gross-fees)
    def test_all_trades_fixed_and_causal(self):
        tape=fixture(100)
        trades=decisions(tape)
        for t,side in trades:
            self.assertTrue(1<=len(tape)-1-t-1-5)
            self.assertEqual(side,1 if tape[t][3]>0 else -1)
        self.assertTrue(all(b[0]-a[0]>=8 for a,b in zip(trades,trades[1:])))
        self.assertEqual(replay(tape,trades,0,0)[1],replay(tape,trades,4,0)[1])
    def test_flat_and_crossing(self):
        self.assertEqual(pnl(("100","101"),("100","101"),1,0)[1],D(-1))
if __name__=="__main__":
    suite=unittest.defaultTestLoader.loadTestsFromTestCase(Tests)
    if not unittest.TextTestRunner(verbosity=2).run(suite).wasSuccessful(): sys.exit(1)
    tape=fixture()
    rows=decisions(tape)
    digest=sha256(("".join(json.dumps(t,separators=(",",":"))+"\n" for t in tape)).encode()).hexdigest()
    print(f"synthetic tape SHA256={digest}; quotes={len(tape)}; fixed trades={len(rows)}",file=sys.stderr)
    w=csv.writer(sys.stdout)
    w.writerow(["synthetic_tape_sha256","quotes","trades","delay_ticks","fee_bps_per_side","mid_only_pnl","bid_ask_gross","fees","net"])
    for d in (0,1):
        for f in (0,2,4,8):
            w.writerow([digest,len(tape),len(rows),d,f,*replay(tape,rows,f,d)])
