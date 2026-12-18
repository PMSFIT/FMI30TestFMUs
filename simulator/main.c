/*
 * Command line driver of the FMI 3.0 test FMU simulator.
 *
 * Copyright 2026 PMSF IT Consulting Pierre R. Mai
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "master.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef FMI3SIM_NAME
#define FMI3SIM_NAME "fmi3sim"
#endif

static void usage(FILE* stream)
{
    fprintf(stream,
        "Usage: " FMI3SIM_NAME " [options] <fmu>\n"
        "\n"
        "Simulate a single FMI 3.0 Co-Simulation FMU, either in basic\n"
        "co-simulation or in event mode co-simulation, with or without early\n"
        "return, including periodic, countdown and triggered input clocks as\n"
        "well as output clocks.\n"
        "\n"
        "Options:\n"
        "  -o, --output FILE        record the outputs and clock activations of the\n"
        "                           FMU to FILE as CSV\n"
        "  -i, --input FILE         read input values and triggered input clock\n"
        "                           activations from the CSV file FILE\n"
        "  -m, --mode MODE          co-simulation mode, either basic or event; by\n"
        "                           default event if the FMU has an event mode\n"
        "  -e, --early-return       allow the FMU to return early from fmi3DoStep\n"
        "  -E, --evaluate           call fmi3EvaluateDiscreteStates in event mode\n"
        "                           before fmi3UpdateDiscreteStates\n"
        "  -b, --start TIME         start time in seconds\n"
        "  -t, --stop TIME          stop time in seconds (default start time + 1)\n"
        "  -s, --step TIME          communication step size in seconds, by default\n"
        "                           the step size of the DefaultExperiment\n"
        "  -I, --interval TIME      output sampling interval in seconds, by default\n"
        "                           the communication step size\n"
        "  -d, --directory DIR      unpack into DIR instead of a temporary directory\n"
        "  -k, --keep               keep the unpacked files instead of removing them\n"
        "  -l, --log                enable debug logging inside the FMU\n"
        "  -v, --verbose            trace the master algorithm\n"
        "  -h, --help               show this help and exit\n");
}

static int parseTime(const char* text, double* value, const char* option)
{
    char* end = NULL;
    double parsed;

    if (!text) {
        fprintf(stderr, "Error: %s requires a value\n", option);
        return -1;
    }
    parsed = strtod(text, &end);
    if (end == text || (end && *end)) {
        fprintf(stderr, "Error: %s expects a number of seconds, but got %s\n", option, text);
        return -1;
    }
    *value = parsed;
    return 0;
}

int main(int argc, char* argv[])
{
    SimulatorOptions options;
    int index;

    memset(&options, 0, sizeof(options));

    /* Keep the progress messages interleaved with the diagnostics of the FMU */
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    for (index = 1; index < argc; index++) {
        const char* argument = argv[index];

        if (strcmp(argument, "-h") == 0 || strcmp(argument, "--help") == 0) {
            usage(stdout);
            return 0;
        } else if (strcmp(argument, "-o") == 0 || strcmp(argument, "--output") == 0) {
            if (++index >= argc) { fprintf(stderr, "Error: %s requires a file name\n", argument); return 1; }
            options.outputPath = argv[index];
        } else if (strcmp(argument, "-i") == 0 || strcmp(argument, "--input") == 0) {
            if (++index >= argc) { fprintf(stderr, "Error: %s requires a file name\n", argument); return 1; }
            options.inputPath = argv[index];
        } else if (strcmp(argument, "-m") == 0 || strcmp(argument, "--mode") == 0) {
            if (++index >= argc) { fprintf(stderr, "Error: %s requires a mode\n", argument); return 1; }
            if (strcmp(argv[index], "basic") == 0) {
                options.mode = SIMULATOR_MODE_BASIC;
            } else if (strcmp(argv[index], "event") == 0) {
                options.mode = SIMULATOR_MODE_EVENT;
            } else {
                fprintf(stderr, "Error: %s expects basic or event, but got %s\n", argument, argv[index]);
                return 1;
            }
        } else if (strcmp(argument, "-e") == 0 || strcmp(argument, "--early-return") == 0) {
            options.earlyReturn = 1;
        } else if (strcmp(argument, "-E") == 0 || strcmp(argument, "--evaluate") == 0) {
            options.evaluate = 1;
        } else if (strcmp(argument, "-d") == 0 || strcmp(argument, "--directory") == 0) {
            if (++index >= argc) { fprintf(stderr, "Error: %s requires a directory\n", argument); return 1; }
            options.extractDirectory = argv[index];
        } else if (strcmp(argument, "-b") == 0 || strcmp(argument, "--start") == 0) {
            if (parseTime(++index < argc ? argv[index] : NULL, &options.startTime, argument) != 0) return 1;
            options.hasStartTime = 1;
        } else if (strcmp(argument, "-t") == 0 || strcmp(argument, "--stop") == 0) {
            if (parseTime(++index < argc ? argv[index] : NULL, &options.stopTime, argument) != 0) return 1;
            options.hasStopTime = 1;
        } else if (strcmp(argument, "-s") == 0 || strcmp(argument, "--step") == 0) {
            if (parseTime(++index < argc ? argv[index] : NULL, &options.stepSize, argument) != 0) return 1;
            options.hasStepSize = 1;
        } else if (strcmp(argument, "-I") == 0 || strcmp(argument, "--interval") == 0) {
            if (parseTime(++index < argc ? argv[index] : NULL, &options.outputInterval, argument) != 0) return 1;
            options.hasOutputInterval = 1;
        } else if (strcmp(argument, "-k") == 0 || strcmp(argument, "--keep") == 0) {
            options.keepExtracted = 1;
        } else if (strcmp(argument, "-l") == 0 || strcmp(argument, "--log") == 0) {
            options.fmuLogging = 1;
        } else if (strcmp(argument, "-v") == 0 || strcmp(argument, "--verbose") == 0) {
            options.verbose = 1;
        } else if (argument[0] == '-' && argument[1]) {
            fprintf(stderr, "Error: unknown option %s\n", argument);
            usage(stderr);
            return 1;
        } else if (!options.fmuPath) {
            options.fmuPath = argument;
        } else {
            fprintf(stderr, "Error: only one FMU can be simulated at a time\n");
            return 1;
        }
    }

    if (!options.fmuPath) {
        fprintf(stderr, "Error: no FMU given\n");
        usage(stderr);
        return 1;
    }
    if (options.hasStepSize && !(options.stepSize > 0.0)) {
        fprintf(stderr, "Error: the communication step size has to be positive\n");
        return 1;
    }
    if (options.hasOutputInterval && !(options.outputInterval > 0.0)) {
        fprintf(stderr, "Error: the output interval has to be positive\n");
        return 1;
    }

    return simulatorRun(&options) == 0 ? 0 : 1;
}
