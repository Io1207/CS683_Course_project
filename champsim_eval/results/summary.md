### Speedup over base

| trace | spp_l2 |
|---|---|
| stream_relu_8M | 2.353 |
| gemm_ijk_n512 | 1.003 |
| gemm_ijk_n2048 | 0.989 |
| gemm_ikj_n1024 | 4.184 |
| gemm_tiled_n1024_t16 | – |
| conv_direct_c256 | 1.358 |
| softmax_c512K | – |
| attn_h16 | 1.962 |
| emb_uni_256K | 1.042 |
| emb_uni_256M | – |
| emb_zipf_256M | 1.105 |
| spmm_random_F32 | 1.449 |
| spmm_banded_F32 | 1.181 |
| train_uniform | 1.002 |
| **geomean** | 1.431 |

### Prefetch accuracy

| trace | spp_l2 |
|---|---|
| stream_relu_8M | 5.3% |
| gemm_ijk_n512 | 0.0% |
| gemm_ijk_n2048 | 0.1% |
| gemm_ikj_n1024 | 5.1% |
| gemm_tiled_n1024_t16 | – |
| conv_direct_c256 | 5.1% |
| softmax_c512K | – |
| attn_h16 | 17.7% |
| emb_uni_256K | 0.3% |
| emb_uni_256M | – |
| emb_zipf_256M | 5.5% |
| spmm_random_F32 | 14.6% |
| spmm_banded_F32 | 19.1% |
| train_uniform | 0.0% |
| **mean** | 6.6% |

### Prefetch coverage

| trace | spp_l2 |
|---|---|
| stream_relu_8M | 18.0% |
| gemm_ijk_n512 | 0.0% |
| gemm_ijk_n2048 | 0.0% |
| gemm_ikj_n1024 | 73.0% |
| gemm_tiled_n1024_t16 | – |
| conv_direct_c256 | 73.3% |
| softmax_c512K | – |
| attn_h16 | 52.9% |
| emb_uni_256K | 8.8% |
| emb_uni_256M | – |
| emb_zipf_256M | 23.4% |
| spmm_random_F32 | 15.9% |
| spmm_banded_F32 | 25.6% |
| train_uniform | 15.4% |
| **mean** | 27.8% |

### L1D demand MPKI

| trace | base | spp_l2 |
|---|---|---|
| stream_relu_8M | 127.191 | 81.420 |
| gemm_ijk_n512 | 144.835 | 144.768 |
| gemm_ijk_n2048 | 144.235 | 144.213 |
| gemm_ikj_n1024 | 95.826 | 53.971 |
| gemm_tiled_n1024_t16 | 65.212 | – |
| conv_direct_c256 | 10.105 | 6.056 |
| softmax_c512K | 3.158 | – |
| attn_h16 | 149.857 | 97.990 |
| emb_uni_256K | 55.220 | 55.656 |
| emb_uni_256M | 100.957 | – |
| emb_zipf_256M | 60.845 | 56.633 |
| spmm_random_F32 | 130.419 | 123.349 |
| spmm_banded_F32 | 12.413 | 12.311 |
| train_uniform | 39.399 | 40.103 |
| **mean** | 81.405 | 74.225 |

### L2C demand MPKI

| trace | base | spp_l2 |
|---|---|---|
| stream_relu_8M | 20.833 | 17.089 |
| gemm_ijk_n512 | 143.032 | 143.024 |
| gemm_ijk_n2048 | 142.978 | 142.976 |
| gemm_ikj_n1024 | 7.819 | 2.109 |
| gemm_tiled_n1024_t16 | 0.457 | – |
| conv_direct_c256 | 0.909 | 0.243 |
| softmax_c512K | 2.003 | – |
| attn_h16 | 10.304 | 4.851 |
| emb_uni_256K | 0.557 | 0.508 |
| emb_uni_256M | 10.581 | – |
| emb_zipf_256M | 5.222 | 4.002 |
| spmm_random_F32 | 9.352 | 7.862 |
| spmm_banded_F32 | 1.600 | 1.190 |
| train_uniform | 0.194 | 0.164 |
| **mean** | 25.417 | 29.456 |

### LLC demand MPKI

| trace | base | spp_l2 |
|---|---|---|
| stream_relu_8M | 20.833 | 11.097 |
| gemm_ijk_n512 | 0.034 | 0.018 |
| gemm_ijk_n2048 | 142.974 | 142.960 |
| gemm_ikj_n1024 | 7.819 | 0.178 |
| gemm_tiled_n1024_t16 | 0.457 | – |
| conv_direct_c256 | 0.909 | 0.020 |
| softmax_c512K | 1.495 | – |
| attn_h16 | 4.810 | 1.351 |
| emb_uni_256K | 0.189 | 0.037 |
| emb_uni_256M | 10.535 | – |
| emb_zipf_256M | 4.141 | 2.332 |
| spmm_random_F32 | 9.002 | 4.819 |
| spmm_banded_F32 | 1.600 | 0.771 |
| train_uniform | 0.147 | 0.147 |
| **mean** | 14.639 | 14.885 |

### DRAM traffic (normalized to base)

| trace | spp_l2 |
|---|---|
| stream_relu_8M | 1.000 |
| gemm_ijk_n512 | 1.001 |
| gemm_ijk_n2048 | 1.015 |
| gemm_ikj_n1024 | 1.000 |
| gemm_tiled_n1024_t16 | – |
| conv_direct_c256 | 1.000 |
| softmax_c512K | – |
| attn_h16 | 1.727 |
| emb_uni_256K | 1.000 |
| emb_uni_256M | – |
| emb_zipf_256M | 1.709 |
| spmm_random_F32 | 1.086 |
| spmm_banded_F32 | 1.000 |
| train_uniform | 1.014 |
| **geomean** | 1.115 |
