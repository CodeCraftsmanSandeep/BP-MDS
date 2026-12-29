<h1 align="center">BP-MDS</h1>
<p align="center">
  <b>Bucket-Partitioned MDS: CVRP Solver</b><br/>
  Million-scale <b>Capacitated Vehicle Routing</b> — partition the plane, conquer in parallel.
</p>

<p align="center">
  <img src="results/assets/2_d_partitions_refined.png" alt="Angular bucket partitions from the depot" width="920"/>
</p>

<p align="center">
  <img alt="C++17" src="https://img.shields.io/badge/C%2B%2B-17-00599C?style=for-the-badge&logo=cplusplus&logoColor=white"/>
  <img alt="OpenMP" src="https://img.shields.io/badge/Parallel-OpenMP-e6522c?style=for-the-badge"/>
  <img alt="Scale" src="https://img.shields.io/badge/Scale-10%E2%81%B6%2B%20customers-2ea44f?style=for-the-badge"/>
  <img alt="Linux" src="https://img.shields.io/badge/Primary-Linux%20cluster-FCC624?style=for-the-badge&logo=linux&logoColor=black"/>
</p>

<p align="center">
  <a href="#how-it-flows">Flow</a> ·
  <a href="#bks-routes-at-a-glance">Routes</a> ·
  <a href="#quick-start">Quick start</a> ·
  <a href="#platforms">Platforms</a> ·
  <a href="benchmarks">310 instances</a> ·
  <a href="results">Results</a>
</p>

---

### Why BP-MDS?

| | |
|:--|:--|
| **Angular buckets** | Depot-centered sectors (angle **α**) turn one huge CVRP into many smaller ones |
| **MDS core** | MST + **ρ** randomized DFS tours — simple, fast, parallel-friendly |
| **OpenMP** | Buckets (and DFS trials) run concurrently on multi-core nodes |
| **Million scale** | Built for synthetic & FILO2-sized instances, not only classic CVRPLIB toys |

---

## How it flows

The code follows this pipeline end-to-end (`src/main.cpp` → `lib/bucket_partitioned_mds/`):

1. **`.vrp` instance** — load customers, demands, capacity  
2. **Parse & init** — CLI args, OpenMP setup  
3. **Partition α** — angular buckets around the depot  
4. **MST / bucket** — spanning tree on each bucket  
5. **ρ × DFS** — randomized depth-first tours; keep the best  
6. **Merge · verify · `.sol`** — combine routes and write the solution  

**In one line:** *partition → MST → diversify DFS → parallel reduce → solution.*

---

## BKS routes at a glance (🌼 like pattern)

<p align="center">
  <img src="results/bks_plots/combined/BKS_Antwerp1_Antwerp2_combined.png" alt="Antwerp1 vs Antwerp2 BKS routes" width="920"/>
</p>

<p align="center"><sub>Antwerp — more under <code>results/bks_plots/</code></sub></p>

Regenerate figures:

```bash
bash scripts/bks_plots/run_bks_plots.sh --pdf --html
```

---

## Platforms

| Platform | Status | Notes |
|:---------|:-------|:------|
| **Linux** | ✅ Primary | Cluster target. OpenMP + memory stats work as designed |
| **macOS** | ✅ Local OK | `make CXX=g++-15` (Homebrew GCC). Solve works; `/proc` warning is harmless; **MB in `.sol` unreliable** |
| **Windows** | ❌ Native | Use **WSL** (Ubuntu) and follow Linux steps |

---

## Quick start

```bash
# Build  (macOS: add CXX=g++-15)
make                    # main solver → build/bucket_partitioned_mds
make bench_marking      # main + set / dfs / bfs / buckets variants
make clean              # wipe build/

# Solve the toy sample
mkdir -p results/output/Sample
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

Full benchmark catalog (**310** instances: CVRPLIB · FILO2 · Synthetic) → [`benchmarks/README.md`](benchmarks/README.md)  
Large `.vrp` sets ship as **GitHub Release** zips (folders are gitignored).

---

## Repository map

```text
BP-MDS/
├── src/main.cpp                 # CLI → solve → verify → print
├── include/ · lib/              # Solver, CVRP I/O, utils, OpenMP init
├── benchmarks/                      # Sample + catalog (CSV / README)
├── results/
│   ├── assets/                  # README figures (e.g. partitions)
│   ├── bks_plots/                # Route plots (combined / separated)
│   ├── Output/                  # Solver .sol outputs
│   ├── ExperimentalEvaluation/  # Experimental notes / extras
│   └── README.md                # Per-instance costs & gaps
├── scripts/
│   ├── ablation/        # Ablation solvers (set / dfs / bfs / buckets)
│   └── …                        # Plots & tooling
└── Makefile                     # make · make bench_marking · make clean
```

Ablation binaries: `make bench_marking` (sources in `scripts/ablation/`).

---

## Dive deeper

| | |
|:--|:--|
| Instance index & BKS | [`benchmarks/README.md`](benchmarks/README.md) |
| Per-instance results & gaps | [`results/README.md`](results/README.md) |
| Route plot pipeline | [`scripts/bks_plots/`](scripts/bks_plots/) |
| Sweep / scaling scripts | [`scripts/`](scripts/) |

---

<p align="center">
  <i>Partition hard. Search light. Scale far.</i>
</p>
