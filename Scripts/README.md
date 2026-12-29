# Scripts

Helper scripts for inputs, benchmarks, and BKS route plots.

## BKS route plots (quick)

From the **repo root**:

```bash
bash scripts/bks_plots/run_bks_plots.sh --pdf --html
```

Creates/activates `.venv`, installs deps, runs both plotters, then deactivates.

| Output | Contents |
|:-------|:---------|
| `results/bks_plots/separated/` | Individual plots for all of `benchmarks/` (mirrored layout) |
| `results/bks_plots/combined/` | Side-by-side AGS pair plots |

PNG only: `bash scripts/bks_plots/run_bks_plots.sh`  
`--html` → separated only; `--pdf` → both.

### Manual plotters

```bash
python scripts/bks_plots/routes_plotter.py \
  Inputs results/bks_plots/separated --pdf --html

python scripts/bks_plots/routes_plotter_combined.py \
  benchmarks/CVRPLIB/AGS results/bks_plots/combined --pdf
```

## output_parser.py

```bash
python scripts/bks_plots/output_parser.py --vrp_file path.vrp --exe_out path.exe_sol
```

## batch_solve.py

```bash
python scripts/bks_plots/batch_solve.py \
  --input_dir path_to_vrps \
  --exe path_to_solver \
  --output_dir path_to_output
```

## Parambatch_solve.py

```bash
python scripts/bks_plots/Parambatch_solve.py \
  --input_dir path_to_vrps \
  --exe path_to_solver \
  --output_dir path_to_output \
  --alpha={10,20,30} --rho={1,10}
```

## More

- Instance generation: [`instance_generation/`](instance_generation/)
- Instance catalog: [`../benchmarks/README.md`](../benchmarks/README.md)
