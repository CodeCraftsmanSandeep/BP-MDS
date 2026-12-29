#include "command_line_args.h"
#include <iomanip>
#include <omp.h>

void initialize(const Command_Line_Args& args)
{
    args.output() << std::fixed << std::setprecision(4);
    // Nested OpenMP is required: buckets run in parallel, and each bucket
    // also parallelizes its rho randomized DFS trials.
    omp_set_nested(2);
}