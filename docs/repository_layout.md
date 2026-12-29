# Repository layout

```text
BP-MDS/
├── README.md
├── LICENSE
├── CONTRIBUTING.md
├── CITATION.cff
├── CHANGELOG.md
├── Makefile
├── include/                 # public headers
├── src/                     # solver entry point
├── lib/                     # solver, I/O, utilities
├── benchmarks/              # sample instances and the 310-instance catalog
├── results/                 # published costs, sample solutions, route plots
├── scripts/                 # plotting, batch solving, ablation sources
├── paper/                   # ICPP 2026 LaTeX sources
├── website/                 # overview site published at GitHub Pages
├── docs/                    # getting started, algorithm, benchmarks, releases
└── .github/workflows/       # Pages deploy and Linux build
```

## Build outputs

`make` writes binaries to `build/`. That directory is gitignored.

## Large files

Route-plot PNGs under `results/bks_plots/` make the repository large. They are kept so the README and paper figures stay viewable without regenerating plots. `.gitattributes` marks those generated files so GitHub language statistics stay focused on the C++ solver.

## Naming convention

Project files and directories use `snake_case`:

- directories: `bucket_partitioned_mds/`, `bks_plots/`, `sample/`
- C++ and Python sources: `main.cpp`, `command_line_args.h`, `routes_plotter.py`
- docs: `getting_started.md`, `repository_layout.md`

These names stay as they are because they are external standards:

- community files: `README.md`, `LICENSE`, `CONTRIBUTING.md`, `CHANGELOG.md`, `CITATION.cff`, `Makefile`
- official benchmark set and instance names: `CVRPLIB/`, `FILO2/`, `Synthetic/`, `X-n101-k25.vrp`
- vendored ACM and website libraries

## Historical names

This layout replaces the earlier `Src/`, `Include/`, `Lib/`, `Inputs/`, `Results/`, `Scripts/`, `Latex/`, and `Site/Slides/` names. Script path strings were updated to match. Solver algorithms were not changed.
