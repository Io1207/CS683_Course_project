// Boundary hints from RASP (L1D) to an L2 prefetcher (spp_hint), keyed by (cpu, IP)
#ifndef RASP_HINTS_H
#define RASP_HINTS_H

#include <array>
#include <cstdint>

namespace rasp_hints
{
constexpr std::size_t MAX_CPUS = 16;
constexpr std::size_t ENTRIES = 1024;

struct hint {
  uint64_t ip = 0;
  uint16_t end_off = 0; // block index within the page where the run ends
  int8_t dir = 0; // +1 / -1; 0 = no valid hint
};

inline std::array<std::array<hint, ENTRIES>, MAX_CPUS> table{};

// RASP's own prefetch requests carry no IP at L2, so their hint rides in the prefetch
// metadata: bits 31..24 = MAGIC, bit 8 = direction (1 = negative), bits 7..0 = end_off
constexpr uint32_t MAGIC = 0xA5u << 24;
inline uint32_t encode(uint16_t end_off, int8_t dir) { return MAGIC | (dir < 0 ? 0x100u : 0u) | (end_off & 0xFFu); }
inline bool decode(uint32_t meta, hint& out)
{
  if ((meta & 0xFF000000u) != MAGIC)
    return false;
  out.ip = 0;
  out.end_off = static_cast<uint16_t>(meta & 0xFFu);
  out.dir = (meta & 0x100u) ? -1 : 1;
  return true;
}

inline std::size_t index(uint64_t ip) { return (ip ^ (ip >> 10) ^ (ip >> 20)) % ENTRIES; }

inline void publish(std::size_t cpu, uint64_t ip, uint16_t end_off, int8_t dir) { table[cpu % MAX_CPUS][index(ip)] = hint{ip, end_off, dir}; }
inline void clear(std::size_t cpu, uint64_t ip)
{
  auto& h = table[cpu % MAX_CPUS][index(ip)];
  if (h.ip == ip)
    h.dir = 0;
}
inline const hint* lookup(std::size_t cpu, uint64_t ip)
{
  const auto& h = table[cpu % MAX_CPUS][index(ip)];
  return (h.ip == ip && h.dir != 0) ? &h : nullptr;
}
}

#endif
