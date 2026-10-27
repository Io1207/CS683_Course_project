UNAME_S := $(shell uname -s)
UNAME_M := $(shell uname -m)
BASEFLAGS := -O2 -g -std=c++17 -Wall -Wno-sign-compare
ifeq ($(UNAME_S)-$(UNAME_M),Linux-x86_64)
  CXXFLAGS ?= $(BASEFLAGS) -march=x86-64-v2 -no-pie -fno-pie
  TRACEABLE := yes
else
  CXXFLAGS ?= $(BASEFLAGS)
  TRACEABLE := no
endif
CXX    ?= g++
LDLIBS := -lm

ifeq ($(TRACEABLE),no)
  $(info NOTE: building on $(UNAME_S)/$(UNAME_M) — fine for `make check`, but Pin tracing needs x86-64 Linux.)
endif

KERNELS := stream gemm conv2d norm attention embedding spmm stride_probe training_step
BINS    := $(addprefix bin/,$(KERNELS))

all: $(BINS)

bin/%: kernels/%.cpp common.h | bin
	$(CXX) $(CXXFLAGS) -o $@ $< $(LDLIBS)

bin:
	mkdir -p bin

check: all
	./scripts/smoke_test.sh

clean:
	rm -rf bin

.PHONY: all check clean
