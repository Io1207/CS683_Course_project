#include "../common.h"

int main(int argc, char** argv) {
  Args a{argc, argv};
  size_t n = a.get("n", 256);
  int reps = a.get("reps", 1);
  size_t T = a.get("tile", 32);
  std::string mode = a.gets("mode", "ijk");
  Rng r(2);
  float *A = alloc<float>(n * n), *B = alloc<float>(n * n), *C = alloc<float>(n * n);
  fill_random(A, n * n, r);
  fill_random(B, n * n, r);

  roi_begin();
  for (int rep = 0; rep < reps; rep++) {
    if (mode == "ijk") {
      for (size_t i = 0; i < n; i++)
        for (size_t j = 0; j < n; j++) {
          float s = 0;
          for (size_t k = 0; k < n; k++) s += A[i * n + k] * B[k * n + j];
          C[i * n + j] = s;
        }
    } else if (mode == "ikj") {
      for (size_t i = 0; i < n; i++)
        for (size_t k = 0; k < n; k++) {
          float aik = A[i * n + k];
          for (size_t j = 0; j < n; j++) C[i * n + j] += aik * B[k * n + j];
        }
    } else if (mode == "tiled") {
      for (size_t ii = 0; ii < n; ii += T)
        for (size_t kk = 0; kk < n; kk += T)
          for (size_t jj = 0; jj < n; jj += T)
            for (size_t i = ii; i < std::min(ii + T, n); i++)
              for (size_t k = kk; k < std::min(kk + T, n); k++) {
                float aik = A[i * n + k];
                for (size_t j = jj; j < std::min(jj + T, n); j++) C[i * n + j] += aik * B[k * n + j];
              }
    } else if (mode == "bt") {
      for (size_t i = 0; i < n; i++)
        for (size_t j = 0; j < n; j++) {
          float s = 0;
          for (size_t k = 0; k < n; k++) s += A[i * n + k] * B[j * n + k];
          C[i * n + j] = s;
        }
    } else {
      fprintf(stderr, "unknown --mode\n");
      return 1;
    }
  }
  roi_end();
  report(("gemm_" + mode).c_str(), 12 * n * n, checksum(C, n * n));
}
