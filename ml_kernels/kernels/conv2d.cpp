#include "../common.h"

int main(int argc, char** argv) {
  Args a{argc, argv};
  size_t C = a.get("c", 64), K = a.get("k", 64), H = a.get("h", 56), R = a.get("r", 3);
  int reps = a.get("reps", 1);
  std::string mode = a.gets("mode", "direct");
  size_t W = H, OH = H - R + 1, OW = W - R + 1;
  Rng rng(3);

  float* in = alloc<float>(C * H * W);
  float* wt = alloc<float>(K * C * R * R);
  float* out = alloc<float>(K * OH * OW);
  fill_random(in, C * H * W, rng);
  fill_random(wt, K * C * R * R, rng);
  size_t foot = 4 * (C * H * W + K * C * R * R + K * OH * OW);

  if (mode == "direct") {
    roi_begin();
    for (int rep = 0; rep < reps; rep++)
      for (size_t k = 0; k < K; k++)
        for (size_t c = 0; c < C; c++)
          for (size_t oh = 0; oh < OH; oh++)
            for (size_t r = 0; r < R; r++)
              for (size_t s = 0; s < R; s++) {
                float w = wt[((k * C + c) * R + r) * R + s];
                const float* ip = in + (c * H + oh + r) * W + s;
                float* op = out + (k * OH + oh) * OW;
                for (size_t ow = 0; ow < OW; ow++) op[ow] += w * ip[ow];
              }
    roi_end();
  } else if (mode == "im2col") {
    size_t CRS = C * R * R, P = OH * OW;
    float* col = alloc<float>(CRS * P);
    foot += 4 * CRS * P;
    roi_begin();
    for (int rep = 0; rep < reps; rep++) {
      phase_mark(1);  // phase 1: im2col copy
      for (size_t c = 0; c < C; c++)
        for (size_t r = 0; r < R; r++)
          for (size_t s = 0; s < R; s++) {
            float* dst = col + ((c * R + r) * R + s) * P;
            for (size_t oh = 0; oh < OH; oh++)
              for (size_t ow = 0; ow < OW; ow++) dst[oh * OW + ow] = in[(c * H + oh + r) * W + ow + s];
          }
      phase_mark(2);  // phase 2: GEMM  out[K][P] += wt[K][CRS] x col[CRS][P]  (ikj order)
      for (size_t k = 0; k < K; k++)
        for (size_t q = 0; q < CRS; q++) {
          float w = wt[k * CRS + q];
          const float* cp = col + q * P;
          float* op = out + k * P;
          for (size_t p = 0; p < P; p++) op[p] += w * cp[p];
        }
    }
    roi_end();
  } else {
    fprintf(stderr, "unknown --mode\n");
    return 1;
  }
  report(("conv2d_" + mode).c_str(), foot, checksum(out, K * OH * OW));
}
