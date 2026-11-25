#include "rasp.h"

#include <algorithm>
#include <cstdlib>
#include <numeric>

#include <fmt/core.h>

#include "cache.h"
#include "rasp_hints.h"

namespace
{
inline uint64_t hash_ip(uint64_t ip) { return (ip ^ (ip >> 7) ^ (ip >> 15)); }
inline std::size_t filter_idx(uint64_t block) { return (block ^ (block >> 10) ^ (block >> 20)) % rasp::FILTER_SIZE; }
inline uint64_t blocks_per_page() { return PAGE_SIZE / BLOCK_SIZE; }
bool has_feature(const std::string& list, const std::string& f)
{
  std::size_t pos = 0;
  while (pos <= list.size()) {
    auto end = list.find(',', pos);
    if (end == std::string::npos)
      end = list.size();
    if (list.compare(pos, end - pos, f) == 0)
      return true;
    pos = end + 1;
  }
  return false;
}
} // namespace

void rasp::prefetcher_initialize()
{
  at_stlb = intern_->NAME.find("STLB") != std::string::npos;
  const char* feat = std::getenv("RASP_FEATURES");
  feature_str = feat ? feat : "";
  f_fill2 = !at_stlb && has_feature(feature_str, "fill2");
  f_late = !at_stlb && has_feature(feature_str, "late");
  f_hint = !at_stlb && has_feature(feature_str, "hint");
  if (at_stlb) {
    active = has_feature(feature_str, "tlb");
  } else {
    const char* l1 = std::getenv("RASP_L1");
    active = !(l1 && std::string{l1} == "0");
  }
  fmt::print("RASP[{}] active: {} features: '{}'\n", intern_->NAME, active, feature_str);
}

rasp::entry& rasp::lookup(uint64_t ip, bool& hit)
{
  auto begin = table.begin() + static_cast<long>((hash_ip(ip) % SETS) * WAYS);
  auto end = begin + WAYS;
  auto found = std::find_if(begin, end, [ip](const entry& e) { return e.valid && e.ip == ip; });
  hit = (found != end);
  if (!hit) {
    found = std::min_element(begin, end, [](const entry& a, const entry& b) { return a.valid != b.valid ? !a.valid : a.lru < b.lru; });
    *found = entry{};
    found->valid = true;
    found->ip = ip;
  }
  found->lru = ++tick;
  return *found;
}

void rasp::throttle()
{
  if (epoch_issued < EPOCH)
    return;
  const double acc = static_cast<double>(epoch_useful) / static_cast<double>(epoch_issued);
  if (acc < 0.25)
    max_dist = std::max(MIN_DIST, max_dist / 2);
  else if (acc > 0.5)
    max_dist = std::min(MAX_DIST, max_dist * 2);
  epoch_issued = epoch_useful = 0;
}

int rasp::issue(uint64_t block, uint64_t from_block, bool want_l1, const entry& owner, uint32_t meta)
{
  auto& slot = filter[filter_idx(block)];
  const bool upgrade = (slot.tag == block + 1) && !slot.l1 && want_l1;
  if (slot.tag == block + 1 && !upgrade)
    return PF_DUP;

  // at the STLB a prefetch must fill the STLB itself; at L1D, fill L1D only when wanted and the MSHRs have room
  const bool fill_l1 = at_stlb || (want_l1 && intern_->get_mshr_occupancy_ratio() < 0.5);
  if (!prefetch_line(champsim::address{block << LOG2_BLOCK_SIZE}, fill_l1, f_hint ? meta : 0)) {
    ++st_pq_fail;
    return PF_FAIL;
  }
  slot.tag = block + 1;
  slot.owner = static_cast<uint16_t>(&owner - table.data());
  slot.l1 = fill_l1;
  ++st_issued;
  ++epoch_issued;
  if (upgrade)
    ++st_upgrade;
  if (!fill_l1)
    ++st_l2only;
  if ((block / blocks_per_page()) != (from_block / blocks_per_page()))
    ++st_cross_page;
  throttle();
  return PF_NEW;
}

bool rasp::on_lattice(uint64_t start, int64_t stride, uint64_t block, int64_t& pos)
{
  if (stride == 0)
    return false;
  const auto d = static_cast<int64_t>(block - start);
  if (d % stride != 0)
    return false;
  pos = d / stride;
  return true;
}

void rasp::feedback(entry& e)
{
  const int total = e.fb_late + e.fb_timely + e.fb_early;
  if (total < FB_EPOCH)
    return;
  if (2 * e.fb_late > total)
    e.dist_adj = std::min(e.dist_adj + ADJ_STEP, ADJ_MAX);
  else if (4 * e.fb_early > total)
    e.dist_adj = std::max(e.dist_adj - ADJ_STEP, -MAX_DIST);
  e.fb_late = e.fb_timely = e.fb_early = 0;
}

int rasp::eff_dist(const entry& e, int64_t seen) const
{
  int d = static_cast<int>(std::clamp<int64_t>(MIN_DIST + seen / 2, MIN_DIST, max_dist));
  if (f_late)
    d = std::clamp(d + e.dist_adj, 1, max_dist + ADJ_MAX);
  return d;
}

uint32_t rasp::run_meta(const entry& e, uint64_t run_first) const
{
  if (!f_hint || e.run_stride == 0 || e.len_conf < 1)
    return 0;
  const uint64_t end = run_first + static_cast<uint64_t>(e.run_len * e.run_stride);
  if (run_first / blocks_per_page() != end / blocks_per_page())
    return 0;
  return rasp_hints::encode(static_cast<uint16_t>(end % blocks_per_page()), e.run_stride > 0 ? 1 : -1);
}

void rasp::publish_hint(const entry& e)
{
  if (!f_hint)
    return;
  const auto cpu = static_cast<std::size_t>(intern_->cpu);
  if (e.stride != 0 && e.len_conf >= 1 && e.stride == e.run_stride) {
    const uint64_t s = e.run_start + static_cast<uint64_t>(e.minpos * e.stride);
    const uint64_t end = e.run_start + static_cast<uint64_t>((e.minpos + e.run_len) * e.stride);
    if (s / blocks_per_page() == end / blocks_per_page()) {
      rasp_hints::publish(cpu, e.ip, static_cast<uint16_t>(end % blocks_per_page()), e.stride > 0 ? 1 : -1);
      ++st_hints;
      return;
    }
  }
  rasp_hints::clear(cpu, e.ip);
}

// The current run ended: learn its length and the stride from the previous run's start
void rasp::end_run(entry& e)
{
  if (e.stride == 0)
    return;
  const int64_t len = e.maxpos - e.minpos;
  const uint64_t start = e.run_start + static_cast<uint64_t>(e.minpos * e.stride);
  if (len == 0) {
    if (e.len_conf > 0)
      --e.len_conf;
    return;
  }
  ++st_runs;

  if (e.stride == e.run_stride && std::abs(len - e.run_len) <= 1) {
    e.len_conf = std::min(e.len_conf + 1, LEN_CONF_MAX);
    e.run_len = std::max(e.run_len, len);
  } else if (e.len_conf > 0) {
    --e.len_conf;
  } else {
    e.run_len = len;
    e.run_stride = e.stride;
  }

  if (e.prev_valid) {
    const auto J = static_cast<int64_t>(start - e.prev_start);
    if (J != 0 && J == e.outer)
      e.out_conf = std::min(e.out_conf + 1, OUT_CONF_MAX);
    else if (e.out_conf > 0)
      --e.out_conf;
    else
      e.outer = J;
  }

  e.prev_valid = true;
  e.prev_start = start;
  e.prev_stride = e.stride;
  e.prev_min = 0;
  e.prev_max = len;
}

void rasp::start_run(entry& e, uint64_t block)
{
  e.run_start = block;
  e.minpos = e.maxpos = e.front_l1 = e.front_any = 0;
  e.first_delta = 0;
  e.out_m = 0;
  const bool shape_known = e.len_conf >= 1 && e.run_stride != 0;
  e.stride = shape_known ? e.run_stride : 0;

  if (shape_known && e.out_conf >= 1 && e.outer != 0 && e.prev_valid) {
    const uint64_t expected = e.prev_start + static_cast<uint64_t>(e.outer);
    int64_t pos = 0;
    if (on_lattice(expected, e.run_stride, block, pos) && std::abs(pos) <= WINDOW) {
      e.out_base = expected;
      e.out_m = 1;
      e.out_k = 0;
      int deg = std::max(1, OUTER_DEGREE * max_dist / MAX_DIST);
      if (f_late)
        deg += e.dist_adj / 8;
      if (f_fill2)
        deg *= 2; // runs beyond the first go to L2 only
      e.out_deg = std::clamp(deg, 1, 8);
      pump_outer(e, 2 * MAX_ISSUE_PER_ACCESS);
    }
  }
}

void rasp::pump_outer(entry& e, int budget)
{
  const int64_t last_k = std::min<int64_t>(e.run_len, MAX_RUN_PF - 1);
  while (budget > 0 && e.out_m >= 1 && e.out_m <= e.out_deg) {
    const uint64_t pf = e.out_base + static_cast<uint64_t>(e.out_m * e.outer + e.out_k * e.run_stride);
    const bool want_l1 = !f_fill2 || e.out_m == 1;
    const int r = issue(pf, e.out_base, want_l1, e, run_meta(e, e.out_base + static_cast<uint64_t>(e.out_m * e.outer)));
    if (r == PF_FAIL)
      break;
    if (r == PF_NEW) {
      --budget;
      ++st_outer;
    }
    if (++e.out_k > last_k) {
      e.out_k = 0;
      ++e.out_m;
    }
  }
  if (e.out_m > e.out_deg)
    e.out_m = 0;
}

// Inside a run: keep the lookahead ahead of the furthest access, bounded by the predicted run end
void rasp::advance(entry& e)
{
  const int64_t seen = e.maxpos - e.minpos;
  const bool predicted = e.len_conf >= 1 && e.stride == e.run_stride && seen < e.run_len;
  if (seen < CONF_ISSUE && !predicted)
    return;
  if (e.len_conf >= 1 && e.stride == e.run_stride && e.run_len <= SHORT_RUN)
    return;

  const int dist = eff_dist(e, seen);
  const int64_t limit = predicted ? e.minpos + e.run_len : INT64_MAX;
  const int64_t t_l1 = std::min<int64_t>(e.maxpos + (f_fill2 ? std::min<int64_t>(NEAR_DIST, dist) : dist), limit);
  const int64_t t_any = std::min<int64_t>(e.maxpos + (f_fill2 ? FAR_FACTOR * dist : dist), limit);
  if (predicted && e.maxpos + dist > limit)
    ++st_bounded;

  const uint64_t here = e.run_start + static_cast<uint64_t>(e.maxpos * e.stride);
  auto block_at = [&e](int64_t k) { return e.run_start + static_cast<uint64_t>(k * e.stride); };
  const uint32_t meta = (e.stride == e.run_stride) ? run_meta(e, block_at(e.minpos)) : 0;
  e.front_l1 = std::max(e.front_l1, e.maxpos);
  e.front_any = std::max({e.front_any, e.front_l1});

  int budget = MAX_ISSUE_PER_ACCESS + (f_fill2 ? 1 : 0);
  while (budget > 0 && e.front_l1 < t_l1) {
    const int r = issue(block_at(e.front_l1 + 1), here, true, e, meta);
    if (r == PF_FAIL)
      return;
    if (r == PF_NEW) {
      --budget;
      ++st_inner;
    }
    ++e.front_l1;
  }
  e.front_any = std::max(e.front_any, e.front_l1);
  while (budget > 0 && e.front_any < t_any) {
    const int r = issue(block_at(e.front_any + 1), here, false, e, meta);
    if (r == PF_FAIL)
      return;
    if (r == PF_NEW) {
      --budget;
      ++st_inner;
    }
    ++e.front_any;
  }
}

uint32_t rasp::prefetcher_cache_operate(champsim::address addr, champsim::address ip, uint8_t cache_hit, bool useful_prefetch, access_type type,
                                        uint32_t metadata_in)
{
  if (!active || (type != access_type::LOAD && type != access_type::RFO))
    return metadata_in;

  const uint64_t block = addr.to<uint64_t>() >> LOG2_BLOCK_SIZE;

  if (auto& slot = filter[filter_idx(block)]; slot.tag == block + 1) {
    ++st_useful;
    ++epoch_useful;
    if (f_late && slot.l1) {
      entry& owner = table[slot.owner];
      if (cache_hit) {
        ++owner.fb_timely;
        ++st_timely;
      } else {
        ++owner.fb_late;
        ++st_late;
      }
      feedback(owner);
    }
    slot.tag = 0;
  }

  bool hit = false;
  entry& e = lookup(ip.to<uint64_t>(), hit);
  if (!hit) {
    e.run_start = block;
    return metadata_in;
  }

  int64_t pos = 0;
  if (e.stride != 0) {
    if (on_lattice(e.run_start, e.stride, block, pos) && pos >= e.minpos - WINDOW && pos <= e.maxpos + WINDOW) {
      e.minpos = std::min(e.minpos, pos);
      if (pos > e.maxpos) {
        e.maxpos = pos;
        advance(e);
      }
      pump_outer(e, MAX_ISSUE_PER_ACCESS);
      publish_hint(e);
      return metadata_in;
    }
  } else {
    const auto d = static_cast<int64_t>(block - e.run_start);
    if (d == 0 || d == e.first_delta)
      return metadata_in;
    if (e.first_delta == 0) {
      e.first_delta = d;
      return metadata_in;
    }
    const int64_t g = std::gcd(std::abs(d), std::abs(e.first_delta));
    if (std::max(std::abs(d), std::abs(e.first_delta)) / g <= WINDOW) {
      const int64_t big = std::abs(d) >= std::abs(e.first_delta) ? d : e.first_delta;
      e.stride = big > 0 ? g : -g;
      e.minpos = std::min<int64_t>({0, d / e.stride, e.first_delta / e.stride});
      e.maxpos = std::max<int64_t>({0, d / e.stride, e.first_delta / e.stride});
      advance(e);
      publish_hint(e);
      return metadata_in;
    }
  }

  if (e.prev_valid && on_lattice(e.prev_start, e.prev_stride, block, pos) && pos >= e.prev_min - WINDOW && pos <= e.prev_max + WINDOW)
    return metadata_in;

  end_run(e);
  start_run(e, block);
  publish_hint(e);
  return metadata_in;
}

uint32_t rasp::prefetcher_cache_fill(champsim::address addr, long set, long way, uint8_t prefetch, champsim::address evicted_addr, uint32_t metadata_in)
{
  if (!active || !f_late)
    return metadata_in;
  const uint64_t block = evicted_addr.to<uint64_t>() >> LOG2_BLOCK_SIZE;
  if (block == 0)
    return metadata_in;
  if (auto& slot = filter[filter_idx(block)]; slot.tag == block + 1 && slot.l1) {
    // a prefetched block left the L1D before any demand access: too early (or useless)
    entry& owner = table[slot.owner];
    ++owner.fb_early;
    ++st_early;
    feedback(owner);
    slot.tag = 0;
  }
  return metadata_in;
}

void rasp::prefetcher_final_stats()
{
  if (!active)
    return;
  fmt::print("RASP[{}] issued: {} useful: {} ({:.1f}%) inner: {} outer: {} bounded: {} runs: {} cross_page: {} pq_fail: {} final_max_dist: {}\n",
             intern_->NAME, st_issued, st_useful, st_issued ? 100.0 * static_cast<double>(st_useful) / static_cast<double>(st_issued) : 0.0, st_inner,
             st_outer, st_bounded, st_runs, st_cross_page, st_pq_fail, max_dist);
  fmt::print("RASP[{}] features: '{}' l2_only: {} upgrades: {} late: {} timely: {} early_evict: {} hints: {}\n", intern_->NAME, feature_str, st_l2only,
             st_upgrade, st_late, st_timely, st_early, st_hints);
}
