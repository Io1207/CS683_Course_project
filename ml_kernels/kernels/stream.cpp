#include "../common.h"

int main(int argc, char** argv) {
  Args a{argc, argv};
  size_t n = a.get("n", 1 << 20);
  int reps = a.get("reps", 10);
  std::string mode = a.gets("mode", "relu");
  Rng r(1);

  if (mode == "relu") {
    float *x = alloc<float>(n), *y = alloc<float>(n);
    fill_random(x, n, r);
    roi_begin();
    for (int k = 0; k < reps; k++) {
      for (size_t i = 0; i < n; i++) y[i] = x[i] > 0 ? x[i] : 0.0f;
      x[k % n] += 1e-3f;  // stop the compiler hoisting the loop out of `reps`
    }
    roi_end();
    report("stream_relu", 8 * n, checksum(y, n));
  } else if (mode == "adam") {
    float *w = alloc<float>(n), *g = alloc<float>(n), *m = alloc<float>(n), *v = alloc<float>(n);
    fill_random(w, n, r);
    fill_random(g, n, r);
    const float lr = 1e-3f, b1 = 0.9f, b2 = 0.999f, eps = 1e-8f;
    roi_begin();
    for (int k = 0; k < reps; k++) {
      for (size_t i = 0; i < n; i++) {
        m[i] = b1 * m[i] + (1 - b1) * g[i];
        v[i] = b2 * v[i] + (1 - b2) * g[i] * g[i];
        w[i] -= lr * m[i] / (std::sqrt(v[i]) + eps);
      }
    }
    roi_end();
    report("stream_adam", 16 * n, checksum(w, n));
  } else {
    fprintf(stderr, "unknown --mode\n");
    return 1;
  }
}
