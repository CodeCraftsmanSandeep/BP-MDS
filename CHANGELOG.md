# Changelog

All notable repository changes are recorded here.

## Unreleased

- Reorganized the repository into `src/`, `include/`, `lib/`, `benchmarks/`, `results/`, `scripts/`, `paper/`, `website/`, and `docs/`.
- Renamed project files and directories to one `snake_case` convention. Official benchmark names, community files, and vendored ACM sources kept their standard names.
- Renamed the root README to `README.md` and added paper, overview, citation, license, and contributing links.
- Added `LICENSE`, `CONTRIBUTING.md`, `CITATION.cff`, and documentation under `docs/`.
- Licensed the repository under CC BY 4.0, matching the ICPP 2026 paper (`\setcopyright{cc}`, `\setcctype{by}`).
- Pointed the GitHub Pages workflow at `website/`.
- Corrected release unpack instructions: zip archives already contain `CVRPLIB/`, `FILO2/`, and `Synthetic/`.
- Solver search logic is unchanged. CLI parsing, verification exit status, comments, and helper scripts were updated for local use.

## inputs-v1 — 2026-08-07

Published benchmark archives:

- `CVRPLIB.zip` — 130 instances
- `FILO2.zip` — 20 instances
- `Synthetic.zip` — 160 instances
