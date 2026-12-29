# Getting started

BP-MDS solves Euclidean capacity-only CVRP instances in `.vrp` format.

## Requirements

| Item | Notes |
|:-----|:------|
| C++17 compiler with OpenMP | `g++` on Linux; Homebrew GCC on macOS. Plain `make` selects it |
| `make` | Root [`Makefile`](../Makefile) |
| Optional Python 3 | Plotting and batch scripts |

Linux, including the IIT Madras HPC Cluster, is the primary platform. Memory statistics read `/proc/self/status`. On macOS the solve still runs, but the MB field in the `.sol` file is not reliable and should be ignored.

## Build

```bash
make                 # Linux, or macOS with Homebrew GCC
make bench_marking   # solver plus ablation binaries
make clean
./build/bucket_partitioned_mds --help
```

Binaries are written to `build/`:

- `build/bucket_partitioned_mds`
- `build/bucket_partitioned_mds_set`
- `build/bucket_partitioned_mds_dfs`
- `build/bucket_partitioned_mds_bfs`
- `build/bucket_partitioned_mds_buckets`

## Solve the toy sample

```bash
mkdir -p results/output/sample
./build/bucket_partitioned_mds \
  --alpha=30 \
  --rho=100 \
  --input=benchmarks/sample/toy.vrp \
  --output=results/output/sample/toy.sol
```

A second sample is in `benchmarks/sample/eg.vrp`.

## Command-line flags

| Flag | Required | Meaning |
|:-----|:---------|:--------|
| `--alpha=<degrees>` or `--alpha <degrees>` | yes | Partition angle. Must satisfy `0 < α ≤ 360`. |
| `--rho=<count>` or `--rho <count>` | yes | Randomized DFS trials per bucket. Must be positive. |
| `--input=<file>` or `--input <file>` | no | `.vrp` path. Defaults to stdin. |
| `--output=<file>` or `--output <file>` | no | Solution path. Defaults to stdout. Parent directories are created. |
| `--help` | no | Print usage and exit. |

## Solution file

```text
Execution time for solving (sec): ...
Maximum memory difference during solving (MB): ...
Cost: ...
Route #1: ...
Route #2: ...
```

Customer ids in each route are 0-based indices used by the solver. The depot is node 0 after parsing. The published sample outputs live in [`results/output/sample/`](../results/output/sample/).

## Next steps

- Download the 310 benchmark instances: [benchmarks](benchmarks.md)
- Read the method: [algorithm](algorithm.md)
- Reproduce tables: [results](../results/README.md)
