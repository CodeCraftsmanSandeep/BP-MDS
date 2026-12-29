#include "command_line_args.h"
#include "utils.h"

#include <string>
#include <memory>
#include <fstream>
#include <iostream>
#include <filesystem>
#include <sstream>
#include <cstdlib>
#include <stdexcept>

namespace
{
    bool is_help_flag(const std::string& arg)
    {
        return arg == "--help" || arg == "-h";
    }

    // Accept both --flag=value and --flag value.
    bool match_flag(
        int argc,
        char** argv,
        int& index,
        const std::string& name,
        std::string& value)
    {
        const std::string arg = argv[index];
        const std::string prefix = name + "=";

        if (arg.rfind(prefix, 0) == 0)
        {
            value = arg.substr(prefix.size());
            return true;
        }

        if (arg == name)
        {
            if (index + 1 >= argc)
            {
                HANDLE_ERROR("Missing value for " + name, true);
            }
            value = argv[index + 1];
            index += 1;
            return true;
        }

        return false;
    }

    double parse_alpha_value(const std::string& text)
    {
        try
        {
            std::size_t consumed = 0;
            const double value = std::stod(text, &consumed);
            if (consumed != text.size())
            {
                throw std::invalid_argument("trailing characters");
            }
            return value;
        }
        catch (const std::exception&)
        {
            HANDLE_ERROR("Alpha must be a number in the range (0, 360]", true);
            return 0.0;
        }
    }

    int parse_rho_value(const std::string& text)
    {
        try
        {
            std::size_t consumed = 0;
            const int value = std::stoi(text, &consumed);
            if (consumed != text.size())
            {
                throw std::invalid_argument("trailing characters");
            }
            return value;
        }
        catch (const std::exception&)
        {
            HANDLE_ERROR("Rho must be a positive integer", true);
            return 0;
        }
    }
}

std::string Command_Line_Args::get_usage() const
{
    std::ostringstream usage;

    usage << "Usage:\n"
          << "  ./build/bucket_partitioned_mds --alpha=<degrees> --rho=<count> "
          << "[--input=<file.vrp>] [--output=<file.sol>]\n\n"
          << "Required:\n"
          << "  --alpha   Partition angle in degrees. Range: (0, 360]\n"
          << "  --rho     Number of randomized DFS trials per bucket. Must be positive\n\n"
          << "Optional:\n"
          << "  --input   Path to a .vrp file. Defaults to stdin\n"
          << "  --output  Path to the .sol file. Defaults to stdout\n"
          << "  --help    Show this message\n\n"
          << "Flags may use --flag=value or --flag value.\n\n"
          << "Examples:\n"
          << "  ./build/bucket_partitioned_mds --alpha=30 --rho=100 "
          << "--input=benchmarks/sample/toy.vrp --output=results/output/sample/toy.sol\n"
          << "  ./build/bucket_partitioned_mds --alpha 30 --rho 100 "
          << "--input benchmarks/sample/toy.vrp\n";

    return usage.str();
}

void Command_Line_Args::parse(int argc, char** argv)
{
    bool alpha_passed = false;
    bool rho_passed = false;
    bool input_file_passed = false;
    bool output_file_passed = false;

    input_stream = &std::cin;
    output_stream = &std::cout;

    for (int i = 1; i < argc; i++)
    {
        const std::string arg = argv[i];

        if (is_help_flag(arg))
        {
            std::cout << get_usage();
            std::exit(EXIT_SUCCESS);
        }

        std::string value;
        if (match_flag(argc, argv, i, "--alpha", value))
        {
            if (alpha_passed)
            {
                HANDLE_ERROR("Alpha must be passed only once\n" + get_usage(), true);
            }
            alpha_passed = true;
            alpha = parse_alpha_value(value);
            if (alpha <= 0 || alpha > 360)
            {
                HANDLE_ERROR("Alpha must be in the range (0, 360]", true);
            }
            continue;
        }

        if (match_flag(argc, argv, i, "--rho", value))
        {
            if (rho_passed)
            {
                HANDLE_ERROR("Rho must be passed exactly once\n" + get_usage(), true);
            }
            rho_passed = true;
            rho = parse_rho_value(value);
            if (rho <= 0)
            {
                HANDLE_ERROR("Rho must be positive", true);
            }
            continue;
        }

        if (match_flag(argc, argv, i, "--input", value))
        {
            if (input_file_passed)
            {
                HANDLE_ERROR("Input file path must be passed at most once\n" + get_usage(), true);
            }
            input_file_passed = true;
            input_file_owner = std::make_unique<std::ifstream>(value);
            if (!input_file_owner->is_open())
            {
                HANDLE_ERROR("Cannot open input file: " + value, true);
            }
            input_stream = input_file_owner.get();
            continue;
        }

        if (match_flag(argc, argv, i, "--output", value))
        {
            if (output_file_passed)
            {
                HANDLE_ERROR("Output file path must be passed at most once\n" + get_usage(), true);
            }
            output_file_passed = true;
            std::filesystem::path out_path(value);
            if (out_path.has_parent_path())
            {
                std::filesystem::create_directories(out_path.parent_path());
            }
            output_file_owner = std::make_unique<std::ofstream>(out_path, std::ios::trunc);
            if (!output_file_owner->is_open())
            {
                HANDLE_ERROR("Cannot open output file: " + value, true);
            }
            output_stream = output_file_owner.get();
            continue;
        }

        HANDLE_ERROR("Unknown argument: " + arg + "\n" + get_usage(), true);
    }

    if (!alpha_passed)
    {
        HANDLE_ERROR("Alpha is not passed\n" + get_usage(), true);
    }
    if (!rho_passed)
    {
        HANDLE_ERROR("Rho is not passed\n" + get_usage(), true);
    }
}

Command_Line_Args::Command_Line_Args(int argc, char** argv)
{
    parse(argc, argv);
}

std::istream& Command_Line_Args::input() const
{
    return *input_stream;
}

std::ostream& Command_Line_Args::output() const
{
    return *output_stream;
}

double Command_Line_Args::get_alpha() const
{
    return alpha;
}

int Command_Line_Args::get_rho() const
{
    return rho;
}
