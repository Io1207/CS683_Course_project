#include "../common.h"

int main(int argc, char** argv) {
  Args a{argc, argv};
  size_t stride = a.get("stride", 64), S = a.get("streams", 1), N = a.get("accesses", 1 << 16);
  int reps = a.get("reps", 1);
  size_t step = stride / sizeof(float);
  size_t region = N * step;  // floats per stream
  float* base = alloc<float>(S * region);
  Rng rng(8);
  for (size_t i = 0; i < S * region; i += 16) base[i] = (float)rng.uniform();

  double acc = 0;
  roi_begin();
  for (int rep = 0; rep < reps; rep++)
    for (size_t i = 0; i < N; i++)
      for (size_t s = 0; s < S; s++) acc += base[s * region + i * step];
  roi_end();
  report("stride_probe", S * region * sizeof(float), acc);
}
