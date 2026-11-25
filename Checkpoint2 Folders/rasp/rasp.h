#ifndef RASP_H
#define RASP_H

#include <array>
#include <cstdint>
#include <string>

#include "address.h"
#include "champsim.h"
#include "modules.h"

struct rasp : public champsim::modules::prefetcher {
  static constexpr std::size_t SETS = 64, WAYS = 4;
  static constexpr int MIN_DIST = 2, MAX_DIST = 16;
  static constexpr int MAX_ISSUE_PER_ACCESS = 2;
  static constexpr int OUTER_DEGREE = 4;
  static constexpr int MAX_RUN_PF = 16; // blocks prefetched per future run
  static constexpr int CONF_ISSUE = 2; // positions seen before inner issue
  static constexpr int64_t SHORT_RUN = 8; // threshold for inner prefetch
  static constexpr int LEN_CONF_MAX = 3, OUT_CONF_MAX = 3;
  static constexpr int64_t WINDOW = 16; // tolerated reordering, in strides (fix for the out of order deltas issue)
  static constexpr std::size_t FILTER_SIZE = 1024;  // recent-prefetch filter
  static constexpr uint64_t EPOCH = 512; // prefetches per throttle epoch
  static constexpr int64_t NEAR_DIST = 4; // strides ahead that fill L1D
  static constexpr int FAR_FACTOR = 2; // L2 lookahead = FAR_FACTOR * dist
  static constexpr int FB_EPOCH = 32; // feedback events per adjustment
  static constexpr int ADJ_STEP = 4, ADJ_MAX = 32; // distance adjustment, in strides

  struct entry {
    bool valid = false;
    uint64_t ip = 0, lru = 0;
    int64_t stride = 0; // 0 -> unknown as of now
    uint64_t run_start = 0;
    int64_t minpos = 0, maxpos = 0;
    int64_t front_l1 = 0, front_any = 0;
    int64_t first_delta = 0;
    bool prev_valid = false;
    uint64_t prev_start = 0;
    int64_t prev_stride = 0, prev_min = 0, prev_max = 0;
    int64_t run_stride = 0, run_len = 0;
    int len_conf = 0;
    int64_t outer = 0;
    int out_conf = 0;
    // pending future-run prefetches: run m (1..out_deg) ahead, position k
    uint64_t out_base = 0;
    int out_m = 0, out_deg = 0;
    int64_t out_k = 0;
    // late/early feedback
    int fb_late = 0, fb_timely = 0, fb_early = 0;
    int dist_adj = 0;
  };

  struct filter_entry {
    uint64_t tag = 0; // block + 1, 0 = empty
    uint16_t owner = 0;
    bool l1 = false;
  };

  std::array<entry, SETS * WAYS> table{};
  std::array<filter_entry, FILTER_SIZE> filter{};
  uint64_t tick = 0;

  int max_dist = MAX_DIST;
  uint64_t epoch_issued = 0, epoch_useful = 0;

  // configuration (from the environment in prefetcher_initialize)
  bool active = true, at_stlb = false;
  bool f_fill2 = false, f_late = false, f_hint = false;
  std::string feature_str;

  // stats
  uint64_t st_issued = 0, st_useful = 0, st_inner = 0, st_outer = 0, st_bounded = 0, st_pq_fail = 0, st_cross_page = 0, st_runs = 0;
  uint64_t st_l2only = 0, st_upgrade = 0, st_late = 0, st_timely = 0, st_early = 0, st_hints = 0;

  using champsim::modules::prefetcher::prefetcher;

  void prefetcher_initialize();
  uint32_t prefetcher_cache_operate(champsim::address addr, champsim::address ip, uint8_t cache_hit, bool useful_prefetch, access_type type,
                                    uint32_t metadata_in);
  uint32_t prefetcher_cache_fill(champsim::address addr, long set, long way, uint8_t prefetch, champsim::address evicted_addr, uint32_t metadata_in);
  void prefetcher_final_stats();

private:
  enum issue_result { PF_FAIL = 0, PF_NEW, PF_DUP };
  entry& lookup(uint64_t ip, bool& hit);
  int issue(uint64_t block, uint64_t from_block, bool want_l1, const entry& owner, uint32_t meta = 0);
  uint32_t run_meta(const entry& e, uint64_t run_first) const;
  void end_run(entry& e);
  void start_run(entry& e, uint64_t block);
  void advance(entry& e);
  void pump_outer(entry& e, int budget);
  void throttle();
  void feedback(entry& e);
  void publish_hint(const entry& e);
  int eff_dist(const entry& e, int64_t seen) const;
  static bool on_lattice(uint64_t start, int64_t stride, uint64_t block, int64_t& pos);
};

#endif
