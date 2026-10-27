#include <algorithm>

#include "../common.h"

int main(int argc, char** argv) {
  Args a{argc, argv};
  size_t rows = a.get("rows", 1 << 20), dim = a.get("dim", 64);
  size_t batch = a.get("batch", 200000), pool = a.get("pool", 32);
  int reps = a.get("reps", 1);
  std::string dist = a.gets("dist", "uniform");
  double alpha = a.getf("alpha", 1.05);
  bool sorted = a.get("sorted", 0);
  Rng rng(6);

  float* table = alloc<float>(rows * dim);
  fill_random(table, rows * dim, rng);
  uint32_t* idx = alloc<uint32_t>(batch * pool);
  // Output rows are written to a 1024-bag ring buffer: a [200000][dim] output would add
  // a 50 MB write stream that has nothing to do with the gather we want to study.
  const size_t OUTB = std::min<size_t>(batch, 1024);
  float* out = alloc<float>(OUTB * dim);

  if (dist == "zipf") {
    Zipf z(rows, alpha, rng);
    for (size_t i = 0; i < batch * pool; i++) idx[i] = z.sample(rng);
  } else {
    for (size_t i = 0; i < batch * pool; i++) idx[i] = rng.below(rows);
  }
  if (sorted)
    for (size_t b = 0; b < batch; b++) std::sort(idx + b * pool, idx + (b + 1) * pool);

  roi_begin();
  for (int rep = 0; rep < reps; rep++)
    for (size_t b = 0; b < batch; b++) {
      float* o = out + (b % OUTB) * dim;
      for (size_t t = 0; t < dim; t++) o[t] = 0;
      for (size_t p = 0; p < pool; p++) {
        const float* row = table + (size_t)idx[b * pool + p] * dim;
        for (size_t t = 0; t < dim; t++) o[t] += row[t];
      }
    }
  roi_end();
  report(("embedding_" + dist + (sorted ? "_sorted" : "")).c_str(), 4 * (rows * dim + batch * pool + OUTB * dim),
         checksum(out, OUTB * dim));
}
