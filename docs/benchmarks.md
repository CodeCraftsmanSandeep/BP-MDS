# Benchmarks

The paper evaluates **310** capacity-only Euclidean instances.

| Set | Count | Role |
|:----|------:|:-----|
| CVRPLIB | 130 | Classic instances with best-known solutions |
| FILO2 | 20 | Italian regional instances, about 20 thousand to 1 million customers |
| Synthetic | 160 | Uchoa-style XML instances, 10 customers to 5 million customers |

The catalog is [`benchmarks/instances.csv`](../benchmarks/instances.csv). Human-readable tables are in [`benchmarks/README.md`](../benchmarks/README.md).

## What ships in git

Only the two samples under `benchmarks/sample/` are committed. The 310 `.vrp` files are release assets because Synthetic alone is hundreds of megabytes uncompressed.

## Download and unpack

Release: [inputs-v1](https://github.com/CodeCraftsmanSandeep/BP-MDS/releases/tag/inputs-v1)

```bash
gh release download inputs-v1 -R CodeCraftsmanSandeep/BP-MDS
unzip CVRPLIB.zip -d benchmarks/
unzip FILO2.zip -d benchmarks/
unzip Synthetic.zip -d benchmarks/
```

Each archive already contains its set folder:

```text
CVRPLIB.zip  →  CVRPLIB/...
FILO2.zip    →  FILO2/I/*.vrp
Synthetic.zip → Synthetic/*.vrp
```

Unpack into `benchmarks/`, not into `benchmarks/CVRPLIB/`. After unpacking you should have:

```text
benchmarks/CVRPLIB/X/X-n101-k25.vrp
benchmarks/FILO2/I/Lazio.vrp
benchmarks/Synthetic/XML10_1173_01.vrp
```

These directories are gitignored. The release archives contain `.vrp` files only. They do not include `.sol` routes. Sample solutions are in `results/output/sample/`. For any other instance, run the solver to produce a `.sol` before plotting.

## Verified archive contents

The published `inputs-v1` assets contain:

| Archive | `.vrp` files | Matches catalog |
|:--------|-------------:|:----------------|
| `CVRPLIB.zip` | 130 | yes |
| `FILO2.zip` | 20 | yes |
| `Synthetic.zip` | 160 | yes |

FILO2 paths in the catalog use the `FILO2/I/<region>.vrp` layout, which matches the zip.

## Size classes

Instances are also labeled by customer count:

| Class | Meaning |
|:------|:--------|
| XS, S, M, L, XL, XXL, XXXL | Size bands used in the paper tables |

See the legend at the top of [`benchmarks/README.md`](../benchmarks/README.md).
