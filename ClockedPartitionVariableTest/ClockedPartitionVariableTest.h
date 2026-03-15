/*
 * PMSF FMU Framework for FMI 3.0 Co-Simulation FMUs
 *
 * (C) 2016 -- 2025 PMSF IT Consulting Pierre R. Mai
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#ifdef _MSC_VER
#define _CRT_NONSTDC_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <stdio.h>

#ifndef FMU_SHARED_OBJECT
#define FMI3_FUNCTION_PREFIX FMU_MODEL_IDENTIFIER ## _
#endif
#include "fmi3Functions.h"

/*
 * Variable Definitions
 *
 * Define FMI_*_LAST_IDX to the zero-based index of the last variable
 * of the given type (0 if no variables of the type exist).  This
 * ensures proper space allocation, initialisation and handling of
 * the given variables in the template code.  Optionally you can
 * define FMI_TYPENAME_VARNAME_IDX definitions (e.g. FMI_REAL_MYVAR_IDX)
 * to refer to individual variables inside your code, or for example
 * FMI_REAL_MYARRAY_OFFSET and FMI_REAL_MYARRAY_SIZE definitions for
 * array variables.
 *
 * The FMI_*_BASE_VR defines define offsets between the array indices
 * used internally and the publicly visible ValueReference, allowing
 * e.g. to have globally unique VRs (which are not required for either
 * FMI 1.0 or 2.0, but are for FMI 3.0 support).
 */

typedef fmi3Byte* my3Binary;
typedef fmi3Char* my3String;

/* Real Variables */
#define FMI_FLOAT64_BASE_VR 0
#define FMI_FLOAT64_TIME_IDX 0
#define FMI_FLOAT64_FLOAT64INPUT_IDX 1
#define FMI_FLOAT64_FLOAT64OUTPUT_IDX 2
#define FMI_FLOAT64_FLOAT64CONSTANT_IDX 3
#define FMI_FLOAT64_FLOAT64PARAMETER_IDX 4
#define FMI_FLOAT64_FLOAT64CALCULATEDPARAMETER_IDX 5
#define FMI_FLOAT64_PARTITION1INPUT_IDX 6
#define FMI_FLOAT64_PARTITION1OUTPUT_IDX 7
#define FMI_FLOAT64_PARTITION2INPUT_IDX 8
#define FMI_FLOAT64_PARTITION2OUTPUT_IDX 9
#define FMI_FLOAT64_LAST_IDX FMI_FLOAT64_PARTITION2OUTPUT_IDX
#define FMI_FLOAT64_VARS (FMI_FLOAT64_LAST_IDX+1)

/* Clock Variables */
#define FMI_CLOCK_BASE_VR (FMI_FLOAT64_BASE_VR + FMI_FLOAT64_VARS)
#define FMI_CLOCK_PARTITION1_IDX 0
#define FMI_CLOCK_PARTITION1_INTERVAL 0.060
#define FMI_CLOCK_PARTITION1_SHIFT 0.020
#define FMI_CLOCK_PARTITION2_IDX 1
#define FMI_CLOCK_PARTITION2_INTERVAL 0.120
#define FMI_CLOCK_PARTITION2_SHIFT 0.0
#define FMI_CLOCK_LAST_IDX FMI_CLOCK_PARTITION2_IDX
#define FMI_CLOCK_VARS (FMI_CLOCK_LAST_IDX+1)

/*
 * Logging Control
 *
 * Logging is controlled via three definitions:
 *
 * - If PRIVATE_LOG_PATH is defined it gives the name of a file
 *   that is to be used as a private log file.
 * - If PUBLIC_LOGGING is defined then we will (also) log to
 *   the FMI logging facility where appropriate.
 * - If VERBOSE_FMI_LOGGING is defined then logging of basic
 *   FMI calls is enabled, which can get very verbose.
 */

/* Callbacks without const */
typedef struct {
    fmi3InstanceEnvironment        instanceEnvironment;
    fmi3LogMessageCallback         logMessage;
    fmi3IntermediateUpdateCallback intermediateUpdate;
} fmi3CallbackFunctionsVar;

/* FMU Instance */
typedef struct ClockedPartitionVariableTest {
    /* Members */
    my3String instanceName;
    my3String instantiationToken;
    my3String resourcePath;
    fmi3Boolean visible;
    fmi3Boolean loggingOn;
    fmi3Boolean eventModeUsed;
    fmi3Boolean earlyReturnAllowed;
    size_t nCategories;
    char** loggingCategories;
    fmi3CallbackFunctionsVar functions;
    fmi3Float64 float64_vars[FMI_FLOAT64_VARS];
    fmi3Clock clock_vars[FMI_CLOCK_VARS];
    fmi3Float64 clock_intervals[FMI_CLOCK_VARS];
    fmi3Float64 clock_shifts[FMI_CLOCK_VARS];
    double last_time;
    fmi3Boolean init_mode;
    fmi3Boolean event_mode;
} *ClockedPartitionVariableTest;
