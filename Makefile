# Compiler (override on macOS: make CXX=g++-15)
CXX = g++

# Build flags:
#   -O3              speed optimizations
#   -march=native    use this machine's CPU features
#   -flto            link-time optimization
#   -std=c++17       C++17
#   -fopenmp         OpenMP parallelism
#   -Iinclude        look for headers in include/
#   -static-libstdc++  static-link libstdc++ (Linux clusters)
OMPFLAGS = -O3 -march=native -flto -std=c++17 -fopenmp -Iinclude -static-libstdc++

# Shared sources (everything under lib/ except the main Solver.cpp)
COMMON_SRC = src/main.cpp \
             lib/bucket_partitioned_mds/CVRP.cpp \
             lib/bucket_partitioned_mds/Solution.cpp \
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

$(TARGET): $(COMMON_SRC) lib/bucket_partitioned_mds/Solver.cpp
	@mkdir -p Bin
	$(CXX) $(OMPFLAGS) $^ -o $@
	@echo "Build successful: $@"

$(TARGET_SET): $(COMMON_SRC) scripts/ablation/Solver_cpp_set.cpp
	@mkdir -p Bin
	$(CXX) $(OMPFLAGS) $^ -o $@
	@echo "Build successful: $@"

$(TARGET_DFS): $(COMMON_SRC) scripts/ablation/Solver_Non_Lazy_DFS.cpp
	@mkdir -p Bin
	$(CXX) $(OMPFLAGS) $^ -o $@
	@echo "Build successful: $@"

$(TARGET_BFS): $(COMMON_SRC) scripts/ablation/Solver_BFS.cpp
	@mkdir -p Bin
	$(CXX) $(OMPFLAGS) $^ -o $@
	@echo "Build successful: $@"

$(TARGET_BKT): $(COMMON_SRC) scripts/ablation/Solver_buckets.cpp
	@mkdir -p Bin
	$(CXX) $(OMPFLAGS) $^ -o $@
	@echo "Build successful: $@"

# Remove everything in build/
clean:
	rm -rf build/*
	@echo "Cleaned build/"

.PHONY: all bench_marking clean
