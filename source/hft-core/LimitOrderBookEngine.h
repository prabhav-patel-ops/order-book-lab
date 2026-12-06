#pragma once
#include <cmath>
#include <map>
#include <string>
#include <cstdint>
#include <cstddef>
#include <functional>
#include <iostream>
#include "types.h"

class LimitOrderBook {
private:
    std::map<double, double, std::greater<double>> b_map;
    std::map<double, double, std::less<double>> a_map;
    bool is_synchronized = false;
    int64_t last_update_id = -1;
    bool rebootstrap_requested = false;
    uint64_t resync_count = 0;
    uint64_t invalid_update_count = 0;
    uint64_t crossed_book_count = 0;
    std::string last_warning;
    bool simulate_gap = false;
    int depth_updates_processed = 0;

    bool trigger_rebootstrap(const std::string& reason) {
        std::cerr << "[LOB ERROR] " << reason << ". Triggering re-bootstrap...\n";
        rebootstrap_requested = true;
        is_synchronized = false;
        ++resync_count;
        last_warning = reason;
        b_map.clear();
        a_map.clear();
        depth_updates_processed = 0;
        return false;
    }

    static bool valid_levels(const std::vector<PriceLevel>& levels) {
        for (const auto& level : levels) {
            if (!std::isfinite(level.p) || !std::isfinite(level.s) ||
                level.p <= 0 || level.s < 0) return false;
        }
        return true;
    }

    template <class Side>
    static void apply_levels(Side& side, const std::vector<PriceLevel>& levels) {
        for (const auto& level : levels) {
            if (level.s == 0) side.erase(level.p);
            else side[level.p] = level.s;
        }
    }

public:
    // False means the event did not advance usable book state; do not emit a tick.
    bool upd_depth(const DepthEvent& e) {
        if (!e.is_snapshot && !is_synchronized) return false;

        if (!e.is_snapshot) {
            if (e.first_update_id < 0 || e.uid < e.first_update_id) {
                ++invalid_update_count;
                return trigger_rebootstrap("Invalid depth update ID range");
            }
            if (e.uid <= last_update_id) return false; // stale or repeated
            if (simulate_gap && ++depth_updates_processed == 10) {
                return trigger_rebootstrap("Injected sequencing gap");
            }
            // At this point e.uid > last_update_id so last_update_id + 1 cannot overflow.
            if (e.first_update_id > last_update_id + 1) {
                return trigger_rebootstrap("Sequencing gap: expected a range covering " +
                    std::to_string(last_update_id + 1) + ", got U=" +
                    std::to_string(e.first_update_id));
            }
        }

        if (e.uid < 0 || !valid_levels(e.b) || !valid_levels(e.a)) {
            ++invalid_update_count;
            return trigger_rebootstrap("Invalid price, quantity or update ID");
        }
        if (e.is_snapshot) {
            b_map.clear();
            a_map.clear();
        }
        apply_levels(b_map, e.b);
        apply_levels(a_map, e.a);

        if (b_map.empty() || a_map.empty()) {
            return trigger_rebootstrap("One side of the book is empty");
        }
        if (b_bid() >= b_ask()) {
            ++crossed_book_count;
            return trigger_rebootstrap("Locked or crossed book");
        }

        last_update_id = e.uid;
        is_synchronized = true;
        rebootstrap_requested = false;
        last_warning.clear();
        if (e.is_snapshot) {
            depth_updates_processed = 0;
            std::cerr << "[LOB] Bootstrapped book from REST snapshot. lastUpdateId: "
                << last_update_id << "\n";
        }
        return true;
    }

    void reset_sync() {
        is_synchronized = false;
        rebootstrap_requested = false;
        last_update_id = -1;
        b_map.clear();
        a_map.clear();
        depth_updates_processed = 0;
    }

    bool needs_rebootstrap() const { return rebootstrap_requested; }
    uint64_t resyncs() const { return resync_count; }
    void set_simulate_gap(bool sim) { simulate_gap = sim; }
    bool is_sync() const { return is_synchronized; }
    int64_t update_id() const { return last_update_id; }

    double b_bid() const { return b_map.empty() ? 0.0 : b_map.begin()->first; }
    double b_ask() const { return a_map.empty() ? 0.0 : a_map.begin()->first; }
    double b_vol() const { return b_map.empty() ? 0.0 : b_map.begin()->second; }
    double a_vol() const { return a_map.empty() ? 0.0 : a_map.begin()->second; }
    bool ready() const { return is_synchronized && !b_map.empty() && !a_map.empty() && b_bid() < b_ask(); }
    double spread() const { return ready() ? b_ask() - b_bid() : 0.0; }
    size_t bid_depth() const { return b_map.size(); }
    size_t ask_depth() const { return a_map.size(); }
    uint64_t invalid_updates() const { return invalid_update_count; }
    uint64_t crossed_books() const { return crossed_book_count; }
    const std::string& warning() const { return last_warning; }

    const std::map<double, double, std::greater<double>>& get_b() const { return b_map; }
    const std::map<double, double, std::less<double>>& get_a() const { return a_map; }
};
