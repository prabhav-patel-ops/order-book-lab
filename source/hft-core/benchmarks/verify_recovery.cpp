// Check safe rejection and complete recovery against a separate replay instance and known expected level values.
#include "../LimitOrderBookEngine.h"
#include "../FeatureEngineering.h"
#include <limits>
#include <stdexcept>
#include <iostream>

static void require(bool v,const char* why){if(!v) throw std::runtime_error(why);}
static DepthEvent snap(int64_t id) {
    DepthEvent e{}; e.is_snapshot=true; e.uid=id;
    for(int i=0;i<100;++i){e.b.push_back({1000.0-i,1.0+i});e.a.push_back({1001.0+i,2.0+i});}
    return e;
}
static DepthEvent delta(int64_t first,int64_t last) {
    DepthEvent e{}; e.uid=last;e.first_update_id=first;e.b={{999,3}};e.a={{1002,0}};
    return e;
}
static bool equals(const LimitOrderBook& a,const LimitOrderBook& b) {
    return a.ready() && b.ready() && a.update_id()==b.update_id() &&
           a.get_b()==b.get_b() && a.get_a()==b.get_a();
}
static void test(std::string scenario,DepthEvent fault){
    LimitOrderBook local,venue;
    require(local.upd_depth(snap(100))&&venue.upd_depth(snap(100)),"starting snapshot");
    FeatureEngine features(&local);
    require(local.upd_depth(delta(101,101))&&venue.upd_depth(delta(101,101)),"initial delta");
    require(features.get_fvec().size()==13,"feature output");
    auto duplicate=delta(101,101); duplicate.b={{1005,99}};
    require(!local.upd_depth(duplicate)&&equals(local,venue),"duplicate corrupts state");
    require(!local.upd_depth(fault),"bad update accepted");
    require(!local.ready()&&local.needs_rebootstrap()&&local.bid_depth()==0&&local.ask_depth()==0,"stale book remains exposed");
    require(features.get_fvec().empty(),"features emitted while unsynchronized");
    require(!local.upd_depth(delta(103,103))&&!local.ready(),"delta revived invalid book");
    auto rebuilt=snap(200);rebuilt.b[1].s=7; rebuilt.a[1].s=9;
    require(venue.upd_depth(rebuilt),"valid venue snapshot");
    features.reset();
    require(local.upd_depth(rebuilt)&&equals(local,venue),"rebuild mismatch");
    require(local.upd_depth(delta(201,202))&&venue.upd_depth(delta(201,202))&&equals(local,venue),"after rebuild mismatch");
    require(local.bid_depth()==100 && local.ask_depth()==99,"unexpected depth");
    for(int i=0;i<100;++i){
        const double bid_expected=i==1?3.0:1.0+i;
        require(local.get_b().at(1000.0-i)==bid_expected,"bad bid level");
        if(i==1) require(local.get_a().count(1002)==0,"deleted ask remains");
        else require(local.get_a().at(1001.0+i)==2.0+i,"bad ask level");
    }
    auto result=features.get_fvec();
    require(result.size()==13&&result.at("ofi")==0,"post-recovery feature reset");
    require(local.resyncs()==1,"unexpected resync count");
    std::cout<<"PASS "<<scenario<<": stale suppressed; invalidated; fresh snapshot; full-map equality; resumed at #202\n";
}
int main(){
    try{
        test("missing sequence",delta(103,103));
        test("malformed ID range",delta(103,102));
        auto nan=delta(102,102);nan.b[0].s=std::numeric_limits<double>::quiet_NaN();test("NaN quantity",nan);
        auto neg=delta(102,102);neg.a[0].s=-1;test("negative quantity",neg);
        auto crossed=delta(102,102);crossed.b={{1001,1.0}};test("locked/crossed book",crossed);
        auto empty=delta(102,102);empty.b.clear();empty.a.clear();
        for(int i=0;i<100;++i){empty.b.push_back({1000.0-i,0});}
        test("empty side",empty);
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
