# Resolve generator from this script so the path stays valid after the repo layout change.
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
GEN="${SCRIPT_DIR}/generator.py"

# # XS
# mkdir -p benchmarks/XS/Synthetic
# cd benchmarks/XS/Synthetic

# python3 $GEN 10 1 1 7 3 01 10
# python3 $GEN 10 1 1 7 6 01 10
# python3 $GEN 10 2 1 7 3 01 10
# python3 $GEN 10 2 1 7 6 01 10

# python3 $GEN 50 1 1 7 3 01 10
# python3 $GEN 50 1 1 7 6 01 10
# python3 $GEN 50 2 1 7 3 01 10
# python3 $GEN 50 2 1 7 6 01 10

# python3 $GEN 100 1 1 7 3 01 10
# python3 $GEN 100 1 1 7 6 01 10
# python3 $GEN 100 2 1 7 3 01 10
# python3 $GEN 100 2 1 7 6 01 10

# cd ../../..

# # S
# mkdir -p benchmarks/S/Synthetic
# cd benchmarks/S/Synthetic

# python3 $GEN 500 1 1 7 3 01 10 
# python3 $GEN 500 1 1 7 6 01 10
# python3 $GEN 500 2 1 7 3 01 10
# python3 $GEN 500 2 1 7 6 01 10

# python3 $GEN 1000 1 1 7 3 01 10 
# python3 $GEN 1000 1 1 7 6 01 10
# python3 $GEN 1000 2 1 7 3 01 10
# python3 $GEN 1000 2 1 7 6 01 10

# cd ../../..

# # M 
# mkdir -p benchmarks/M/Synthetic
# cd benchmarks/M/Synthetic

# python3 $GEN 5000 1 1 7 3 01 10 
# python3 $GEN 5000 1 1 7 6 01 10
# python3 $GEN 5000 2 1 7 3 01 10
# python3 $GEN 5000 2 1 7 6 01 10

# python3 $GEN 10000 1 1 7 3 01 10 
# python3 $GEN 10000 1 1 7 6 01 10
# python3 $GEN 10000 2 1 7 3 01 10
# python3 $GEN 10000 2 1 7 6 01 10

# cd ../../..

# # L 
# mkdir -p benchmarks/L/Synthetic
# cd benchmarks/L/Synthetic

# python3 $GEN 25000 1 1 7 3 01 10 
# python3 $GEN 25000 1 1 7 6 01 10
# python3 $GEN 25000 2 1 7 3 01 10
# python3 $GEN 25000 2 1 7 6 01 10

# python3 $GEN 50000 1 1 7 3 01 10 
# python3 $GEN 50000 1 1 7 6 01 10
# python3 $GEN 50000 2 1 7 3 01 10
# python3 $GEN 50000 2 1 7 6 01 10

# cd ../../..

# # XL 
# mkdir -p benchmarks/XL/Synthetic
# cd benchmarks/XL/Synthetic

# python3 $GEN 75000 1 1 7 3 01 10 
# python3 $GEN 75000 1 1 7 6 01 10
# python3 $GEN 75000 2 1 7 3 01 10
# python3 $GEN 75000 2 1 7 6 01 10

# python3 $GEN 100000 1 1 7 3 01 10 
# python3 $GEN 100000 1 1 7 6 01 10
# python3 $GEN 100000 2 1 7 3 01 10
# python3 $GEN 100000 2 1 7 6 01 10

# cd ../../..

# # XXL 
# mkdir -p benchmarks/XXL/Synthetic
# cd benchmarks/XXL/Synthetic

# python3 $GEN 500000 1 1 7 3 01 10 
# python3 $GEN 500000 1 1 7 6 01 10
# python3 $GEN 500000 2 1 7 3 01 10
# python3 $GEN 500000 2 1 7 6 01 10

# python3 $GEN 1000000 1 1 7 3 01 10 
# python3 $GEN 1000000 1 1 7 6 01 10
# python3 $GEN 1000000 2 1 7 3 01 10
# python3 $GEN 1000000 2 1 7 6 01 10

# cd ../../..

# XXXL
mkdir -p benchmarks/XXXL/Synthetic
cd benchmarks/XXXL/Synthetic

python3 $GEN 5000000 1 1 7 3 01 10 
python3 $GEN 5000000 1 1 7 6 01 10
python3 $GEN 5000000 2 1 7 3 01 10
python3 $GEN 5000000 2 1 7 6 01 10

python3 $GEN 10000000 1 1 7 3 01 10 
python3 $GEN 10000000 1 1 7 6 01 10
python3 $GEN 10000000 2 1 7 3 01 10
python3 $GEN 10000000 2 1 7 6 01 10

cd ../../..
