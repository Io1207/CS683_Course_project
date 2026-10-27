#include "../common.h"

int main(int argc, char** argv) {
  Args a{argc, argv};
  size_t L = a.get("L", 512), H = a.get("heads", 8), d = a.get("d", 64);
  int reps = a.get("reps", 1);
  size_t D = H * d;
  Rng rng(5);
  float *Q = alloc<float>(L * D), *K = alloc<float>(L * D), *V = alloc<float>(L * D), *O = alloc<float>(L * D);
  float* S = alloc<float>(L * L);
  fill_random(Q, L * D, rng);
  fill_random(K, L * D, rng);
  fill_random(V, L * D, rng);
  const float scale = 1.0f / std::sqrt((float)d);

  roi_begin();
  for (int rep = 0; rep < reps; rep++)
    for (size_t h = 0; h < H; h++) {
      const size_t off = h * d;
      phase_mark(1);
      for (size_t i = 0; i < L; i++)
        for (size_t j = 0; j < L; j++) {
          const float* q = Q + i * D + off;
          const float* k = K + j * D + off;
          float s = 0;
          for (size_t t = 0; t < d; t++) s += q[t] * k[t];
          S[i * L + j] = s * scale;
        }
      phase_mark(2);
      for (size_t i = 0; i < L; i++) {
        float* sr = S + i * L;
        float m = sr[0], sum = 0;
        for (size_t j = 1; j < L; j++) m = sr[j] > m ? sr[j] : m;
        for (size_t j = 0; j < L; j++) sum += (sr[j] = std::exp(sr[j] - m));
        float inv = 1.0f / sum;
        for (size_t j = 0; j < L; j++) sr[j] *= inv;
      }
      phase_mark(3);
      for (size_t i = 0; i < L; i++) {
        float* o = O + i * D + off;
        for (size_t t = 0; t < d; t++) o[t] = 0;
        for (size_t j = 0; j < L; j++) {
          float p = S[i * L + j];
          const float* v = V + j * D + off;
          for (size_t t = 0; t < d; t++) o[t] += p * v[t];
        }
      }
    }
  roi_end();
  report("attention", 16 * L * D + 4 * L * L, checksum(O, L * D));
}
