# Contributing to BP-MDS

Thank you for looking at BP-MDS. This repository is the reference implementation for the ICPP 2026 paper.

## Before you start

1. Read the [README](README.md) and [getting started guide](docs/getting_started.md).
2. Build the solver and run the toy sample.
3. Open an issue before large changes so the intended behavior stays aligned with the paper.

## Development setup

Linux is the primary platform. macOS works with Homebrew GCC. Windows users should use WSL.

```bash
make                  # Linux, or macOS with Homebrew GCC
mkdir -p results/output/sample
./build/bucket_partitioned_mds \
  --alpha=30 \
  --rho=100 \
  --input=benchmarks/sample/toy.vrp \
  --output=results/output/sample/toy.sol
```

The solver prints a verification failure if capacity, coverage, or cost checks fail.

## Pull requests

- Keep solver logic changes separate from documentation or layout changes.
- Describe the instance, `--alpha`, `--rho`, thread count, and machine if you report timings.
- Include the toy sample command and the resulting cost.
- Do not commit the large `.vrp` sets. They belong on GitHub Releases.
- Do not commit `build/`, local `.sol` sweeps, or zip archives.

## Reporting results

Use the catalog in [`benchmarks/instances.csv`](benchmarks/instances.csv) and the published costs in [`results/README.md`](results/README.md). Gap is:

```text
gap = (cost - BKS) / BKS
```

## Code of collaboration

Be precise, cite the paper when you reuse the method, and keep experimental claims tied to a reproducible command.
