# Scripts

Helper scripts for instance generation, batch solving, paper figures, and BKS route plots.

Run every command from the **repository root**.

## BKS route plots

```bash
bash scripts/bks_plots/run_bks_plots.sh --pdf --html
```

Creates or activates `.venv`, installs `scripts/requirements.txt`, runs both plotters, then deactivates.

| Output | Contents |
|:-------|:---------|
| `results/bks_plots/separated/` | Individual plots for every instance under `benchmarks/` |
| `results/bks_plots/combined/` | Side-by-side AGS pair plots |

PNG only: `bash scripts/bks_plots/run_bks_plots.sh`  
`--html` writes separated HTML only. `--pdf` writes PDFs for both plotters.

### Manual plotters

```bash
python scripts/bks_plots/routes_plotter.py \
  benchmarks results/bks_plots/separated --pdf --html

python scripts/bks_plots/routes_plotter_combined.py \
  benchmarks/CVRPLIB/AGS results/bks_plots/combined --pdf
```

## output_parser.py

```bash
python scripts/bks_plots/output_parser.py --vrp_file path.vrp --exe_out path.exe_sol
```

## batch_solve.py

```bash
python scripts/batch_solve.py \
  --input_dir benchmarks/sample \
  --exe build/bucket_partitioned_mds \
  --output_dir /tmp/bpmds-batch \
  --alpha 30 \
  --rho 100
```

## param_batch_solve.py

```bash
python scripts/param_batch_solve.py \
  --input_dir path_to_vrps \
  --exe path_to_solver \
  --output_dir path_to_output \
  --alpha={10,20,30} --rho={1,10}
```

## Other helpers

| File | Role |
|:-----|:-----|
| `scripts/alpha_rho_sweep.py` | Sweep α / ρ and write CSV summaries under `outputs/` |
| `scripts/aggregate_min_cost.py` | Keep the minimum-cost row from those sweep CSVs |
| `scripts/make_paper_figures.py` | Rebuild paper figures into `plots/` |
| `scripts/cluster_experiment_pipeline.py` | Historical cluster experiment driver |
| `scripts/ablation/` | Ablation solver variants built by `make bench_marking` |
| `scripts/instance_generation/` | Synthetic XML-style instance generator |

`scripts/requirements.txt` lists `numpy`, `matplotlib`, `plotly`, `pandas`, and `seaborn`.

Plotters need a `.sol` next to each `.vrp`, or a matching file under `results/output/`. Release zips contain `.vrp` files only.

## More

- Instance generation: [`instance_generation/`](instance_generation/)
- Instance catalog: [`../benchmarks/README.md`](../benchmarks/README.md)
- Full documentation: [`../docs/`](../docs/)
