<h1 align="center">BP-MDS</h1>
<p align="center">
  <b>Bucket-Partitioned MDS</b><br/>
  Million-scale approximate CVRP in minutes via parallel divide-and-conquer
</p>

<p align="center">
  <img src="docs/assets/bp_mds_pipeline.gif" alt="Animated BP-MDS pipeline: customers, angular buckets, MST, and routes" width="920"/>
</p>

<p align="center">
  <a href="https://doi.org/10.1145/3832810.3832887"><img alt="Paper" src="https://img.shields.io/badge/Paper-ICPP%202026-b31b1b?style=for-the-badge"/></a>
  <a href="https://codecraftsmansandeep.github.io/BP-MDS/"><img alt="Overview" src="https://img.shields.io/badge/Overview-project%20site-0ea5e9?style=for-the-badge"/></a>
  <a href="https://github.com/CodeCraftsmanSandeep/BP-MDS/releases/tag/inputs-v1"><img alt="Inputs" src="https://img.shields.io/badge/Data-inputs--v1-2ea44f?style=for-the-badge"/></a>
  <img alt="C++17" src="https://img.shields.io/badge/C%2B%2B-17-00599C?style=for-the-badge&logo=cplusplus&logoColor=white"/>
  <img alt="OpenMP" src="https://img.shields.io/badge/OpenMP-parallel-e6522c?style=for-the-badge"/>
  <img alt="License" src="https://img.shields.io/badge/License-MIT-yellow?style=for-the-badge"/>
</p>

<p align="center">
  <a href="https://doi.org/10.1145/3832810.3832887">Paper</a> ·
  <a href="https://codecraftsmansandeep.github.io/BP-MDS/">Overview</a> ·
  <a href="#quick-start">Quick start</a> ·
  <a href="docs/">Docs</a> ·
  <a href="benchmarks/">310 instances</a> ·
  <a href="results/">Results</a> ·
  <a href="#citation">Citation</a>
</p>

BP-MDS solves the Capacitated Vehicle Routing Problem (CVRP) by splitting the plane into depot-centered angular buckets, building an MST in each bucket, and searching randomized DFS tours in parallel with OpenMP. The ICPP 2026 paper reports solutions for instances with up to **5 million customers in 8 minutes**.

This project was benchmarked on the **IIT Madras HPC Cluster**. The paper experiments used a dual-socket Intel Xeon Gold 6248 node with 40 logical cores and 192 GB of RAM, compiled with GCC 9.2.0.

| | |
|:--|:--|
| **Paper** | [BP-MDS: Million-Scale Approximate CVRP in Minutes via Parallel Divide-and-Conquer](https://doi.org/10.1145/3832810.3832887) · ICPP 2026, Singapore |
| **Overview** | [https://codecraftsmansandeep.github.io/BP-MDS/](https://codecraftsmansandeep.github.io/BP-MDS/) |
| **Code** | [https://github.com/CodeCraftsmanSandeep/BP-MDS](https://github.com/CodeCraftsmanSandeep/BP-MDS) |
| **Inputs** | [Release `inputs-v1`](https://github.com/CodeCraftsmanSandeep/BP-MDS/releases/tag/inputs-v1) |

---

## Why BP-MDS

| | |
|:--|:--|
| **Angular buckets** | Sectors of width **α** turn one huge CVRP into many smaller ones |
| **MDS core** | MST + **ρ** randomized DFS tours, then intra-route 2-opt |
| **OpenMP** | Buckets run concurrently on multi-core nodes |
| **Million scale** | Built for FILO2 and synthetic instances, not only classic CVRPLIB sizes |

Published headline numbers from the paper:

- **20×–60×** speedup over ParMDS
- **100×** (1 thread) and **2370×** (40 threads) speedup over HGS-CVRP
- **8.51%** geometric mean optimality gap

---

## How it flows

The implementation starts at [`src/main.cpp`](src/main.cpp) and continues in [`lib/bucket_partitioned_mds/`](lib/bucket_partitioned_mds/).

```mermaid
flowchart LR
  A[".vrp instance"] --> B["Parse and init"]
  B --> C["Partition by α"]
  C --> D["MST per bucket"]
  D --> E["ρ randomized DFS"]
  E --> F["2-opt, merge, verify"]
  F --> G[".sol file"]
```

1. Load customers, demands, and capacity from a `.vrp` file  
2. Partition the plane into angular buckets of width `α`  
3. Build an MST in each bucket  
4. Draw `ρ` randomized DFS tours and keep the best  
5. Merge, verify capacity and coverage, write `.sol`

Details: [docs/algorithm.md](docs/algorithm.md)

---

## Figures

<p align="center">
  <img src="results/assets/2_d_partitions_refined.png" alt="Angular bucket partitions from the depot" width="920"/>
</p>

<p align="center">
  <img src="results/bks_plots/combined/bks_Antwerp1_Antwerp2_combined.png" alt="Antwerp1 vs Antwerp2 BKS routes" width="920"/>
</p>

<p align="center"><sub>Best-known Antwerp routes. More plots: <code>results/bks_plots/</code></sub></p>

---

## Quick start

```bash
# Build. On Linux this uses g++. On macOS, plain make selects Homebrew GCC.
make
./build/bucket_partitioned_mds --help

# Solve the toy sample
mkdir -p results/output/sample
./build/bucket_partitioned_mds \
  --alpha=30 \
  --rho=100 \
  --input=benchmarks/sample/toy.vrp \
  --output=results/output/sample/toy.sol
```

| Flag | Role |
|:-----|:-----|
| `--alpha` | Partition angle in degrees (`0 < α ≤ 360`) |
| `--rho` | Randomized DFS iterations per bucket |
| `--input` | Path to a `.vrp` file |
| `--output` | Where to write the `.sol` |
| `--help` | Print usage and exit |

Flags accept either `--alpha=30` or `--alpha 30`.

Full walkthrough: [docs/getting_started.md](docs/getting_started.md)

### Download the 310 benchmark instances

```bash
gh release download inputs-v1 -R CodeCraftsmanSandeep/BP-MDS
unzip CVRPLIB.zip -d benchmarks/
unzip FILO2.zip -d benchmarks/
unzip Synthetic.zip -d benchmarks/
```

Each zip already contains `CVRPLIB/`, `FILO2/`, or `Synthetic/`. Unpack into `benchmarks/`. The archives contain `.vrp` files only. Plotting needs a matching `.sol`: sample solutions live in `results/output/sample/`, and other instances need a solver run first. See [docs/benchmarks.md](docs/benchmarks.md).

---

## Platforms

| Platform | Status | Notes |
|:---------|:-------|:------|
| **Linux / IIT Madras HPC** | Primary | Cluster target. OpenMP and `/proc` memory stats work as designed |
| **macOS** | Local use | Plain `make` uses Homebrew GCC. Solve works. **Memory numbers in `.sol` are not trustworthy on macOS** |
| **Windows** | WSL | Use Ubuntu under WSL and follow the Linux steps |

> **macOS memory warning:** On a Mac, `Maximum memory difference during solving (MB)` can be wildly wrong. A toy run can report thousands of MB because the solver reads Linux `/proc/self/status` and converts `ru_maxrss` as if it were kilobytes. Ignore the MB field on macOS. Use a Linux machine, including the IIT Madras HPC Cluster, when you need published memory numbers.

---

## Repository map

```text
BP-MDS/
├── src/ · include/ · lib/     # solver
├── benchmarks/                # samples + 310-instance catalog
├── results/                   # costs, gaps, route plots
├── scripts/                   # plots, batch runs, ablation sources
├── paper/                     # ICPP 2026 LaTeX sources
├── website/                   # overview site
├── docs/                      # guides
└── Makefile
```

Ablation binaries: `make bench_marking` (sources in [`scripts/ablation/`](scripts/ablation/)).

---

## Documentation

| | |
|:--|:--|
| Getting started | [`docs/getting_started.md`](docs/getting_started.md) |
| Algorithm | [`docs/algorithm.md`](docs/algorithm.md) |
| Instance catalog | [`benchmarks/README.md`](benchmarks/README.md) |
| Per-instance costs and gaps | [`results/README.md`](results/README.md) |
| Scripts | [`scripts/README.md`](scripts/README.md) |
| Paper sources | [`paper/`](paper/) |
| Release notes draft | [`docs/releases.md`](docs/releases.md) |

---

## Citation

```bibtex
@inproceedings{Reddy2026BPMDS,
  title     = {BP-MDS: Million-Scale Approximate CVRP in Minutes via Parallel Divide-and-Conquer},
  author    = {Reddy, Chekkala Sandeep and P, Lakshya Rani and Singh, Somesh and Muniasamy, Rajesh Pandian and Nasre, Rupesh},
  booktitle = {Proceedings of the 55th International Conference on Parallel Processing (ICPP '26)},
  year      = {2026},
  doi       = {10.1145/3832810.3832887}
}
```

Machine-readable citation: [`CITATION.cff`](CITATION.cff)

---

## Contributing and license

Contributions are welcome. Read [CONTRIBUTING.md](CONTRIBUTING.md) before opening a pull request.

The solver is released under the [MIT License](LICENSE). The paper is published by ACM under CC BY; cite the DOI above when you use the method.

<p align="center">
  <i>Partition the plane. Search each bucket. Scale to millions of customers.</i>
</p>
