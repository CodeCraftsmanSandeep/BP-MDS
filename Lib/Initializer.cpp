#include "command_line_args.h"
#include <iomanip>
#include <omp.h>

void initialize(const Command_Line_Args& args)
{
    args.output() << std::fixed << std::setprecision(4);
    omp_set_nested(2); // Enable nested parallelsim
}