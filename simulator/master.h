/*
 * Co-simulation master for a single FMI 3.0 Co-Simulation FMU.
 *
 * Copyright 2026 PMSF IT Consulting Pierre R. Mai
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef FMI3SIM_MASTER_H
#define FMI3SIM_MASTER_H

typedef enum {
    SIMULATOR_MODE_DEFAULT,         /* event mode if the FMU supports it, else basic */
    SIMULATOR_MODE_BASIC,           /* basic co-simulation, eventModeUsed = false */
    SIMULATOR_MODE_EVENT            /* event mode co-simulation, eventModeUsed = true */
} SimulatorMode;

typedef struct {
    const char* fmuPath;            /* the FMU to simulate */
    const char* outputPath;         /* CSV result file, or NULL for no recording */
    const char* inputPath;          /* CSV input file, or NULL for no inputs */
    const char* extractDirectory;   /* where to unpack, NULL for a temporary directory */
    int keepExtracted;              /* do not remove the unpacked files on exit */

    int hasStartTime;
    int hasStopTime;
    int hasStepSize;
    int hasOutputInterval;
    double startTime;
    double stopTime;
    double stepSize;
    double outputInterval;

    SimulatorMode mode;
    int earlyReturn;                /* instantiate with earlyReturnAllowed = true */
    int evaluate;                   /* call fmi3EvaluateDiscreteStates in event mode */

    int verbose;                    /* trace the master algorithm */
    int fmuLogging;                 /* enable debug logging inside the FMU */
} SimulatorOptions;

/* Run the simulation, returning 0 on success */
int simulatorRun(const SimulatorOptions* options);

#endif /* FMI3SIM_MASTER_H */
