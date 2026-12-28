// Synthetic, single-threaded, in-process C++17 benchmark. No live trading.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <iomanip>
#include <stdexcept>
#include <string>
#include <vector>
#include "../BinanceParser.h"

using Clock = std::chrono::steady_clock;
struct Item { DepthEvent depth; std::string json; };
static uint64_t random_step(uint64_t& state) {
    state = state * UINT64_C(6364136223846793005) + UINT64_C(1442695040888963407);
    return state >> 32;
}
static DepthEvent snapshot(int levels) {
    DepthEvent s{};
    s.is_snapshot = true; s.uid = 100;
    for (int i=0; i<levels; ++i) {
        s.b.push_back({60000.0-i, 1.0});
        s.a.push_back({60001.0+i, 1.0});
    }
    return s;
}
static std::string encode(const DepthEvent& e) {
    json bids=json::array(), asks=json::array();
    for(const auto& x:e.b) bids.push_back({std::to_string(x.p),std::to_string(x.s)});
    for(const auto& x:e.a) asks.push_back({std::to_string(x.p),std::to_string(x.s)});
    json d=e.is_snapshot?json{{"lastUpdateId",e.uid},{"bids",bids},{"asks",asks}}:
        json{{"U",e.first_update_id},{"u",e.uid},{"b",bids},{"a",asks}};
    return json{{"stream",e.is_snapshot?"btcusdt@snapshot":"btcusdt@depth"},{"data",d}}.dump();
}
static std::vector<Item> fixture(int levels, size_t n) {
    uint64_t state=42;
    std::vector<Item> items; items.reserve(n);
    for(size_t i=0;i<n;++i) {
        DepthEvent e{};
        e.uid=e.first_update_id=101+static_cast<int64_t>(i);
        const auto r=random_step(state);
        const int off=1+static_cast<int>(r%static_cast<uint64_t>(levels-1));
        const double q=1.0+static_cast<double>(random_step(state)%100)/10.0;
        const double q2=(i%5==0)?0.0:1.0+static_cast<double>(random_step(state)%100)/10.0;
        const double bq=1.0+static_cast<double>(random_step(state)%100)/10.0;
        const double aq=1.0+static_cast<double>(random_step(state)%100)/10.0;
        e.b={{60000,bq},{60000.0-off,q2}};
        e.a={{60001,aq},{60001.0+off,q}};
        items.push_back({e,encode(e)});
    }
    return items;
}
static void check(bool c, const char* msg) { if(!c) throw std::runtime_error(msg); }

// This sink intentionally excludes MarketHandler's wall-clock formatting,
// full JSON output serialization and stdout flushing.
class Sink final: public IEventHandler {
public:
    LimitOrderBook book; FeatureEngine features{&book};
    uint64_t accepted=0; double checksum=0;
    void on_trd(const TradeEvent& e) override { features.add_trd(e); }
    void on_dpth(const DepthEvent& e) override {
        if(e.is_snapshot) features.reset();
        if(book.upd_depth(e) && !e.is_snapshot) {
            auto f=features.get_fvec(); checksum+=f.at("obi"); ++accepted;
        }
    }
};
struct Stats { double rate, p50, p95, p99, max; };
static Stats run(const std::vector<Item>& tape, int depth, const std::string& mode, bool per_event) {
    Sink sink; BinanceParser parser(&sink);
    const auto s=snapshot(depth);
    if(mode=="parse_book_features") parser.parseMessage(encode(s));
    else check(sink.book.upd_depth(s),"snapshot rejected");
    constexpr size_t warmup=10000;
    std::vector<double> samples(tape.size()-warmup);
    uint64_t accepted=0; double checksum=0;
    auto process=[&](const Item& x) {
        if(mode=="parse_book_features") parser.parseMessage(x.json);
        else {
            if(sink.book.upd_depth(x.depth)) {
                ++accepted;
                if(mode=="book_features") checksum+=sink.features.get_fvec().at("obi");
            }
        }
    };
    for(size_t i=0;i<warmup;++i) process(tape[i]);
    auto begin=Clock::now();
    if(per_event) {
        for(size_t i=warmup;i<tape.size();++i) {
            auto start=Clock::now(); process(tape[i]);
            samples[i-warmup]=std::chrono::duration<double,std::nano>(Clock::now()-start).count();
        }
    } else {
        for(size_t i=warmup;i<tape.size();++i) process(tape[i]);
    }
    const double seconds=std::chrono::duration<double>(Clock::now()-begin).count();
    check(sink.book.ready() && sink.book.update_id()==tape.back().depth.uid,"wrong final state");
    const auto got=mode=="parse_book_features"?sink.accepted:accepted;
    check(got==tape.size(),"not all updates accepted");
    check(std::isfinite(sink.checksum+checksum),"nonfinite checksum");
    // Observable result and correctness checks prevent dead-code elimination.
    std::cerr<<"[checksum] "<<mode<<" "<<sink.checksum+checksum<<" accepted="<<got<<"\n";
    if(!per_event) return {static_cast<double>(samples.size())/seconds,0,0,0,0};
    std::sort(samples.begin(),samples.end());
    auto quantile=[&](double p){return samples.at(static_cast<size_t>(std::ceil(p*samples.size()))-1);};
    return {0,quantile(.5),quantile(.95),quantile(.99),samples.back()};
}
int main(int argc,char** argv) {
    try {
        const size_t n=argc>1?std::stoull(argv[1]):110000;
        const int repeats=argc>2?std::stoi(argv[2]):5;
        check(n>10000&&n<=2000000&&repeats>0&&repeats<=20,"invalid arguments");
        if(!(argc>3 && std::string(argv[3])=="fixture")) std::cout<<"depth_levels_per_side,stage,repeat,timed_updates,updates_per_second,p50_ns,p95_ns,p99_ns,max_ns\n";
        for(int depth:{10,100,1000}) {
            const auto tape=fixture(depth,n);
            if(argc>3 && std::string(argv[3])=="fixture") {
                // Canonical exact bytes for sha256 provenance, not performance.
                std::cerr<<"[fixture depth] "<<depth<<"\n";
                std::cout<<encode(snapshot(depth))<<"\n";
                for(const auto& e:tape) std::cout<<e.json<<"\n";
                continue;
            }
            for(const std::string mode:{"book_only","book_features","parse_book_features"}) {
                for(int r=1;r<=repeats;++r) {
                    const auto throughput=run(tape,depth,mode,false);
                    const auto latency=run(tape,depth,mode,true);
                    std::cout<<depth<<','<<mode<<','<<r<<','<<n-10000<<','<<std::fixed<<std::setprecision(2)
                        <<throughput.rate<<','<<latency.p50<<','<<latency.p95<<','<<latency.p99<<','<<latency.max<<'\n';
                }
            }
        }
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
