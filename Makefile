# Compiler
# Linux / IIT Madras HPC: the default g++ is GCC and supports -fopenmp.
# macOS: Apple's /usr/bin/g++ is Clang and rejects -fopenmp, so plain `make`
# selects Homebrew GCC when CXX was not overridden.
UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
  ifeq ($(origin CXX),default)
    BREW_GXX := $(firstword $(wildcard \
      /opt/homebrew/bin/g++-15 \
      /opt/homebrew/bin/g++-14 \
      /opt/homebrew/bin/g++-13 \
      /usr/local/bin/g++-15 \
      /usr/local/bin/g++-14 \
      /usr/local/bin/g++-13))
    ifneq ($(BREW_GXX),)
      CXX := $(BREW_GXX)
    else
      CXX := g++
    endif
  endif
endif

CXX ?= g++

# Build flags:
#   -O3              speed optimizations
#   -march=native    use this machine's CPU features
#   -flto            link-time optimization
#   -std=c++17       C++17
#   -fopenmp         OpenMP parallelism
#   -Iinclude        look for headers in include/
#   -static-libstdc++  static-link libstdc++ (Linux clusters)
OMPFLAGS = -O3 -march=native -flto -std=c++17 -fopenmp -Iinclude
ifeq ($(UNAME_S),Linux)
  OMPFLAGS += -static-libstdc++
endif

# Shared sources (everything under lib/ except the main Solver.cpp)
COMMON_SRC = src/main.cpp \
             lib/bucket_partitioned_mds/cvrp.cpp \
             lib/bucket_partitioned_mds/solution.cpp \
             lib/command_line_args.cpp \
             lib/initializer.cpp \
             $(shell find lib/utils -name '*.cpp')

# Main solver (default)
TARGET = build/bucket_partitioned_mds

# Benchmarking / ablation binaries
TARGET_SET = build/bucket_partitioned_mds_set
TARGET_DFS = build/bucket_partitioned_mds_dfs
TARGET_BFS = build/bucket_partitioned_mds_bfs
TARGET_BKT = build/bucket_partitioned_mds_buckets

BENCH_TARGETS = $(TARGET) $(TARGET_SET) $(TARGET_DFS) $(TARGET_BFS) $(TARGET_BKT)

# Default: main solver only
all: $(TARGET)

# All variants used for benchmarking
bench_marking: $(BENCH_TARGETS)

define check_compiler
	@if ! $(CXX) -fopenmp -x c++ -E - < /dev/null > /dev/null 2>&1; then \
	  echo "error: $(CXX) cannot compile with -fopenmp."; \
	  echo "On macOS install Homebrew GCC, then rerun make:"; \
	  echo "  brew install gcc"; \
	  echo "  make"; \
	  exit 1; \
	fi
endef

$(TARGET): $(COMMON_SRC) lib/bucket_partitioned_mds/solver.cpp
	$(check_compiler)
	@mkdir -p build
	$(CXX) $(OMPFLAGS) $^ -o $@
	@echo "Build successful: $@"

$(TARGET_SET): $(COMMON_SRC) scripts/ablation/solver_cpp_set.cpp
	$(check_compiler)
	@mkdir -p build
	$(CXX) $(OMPFLAGS) $^ -o $@
	@echo "Build successful: $@"

$(TARGET_DFS): $(COMMON_SRC) scripts/ablation/solver_non_lazy_dfs.cpp
	$(check_compiler)
	@mkdir -p build
	$(CXX) $(OMPFLAGS) $^ -o $@
	@echo "Build successful: $@"

$(TARGET_BFS): $(COMMON_SRC) scripts/ablation/solver_bfs.cpp
	$(check_compiler)
	@mkdir -p build
	$(CXX) $(OMPFLAGS) $^ -o $@
	@echo "Build successful: $@"

$(TARGET_BKT): $(COMMON_SRC) scripts/ablation/solver_buckets.cpp
	$(check_compiler)
	@mkdir -p build
	$(CXX) $(OMPFLAGS) $^ -o $@
	@echo "Build successful: $@"

# Remove everything in build/
clean:
	rm -rf build/*
	@echo "Cleaned build/"

.PHONY: all bench_marking clean
