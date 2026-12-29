#ifndef COMMAND_LINE_ARGS_H
#define COMMAND_LINE_ARGS_H

#include <string>
#include <istream>
#include <ostream>
#include <memory>
#include <fstream>
#include <iostream>

class Command_Line_Args
{
    /*
     * Parses --alpha, --rho, --input, and --output, then owns the
     * corresponding input and output streams.
     */
private:
    std::unique_ptr<std::ifstream> input_file_owner;
    std::unique_ptr<std::ofstream> output_file_owner;
    std::istream* input_stream;  // file stream or std::cin
    std::ostream* output_stream; // file stream or std::cout
    double alpha;                // partition angle in degrees
    int rho;                     // randomized DFS trials per bucket

    void parse(int, char**);
    std::string get_usage() const;

public:
    Command_Line_Args(int, char**);
    std::istream& input() const;
    std::ostream& output() const;
    double get_alpha() const;
    int get_rho() const;
};

#endif
