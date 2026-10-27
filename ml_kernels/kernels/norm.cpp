#include "../common.h"

int main(int argc, char** argv) {
  Args a{argc, argv};
  size_t R = a.get("rows", 256), N = a.get("cols", 1024);
  int reps = a.get("reps", 1);
  std::string mode = a.gets("mode", "softmax");
  Rng rng(4);
  float *x = alloc<float>(R * N), *y = alloc<float>(R * N);
  float *gamma = alloc<float>(N), *beta = alloc<float>(N);
  fill_random(x, R * N, rng);
  for (size_t j = 0; j < N; j++) gamma[j] = 1.0f, beta[j] = 0.0f;

  roi_begin();
  for (int rep = 0; rep < reps; rep++)
    for (size_t i = 0; i < R; i++) {
      const float* xr = x + i * N;
      float* yr = y + i * N;
      if (mode == "softmax") {
        float m = xr[0];
        for (size_t j = 1; j < N; j++) m = xr[j] > m ? xr[j] : m;
        float s = 0;
        for (size_t j = 0; j < N; j++) s += std::exp(xr[j] - m);
        float inv = 1.0f / s;
        for (size_t j = 0; j < N; j++) yr[j] = std::exp(xr[j] - m) * inv;
      } else {
        float mu = 0;
        for (size_t j = 0; j < N; j++) mu += xr[j];
        mu /= N;
        float var = 0;
        for (size_t j = 0; j < N; j++) var += (xr[j] - mu) * (xr[j] - mu);
        float inv = 1.0f / std::sqrt(var / N + 1e-5f);
        for (size_t j = 0; j < N; j++) yr[j] = (xr[j] - mu) * inv * gamma[j] + beta[j];
      }
    }
  roi_end();
  report(("norm_" + mode).c_str(), 8 * R * N + 8 * N, checksum(y, R * N));
}
