/*
 * Basic Co-Simulation Test FMU (no event handling)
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
#define FMI_FLOAT64_LAST_IDX FMI_FLOAT64_FLOAT64CALCULATEDPARAMETER_IDX
#define FMI_FLOAT64_VARS (FMI_FLOAT64_LAST_IDX+1)

/* Callbacks without const */
typedef struct {
    fmi3InstanceEnvironment        instanceEnvironment;
    fmi3LogMessageCallback         logMessage;
    fmi3IntermediateUpdateCallback intermediateUpdate;
} fmi3CallbackFunctionsVar;

/* FMU Instance (no event mode members) */
typedef struct BasicCoSimTest {
    my3String instanceName;
    my3String instantiationToken;
    my3String resourcePath;
    fmi3Boolean visible;
    fmi3Boolean loggingOn;
    size_t nCategories;
    char** loggingCategories;
    fmi3CallbackFunctionsVar functions;
    fmi3Float64 float64_vars[FMI_FLOAT64_VARS];
    double last_time;
    fmi3Boolean init_mode;
} *BasicCoSimTest;
