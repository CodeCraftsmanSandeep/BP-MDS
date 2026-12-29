# Releases

## Current data release

| Field | Value |
|:------|:------|
| Tag | `inputs-v1` |
| Title | Benchmark inputs (Synthetic + FILO2) |
| Published | 2026-08-07 |
| Assets | `CVRPLIB.zip`, `FILO2.zip`, `Synthetic.zip` |
| Body | `.` |

The archives themselves match the 310-instance catalog. The GitHub release page does not yet describe them.

## What a complete `inputs-v1` description should say

Use this text on the existing release. Do not change the tag if the assets stay the same.

```markdown
## BP-MDS benchmark inputs (`inputs-v1`)

These archives contain the 310 capacity-only Euclidean CVRP instances used in the ICPP 2026 paper.

| Asset | Instances | Unpack result |
|:------|----------:|:--------------|
| CVRPLIB.zip | 130 | `CVRPLIB/` |
| FILO2.zip | 20 | `FILO2/I/` |
| Synthetic.zip | 160 | `Synthetic/` |

### Download

```bash
gh release download inputs-v1 -R CodeCraftsmanSandeep/BP-MDS
unzip CVRPLIB.zip -d benchmarks/
unzip FILO2.zip -d benchmarks/
unzip Synthetic.zip -d benchmarks/
```

Each zip already contains its top-level folder. Unpack into `benchmarks/`.

Catalog: `benchmarks/instances.csv`  
Paper: https://doi.org/10.1145/3832810.3832887  
Code: https://github.com/CodeCraftsmanSandeep/BP-MDS
```

## Cleanup still needed on GitHub

These items live on GitHub, so they are not changed by the local branch:

1. Replace the release body `.` with the notes above.
2. Rename the release title so it includes CVRPLIB, for example `Benchmark inputs (CVRPLIB + FILO2 + Synthetic)`.
3. Delete the leftover draft release that still uses the tag name `inputs-v1`.
4. Rebuild the zip files without `__MACOSX/` entries and `.DS_Store`. The current archives contain those macOS metadata files. They do not change the 130 / 20 / 160 instance counts.
5. Add SHA-256 checksums next to the assets.

## Software release

There is no `v1.0.0` source release yet. After the paper artifact is frozen, publish a solver release separately from the input archives, for example `v1.0.0`, with build instructions and the citation.
