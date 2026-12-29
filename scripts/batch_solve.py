import os
import argparse
import subprocess
import sys
import csv

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PARSER = os.path.join(SCRIPT_DIR, "bks_plots", "output_parser.py")


def find_and_process(input_dir, exe_path, output_dir, alpha, rho):
    os.makedirs(output_dir, exist_ok=True)

    acc_file = os.path.join(output_dir, "accumulated_results.csv")
    try:
        with open(acc_file, "w", newline="") as csvf:
            writer = csv.writer(csvf)
            writer.writerow(["file-name", "minCost", "correctness"])
    except Exception as e:
        print(f"Error initializing accumulated results: {e}", file=sys.stderr)
        return 1

    failures = 0

    for root, dirs, files in os.walk(input_dir):
        dirs.sort()
        files.sort()
        for file in files:
            if not file.endswith(".vrp"):
                continue
            vrp_path = os.path.join(root, file)
            rel_dir = os.path.relpath(root, input_dir)
            base_name = os.path.splitext(file)[0]

            out_subdir = os.path.join(output_dir, rel_dir, base_name)
            os.makedirs(out_subdir, exist_ok=True)

            sol_file = os.path.join(out_subdir, f"{base_name}.exe_sol")
            cmd = [
                exe_path,
                f"--alpha={alpha}",
                f"--rho={rho}",
                f"--input={vrp_path}",
                f"--output={sol_file}",
            ]

            try:
                subprocess.run(cmd, check=True)
                print(f"Solved {vrp_path} -> {sol_file}")
            except subprocess.CalledProcessError as e:
                print(f"Error running solver on {vrp_path}: {e}", file=sys.stderr)
                failures += 1
                continue

            try:
                subprocess.run(
                    [
                        sys.executable,
                        PARSER,
                        "--vrp_file",
                        vrp_path,
                        "--exe_out",
                        sol_file,
                    ],
                    check=True,
                )
                print(f"Parsed output for {base_name}")
            except subprocess.CalledProcessError as e:
                print(f"Error parsing output for {vrp_path}: {e}", file=sys.stderr)
                failures += 1
                continue

            parsed_sol = os.path.join(out_subdir, f"{base_name}.sol")
            if os.path.exists(parsed_sol):
                try:
                    with open(parsed_sol) as pf:
                        lines = pf.readlines()
                    if len(lines) >= 2:
                        parts = [p.strip() for p in lines[1].split(",")]
                        if len(parts) >= 3:
                            _, min_cost, correctness = parts[:3]
                        elif len(parts) == 2:
                            min_cost, correctness = parts
                        else:
                            min_cost, correctness = parts[0], ""

                        with open(acc_file, "a", newline="") as csvf:
                            writer = csv.writer(csvf)
                            writer.writerow([base_name, min_cost, correctness])
                    else:
                        print(f"Warning: {parsed_sol} has less than 2 lines", file=sys.stderr)
                        failures += 1
                except Exception as e:
                    print(f"Error reading parsed sol file {parsed_sol}: {e}", file=sys.stderr)
                    failures += 1
            else:
                print(f"Parsed solution file not found: {parsed_sol}", file=sys.stderr)
                failures += 1

    return 1 if failures else 0


def main():
    parser = argparse.ArgumentParser(description="Recursively solve VRP files and parse results.")
    parser.add_argument("--input_dir", required=True, help="Path to root directory containing .vrp files")
    parser.add_argument("--exe", dest="exe", required=True, help="Path to VRP solver executable")
    parser.add_argument("--output_dir", required=True, help="Directory where output folders will be created")
    parser.add_argument("--alpha", required=True, help="Partition angle passed to the solver")
    parser.add_argument("--rho", required=True, help="Randomized DFS trials passed to the solver")
    args = parser.parse_args()

    sys.exit(find_and_process(args.input_dir, args.exe, args.output_dir, args.alpha, args.rho))


if __name__ == "__main__":
    main()
