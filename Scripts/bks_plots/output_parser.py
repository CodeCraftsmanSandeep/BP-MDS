import os
import argparse
import sys


def parse_solver_output(lines):
    """Read the current BP-MDS .sol format."""
    time_sec = None
    memory_mb = None
    cost = None
    routes = []

    for raw in lines:
        line = raw.strip()
        if not line:
            continue
        if line.startswith("Execution time"):
            time_sec = line.split(":")[-1].strip()
        elif line.startswith("Maximum memory"):
            memory_mb = line.split(":")[-1].strip()
        elif line.startswith("Cost:"):
            cost = line.split(":", 1)[1].strip()
        elif line.startswith("Route #"):
            routes.append(line)

    return time_sec, memory_mb, cost, routes


def main():
    parser = argparse.ArgumentParser(
        description="Parse BP-MDS solver output and write a compact .sol summary."
    )
    parser.add_argument("--vrp_file", required=True, help="path to .vrp file")
    parser.add_argument("--exe_out", required=True, help="path to executable output file")
    args = parser.parse_args()

    vrp_path = os.path.abspath(args.vrp_file)
    exe_out_path = os.path.abspath(args.exe_out)
    work_dir = os.path.dirname(exe_out_path)
    base_name = os.path.splitext(os.path.basename(vrp_path))[0]

    if not os.path.isfile(exe_out_path):
        print(f"Solver output not found: {exe_out_path}", file=sys.stderr)
        sys.exit(1)

    with open(exe_out_path) as f:
        lines = f.readlines()

    time_sec, memory_mb, cost, routes = parse_solver_output(lines)
    if cost is None or not routes:
        print(
            "Could not parse current solver output. Expected lines such as "
            "'Cost: ...' and 'Route #1: ...'.",
            file=sys.stderr,
        )
        sys.exit(1)

    parsed_sol = os.path.join(work_dir, f"{base_name}.sol")
    with open(parsed_sol, "w") as out:
        out.write(f"file,minCost,correctness\n")
        out.write(f"{base_name},{cost},parsed\n")
        if time_sec is not None:
            out.write(f"time,{time_sec}\n")
        if memory_mb is not None:
            out.write(f"memory,{memory_mb}\n")
        for route in routes:
            out.write(route + "\n")

    print(f"Wrote {parsed_sol}")


if __name__ == "__main__":
    main()
