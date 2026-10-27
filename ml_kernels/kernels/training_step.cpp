#include "../common.h"

int main(int argc, char** argv) {
  Args a{argc, argv};
  size_t B = a.get("batch", 512), IN = a.get("in", 128), OUT = a.get("out", 512);
  size_t rows = a.get("rows", 1 << 18), pool = a.get("pool", 16);
  int steps = a.get("steps", 4);
  std::string dist = a.gets("dist", "uniform");
  Rng rng(9);

  float* table = alloc<float>(rows * IN);
  fill_random(table, rows * IN, rng);
  float *W = alloc<float>(IN * OUT), *dW = alloc<float>(IN * OUT), *m = alloc<float>(IN * OUT),
        *v = alloc<float>(IN * OUT);
  fill_random(W, IN * OUT, rng);
  float *X = alloc<float>(B * IN), *dX = alloc<float>(B * IN);
  float *Hp = alloc<float>(B * OUT), *Hh = alloc<float>(B * OUT), *dH = alloc<float>(B * OUT);
  uint32_t* idx = alloc<uint32_t>((size_t)steps * B * pool);
  Zipf* z = dist == "zipf" ? new Zipf(rows, 1.05, rng) : nullptr;
  for (size_t i = 0; i < (size_t)steps * B * pool; i++) idx[i] = z ? z->sample(rng) : rng.below(rows);
  const float lr = 1e-3f;

  roi_begin();
  for (int st = 0; st < steps; st++) {
    const uint32_t* id = idx + (size_t)st * B * pool;

    phase_mark(1);
    for (size_t b = 0; b < B; b++) {
      float* x = X + b * IN;
      for (size_t t = 0; t < IN; t++) x[t] = 0;
      for (size_t p = 0; p < pool; p++) {
        const float* r = table + (size_t)id[b * pool + p] * IN;
        for (size_t t = 0; t < IN; t++) x[t] += r[t];
      }
    }

    phase_mark(2);
    for (size_t i = 0; i < B * OUT; i++) Hp[i] = 0;
    for (size_t b = 0; b < B; b++)
      for (size_t k = 0; k < IN; k++) {
        float xv = X[b * IN + k];
        for (size_t j = 0; j < OUT; j++) Hp[b * OUT + j] += xv * W[k * OUT + j];
      }

    phase_mark(3);
    for (size_t i = 0; i < B * OUT; i++) {
      Hh[i] = Hp[i] > 0 ? Hp[i] : 0;
      dH[i] = Hp[i] > 0 ? (Hh[i] - 0.1f) : 0;  // stand-in loss gradient through ReLU
    }

    phase_mark(4);  // dW[k][j] = sum_b X[b][k] * dH[b][j]   (k outer: X walked down a column)
    for (size_t k = 0; k < IN; k++) {
      float* dw = dW + k * OUT;
      for (size_t j = 0; j < OUT; j++) dw[j] = 0;
      for (size_t b = 0; b < B; b++) {
        float xv = X[b * IN + k];
        const float* dh = dH + b * OUT;
        for (size_t j = 0; j < OUT; j++) dw[j] += xv * dh[j];
      }
    }

    phase_mark(5);  // dX[b][k] = sum_j dH[b][j] * W[k][j]
    for (size_t b = 0; b < B; b++)
      for (size_t k = 0; k < IN; k++) {
        float s = 0;
        for (size_t j = 0; j < OUT; j++) s += dH[b * OUT + j] * W[k * OUT + j];
        dX[b * IN + k] = s;
      }

    phase_mark(6);
    for (size_t b = 0; b < B; b++)
      for (size_t p = 0; p < pool; p++) {
        float* r = table + (size_t)id[b * pool + p] * IN;
        const float* g = dX + b * IN;
        for (size_t t = 0; t < IN; t++) r[t] -= lr * g[t];
      }

    phase_mark(7);
    for (size_t i = 0; i < IN * OUT; i++) {
      m[i] = 0.9f * m[i] + 0.1f * dW[i];
      v[i] = 0.999f * v[i] + 0.001f * dW[i] * dW[i];
      W[i] -= lr * m[i] / (std::sqrt(v[i]) + 1e-8f);
    }
  }
  roi_end();
  size_t foot = 4 * (rows * IN + 4 * IN * OUT + 2 * B * IN + 3 * B * OUT);
  report("training_step", foot, checksum(W, IN * OUT) + checksum(table, rows * IN));
}
