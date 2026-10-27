#include <algorithm>

#include "../common.h"

int main(int argc, char** argv) {
  Args a{argc, argv};
  size_t V = a.get("V", 1 << 18), deg = a.get("deg", 16), F = a.get("F", 32);
  size_t band = a.get("band", 64);
  double alpha = a.getf("alpha", 1.0);
  int reps = a.get("reps", 1);
  std::string graph = a.gets("graph", "random");
  Rng rng(7);

  // Build CSR (outside ROI). Degrees vary 1..2*deg so rows aren't perfectly regular.
  uint32_t* rowptr = alloc<uint32_t>(V + 1);
  for (size_t i = 0; i < V; i++) rowptr[i + 1] = rowptr[i] + 1 + rng.below(2 * deg - 1);
  size_t E = rowptr[V];
  uint32_t* col = alloc<uint32_t>(E);
  float* val = alloc<float>(E);
  Zipf* z = graph == "powerlaw" ? new Zipf(V, alpha, rng) : nullptr;
  for (size_t i = 0; i < V; i++) {
    for (uint32_t e = rowptr[i]; e < rowptr[i + 1]; e++) {
      if (graph == "banded") {
        long c = (long)i + (long)rng.below(2 * band + 1) - (long)band;
        col[e] = (uint32_t)std::min<long>(std::max<long>(c, 0), V - 1);
      } else if (z) {
        col[e] = z->sample(rng);
      } else {
        col[e] = rng.below(V);
      }
      val[e] = 1.0f / (rowptr[i + 1] - rowptr[i]);
    }
    std::sort(col + rowptr[i], col + rowptr[i + 1]);  // CSR convention: sorted within a row
  }
  float *X = alloc<float>(V * F), *Y = alloc<float>(V * F);
  fill_random(X, V * F, rng);

  roi_begin();
  for (int rep = 0; rep < reps; rep++)
    for (size_t i = 0; i < V; i++) {
      float* y = Y + i * F;
      for (size_t f = 0; f < F; f++) y[f] = 0;
      for (uint32_t e = rowptr[i]; e < rowptr[i + 1]; e++) {
        const float* x = X + (size_t)col[e] * F;
        float w = val[e];
        for (size_t f = 0; f < F; f++) y[f] += w * x[f];
      }
    }
  roi_end();
  report(("spmm_" + graph).c_str(), 8 * V * F + 8 * E + 4 * V, checksum(Y, V * F));
}
