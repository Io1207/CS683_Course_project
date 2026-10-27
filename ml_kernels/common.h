#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
__attribute__((noinline)) void roi_begin() {
  const char* e = getenv("ROI_EXIT");
  if (e && *e && *e != '0') exit(0);
  asm volatile("" ::: "memory");
}
__attribute__((noinline)) void roi_end() { asm volatile("" ::: "memory"); }
__attribute__((noinline)) void phase_mark(int id) { asm volatile("" ::"r"(id) : "memory"); }
}

struct Args {
  int argc;
  char** argv;
  long get(const char* key, long def) const {
    size_t n = strlen(key);
    for (int i = 1; i < argc; i++)
      if (!strncmp(argv[i], "--", 2) && !strncmp(argv[i] + 2, key, n) && argv[i][2 + n] == '=')
        return strtol(argv[i] + 3 + n, nullptr, 0);
    return def;
  }
  double getf(const char* key, double def) const {
    size_t n = strlen(key);
    for (int i = 1; i < argc; i++)
      if (!strncmp(argv[i], "--", 2) && !strncmp(argv[i] + 2, key, n) && argv[i][2 + n] == '=')
        return strtod(argv[i] + 3 + n, nullptr);
    return def;
  }
  std::string gets(const char* key, const char* def) const {
    size_t n = strlen(key);
    for (int i = 1; i < argc; i++)
      if (!strncmp(argv[i], "--", 2) && !strncmp(argv[i] + 2, key, n) && argv[i][2 + n] == '=')
        return std::string(argv[i] + 3 + n);
    return def;
  }
};

template <typename T>
T* alloc(size_t n) {
  void* p = nullptr;
  size_t bytes = ((n * sizeof(T) + 4095) / 4096) * 4096;
  if (posix_memalign(&p, 4096, bytes ? bytes : 4096)) {
    fprintf(stderr, "alloc failed (%zu bytes)\n", bytes);
    exit(1);
  }
  memset(p, 0, bytes);
  return static_cast<T*>(p);
}

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed ? seed : 0x9E3779B97F4A7C15ull) {}
  uint64_t next() {
    s ^= s >> 12;
    s ^= s << 25;
    s ^= s >> 27;
    return s * 0x2545F4914F6CDD1Dull;
  }
  double uniform() { return (next() >> 11) * (1.0 / 9007199254740992.0); }
  uint32_t below(uint32_t n) { return (uint32_t)(uniform() * n); }
};

struct Zipf {
  std::vector<double> cdf;
  std::vector<uint32_t> perm;
  Zipf(uint32_t n, double s, Rng& r) : cdf(n), perm(n) {
    double sum = 0;
    for (uint32_t i = 0; i < n; i++) sum += 1.0 / std::pow(i + 1.0, s), cdf[i] = sum;
    for (auto& c : cdf) c /= sum;
    for (uint32_t i = 0; i < n; i++) perm[i] = i;
    for (uint32_t i = n - 1; i > 0; i--) std::swap(perm[i], perm[r.below(i + 1)]);
  }
  uint32_t sample(Rng& r) {
    double u = r.uniform();
    size_t lo = 0, hi = cdf.size() - 1;
    while (lo < hi) {
      size_t mid = (lo + hi) / 2;
      if (cdf[mid] < u) lo = mid + 1; else hi = mid;
    }
    return perm[lo];
  }
};

inline void fill_random(float* a, size_t n, Rng& r) {
  for (size_t i = 0; i < n; i++) a[i] = (float)(r.uniform() - 0.5);
}

inline void report(const char* name, size_t footprint_bytes, double checksum) {
  fprintf(stderr, "[%s] footprint=%.1f KiB checksum=%.6g\n", name, footprint_bytes / 1024.0, checksum);
}

template <typename T>
inline double checksum(const T* a, size_t n) {
  double s = 0;
  for (size_t i = 0; i < n; i += 1 + n / 4096) s += (double)a[i];
  return s;
}
