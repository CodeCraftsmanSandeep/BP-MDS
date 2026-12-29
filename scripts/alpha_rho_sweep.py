# -*- coding: utf-8 -*-

import csv
import os
import subprocess
import sys

import numpy as np

num_executions = 5
rho_values = [5000]

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
inputs_dir = os.path.join(REPO_ROOT, "benchmarks")
catalog_path = os.path.join(inputs_dir, "instances.csv")
output_base_dir = os.path.join(REPO_ROOT, "outputs")
binary_path = os.path.join(REPO_ROOT, "build", "bucket_partitioned_mds")

SIZE_FOLDERS = {"XS", "S", "M", "L", "XL", "XXL", "XXXL"}


def load_catalog(path):
    """Map instance file name -> (size, relative .vrp path)."""
    catalog = {}
    with open(path, newline="") as f:
        reader = csv.DictReader(f)
        for row in reader:
            rel_path = row["Path"].strip()
            catalog[os.path.basename(rel_path)] = (row["Size"].strip(), rel_path)
    return catalog


def alpha_values_for_size(size):
    if size in ("XS", "S"):
        return list(range(1, 360 + 1))
    if size == "M":
        return list(range(1, 180 + 1))
    if size == "L":
        return list(np.arange(0.5, 60 + 1e-6, 0.5))
    if size == "XL":
        return list(range(1, 60 + 1))
    if size in ("XXL", "XXXL"):
        values = list(np.arange(0.1, 2.0 + 1e-6, 0.1)) + list(range(3, 16))
        return [round(a, 2) for a in values]
    raise ValueError(f"Unknown size category: {size}")


def main():
    if not os.path.isfile(binary_path):
        print(f"Solver not found: {binary_path}. Run make first.", file=sys.stderr)
        return 1
    if not os.path.isfile(catalog_path):
        print(f"Catalog not found: {catalog_path}", file=sys.stderr)
        return 1

    catalog = load_catalog(catalog_path)
    os.makedirs(output_base_dir, exist_ok=True)

    found = 0
    for root, _, files in os.walk(inputs_dir):
        for file in files:
            if not file.endswith(".vrp"):
                continue
            if file not in catalog:
                # Sample instances are not part of the 310-instance sweep.
                continue

            size, _rel_path = catalog[file]
            if size not in SIZE_FOLDERS:
                print(f"Skipping {file}: unknown size {size}", file=sys.stderr)
                continue

            input_path = os.path.join(root, file)
            file_base = os.path.splitext(file)[0]
            output_subdir = os.path.join(output_base_dir, size, file_base)
            os.makedirs(output_subdir, exist_ok=True)
            csv_path = os.path.join(output_subdir, file_base + ".csv")
            alpha_values = alpha_values_for_size(size)
            found += 1

            with open(csv_path, "w") as csv_file:
                csv_file.write("alpha,rho,time(sec),max_memory_diff(MB),cost\n")
                csv_file.flush()

                for rho in rho_values:
                    for alpha in alpha_values:
                        total_time = 0.0
                        total_max_memory_diff = 0.0
                        total_cost = 0.0

                        for _ in range(num_executions):
                            temp_output = os.path.join(output_subdir, "temp_output.txt")
                            cmd = [
                                binary_path,
                                f"--alpha={alpha}",
                                f"--rho={rho}",
                                f"--input={input_path}",
                                f"--output={temp_output}",
                            ]

                            print("Running:", " ".join(cmd))
                            subprocess.check_call(cmd)

                            with open(temp_output, "r") as f:
                                line1 = f.readline().strip()
                                line2 = f.readline().strip()
                                line3 = f.readline().strip()

                            os.remove(temp_output)

                            time_val = float(line1.split(":")[1].strip())
                            max_memory_diff = float(line2.split(":")[1].strip())
                            cost_val = float(line3.split(":")[1].strip())

                            print("Time: ", time_val)
                            print("Mem: ", max_memory_diff)
                            print("Cost: ", cost_val)

                            total_time += time_val
                            total_max_memory_diff += max_memory_diff
                            total_cost += cost_val

                        avg_time = total_time / num_executions
                        avg_max_memory_diff = total_max_memory_diff / num_executions
                        avg_cost = total_cost / num_executions

                        csv_file.write(
                            f"{alpha},{rho},{avg_time:.6f},{avg_max_memory_diff:.6f},{avg_cost:.6f}\n"
                        )
                        csv_file.flush()

            print(f"CSV created: {csv_path}")

    if found == 0:
        print(
            "No catalog .vrp files found under benchmarks/. "
            "Download and unpack the inputs-v1 release first.",
            file=sys.stderr,
        )
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
