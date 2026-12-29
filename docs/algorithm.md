# Algorithm

BP-MDS is a parallel divide-and-conquer heuristic for the Capacitated Vehicle Routing Problem (CVRP).

## Problem

A fleet of identical vehicles starts at one depot, visits every customer exactly once, and returns. Each vehicle has capacity `Q`. Travel cost is Euclidean distance. The objective is the total route length.

## Pipeline

The implementation follows [`src/main.cpp`](../src/main.cpp):

1. Parse `--alpha`, `--rho`, `--input`, and `--output`.
2. Load the CVRP instance.
3. Partition the plane into angular buckets of width `α` around the depot.
4. Build an MST in each bucket.
5. Draw `ρ` randomized DFS tours from that MST and keep the best feasible set of routes.
6. Apply intra-route 2-opt, merge bucket solutions, verify, and write the `.sol` file.

```text
.vrp → parse → angular buckets → MST → ρ DFS tours → 2-opt → verify → .sol
```

## Why the split works at million scale

Best-known city routes radiate from the depot. A cone of width `α` follows one petal of that flower. Each cone is a smaller CVRP and can run on its own cores.

A dense distance matrix for 5 million customers is impractical: about `n²/2` edges. BP-MDS never materializes that matrix. Prim's algorithm asks for a Euclidean length only when it tests an edge, and each bucket stores an MST with `n − 1` edges.

## Parameters

- **α** controls bucket width. Smaller α creates more buckets and more parallel work, and can raise the gap if a natural route is split.
- **ρ** controls search effort inside a bucket. Larger ρ usually lowers cost and increases runtime.

Published per-instance α values are listed in [`results/README.md`](../results/README.md).

## What the solver checks

After the search, [`Solution::verify`](../lib/bucket_partitioned_mds/solution.cpp) checks:

1. Every route respects capacity `Q`.
2. Every customer appears in exactly one route.
3. The reported cost matches the Euclidean length of the routes.

## Paper

Full proofs, ablations, and scaling plots are in the ICPP 2026 paper:

- DOI: [10.1145/3832810.3832887](https://doi.org/10.1145/3832810.3832887)
- Sources: [`paper/`](../paper/)
- Overview: [https://codecraftsmansandeep.github.io/BP-MDS/](https://codecraftsmansandeep.github.io/BP-MDS/)
