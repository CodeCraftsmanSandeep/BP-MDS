#include "command_line_args.h"
#include "initializer.h"
#include "bucket_partitioned_mds.h"

int main(int argc, char* argv[])
{
    const Command_Line_Args args(argc, argv);

    initialize(args);

    const Bucket_Partitioned_MDS::CVRP cvrp(args.input());
    const Bucket_Partitioned_MDS::Solver solver(args.get_alpha(), args.get_rho());
    Bucket_Partitioned_MDS::Solution cvrp_solution = solver.solve(cvrp);

    // A failed capacity, coverage, or cost check must not look like success.
    if (!cvrp_solution.verify(cvrp))
    {
        return 1;
    }

    cvrp_solution.print(args.output());
    return 0;
}
