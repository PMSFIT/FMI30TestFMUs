/*
 * Loading of FMI 3.0 Co-Simulation FMUs: unpacking the archive, reading the
 * model description and binding the shared library entry points.
 *
 * Copyright 2026 PMSF IT Consulting Pierre R. Mai
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef FMI3SIM_FMU_H
#define FMI3SIM_FMU_H

#include <stddef.h>

#include "fmi3FunctionTypes.h"

typedef enum {
    FMU_TYPE_FLOAT32,
    FMU_TYPE_FLOAT64,
    FMU_TYPE_INT8,
    FMU_TYPE_UINT8,
    FMU_TYPE_INT16,
    FMU_TYPE_UINT16,
    FMU_TYPE_INT32,
    FMU_TYPE_UINT32,
    FMU_TYPE_INT64,
    FMU_TYPE_UINT64,
    FMU_TYPE_BOOLEAN,
    FMU_TYPE_STRING,
    FMU_TYPE_BINARY,
    FMU_TYPE_CLOCK
} FmuVariableType;

typedef enum {
    FMU_CAUSALITY_PARAMETER,
    FMU_CAUSALITY_CALCULATED_PARAMETER,
    FMU_CAUSALITY_STRUCTURAL_PARAMETER,
    FMU_CAUSALITY_INPUT,
    FMU_CAUSALITY_OUTPUT,
    FMU_CAUSALITY_LOCAL,
    FMU_CAUSALITY_INDEPENDENT
} FmuCausality;

typedef struct {
    char* name;
    fmi3ValueReference valueReference;
    FmuVariableType type;
    FmuCausality causality;
    char* start;                    /* start attribute as written, or NULL */
    char** starts;                  /* values of the Start elements of String and Binary variables */
    size_t nStarts;
    size_t nValues;                 /* number of array elements, 0 if unknown */

    /* Clocks this variable is associated with, from the clocks attribute */
    fmi3ValueReference* clocks;
    size_t nClocks;

    /* Only meaningful for variables of type FMU_TYPE_CLOCK */
    int periodic;                   /* constant, fixed or tunable interval variability */
    int intervalQueried;            /* fixed or tunable, so the interval can be queried */
    int countdown;                  /* countdown interval variability */
    int hasInterval;                /* intervalDecimal is given in the model description */
    double interval;
    double shift;
} FmuVariable;

typedef struct {
    char* modelName;
    char* modelIdentifier;
    char* instantiationToken;
    char* unpackDirectory;
    char* resourcePath;
    char* libraryPath;

    int hasEventMode;
    int canHandleVariableCommunicationStepSize;
    int providesEvaluateDiscreteStates;

    int hasDefaultStartTime;
    int hasDefaultStopTime;
    int hasDefaultStepSize;
    double defaultStartTime;
    double defaultStopTime;
    double defaultStepSize;

    FmuVariable* variables;
    size_t nVariables;

    void* libraryHandle;

    fmi3InstantiateCoSimulationTYPE* instantiateCoSimulation;
    fmi3FreeInstanceTYPE* freeInstance;
    fmi3EnterInitializationModeTYPE* enterInitializationMode;
    fmi3ExitInitializationModeTYPE* exitInitializationMode;
    fmi3EnterEventModeTYPE* enterEventMode;
    fmi3EnterStepModeTYPE* enterStepMode;
    fmi3UpdateDiscreteStatesTYPE* updateDiscreteStates;
    fmi3EvaluateDiscreteStatesTYPE* evaluateDiscreteStates;
    fmi3GetIntervalDecimalTYPE* getIntervalDecimal;
    fmi3GetShiftDecimalTYPE* getShiftDecimal;
    fmi3DoStepTYPE* doStep;
    fmi3TerminateTYPE* terminate;

    fmi3GetFloat32TYPE* getFloat32;
    fmi3GetFloat64TYPE* getFloat64;
    fmi3GetInt8TYPE* getInt8;
    fmi3GetUInt8TYPE* getUInt8;
    fmi3GetInt16TYPE* getInt16;
    fmi3GetUInt16TYPE* getUInt16;
    fmi3GetInt32TYPE* getInt32;
    fmi3GetUInt32TYPE* getUInt32;
    fmi3GetInt64TYPE* getInt64;
    fmi3GetUInt64TYPE* getUInt64;
    fmi3GetBooleanTYPE* getBoolean;
    fmi3GetStringTYPE* getString;
    fmi3GetBinaryTYPE* getBinary;
    fmi3GetClockTYPE* getClock;

    fmi3SetFloat32TYPE* setFloat32;
    fmi3SetFloat64TYPE* setFloat64;
    fmi3SetInt8TYPE* setInt8;
    fmi3SetUInt8TYPE* setUInt8;
    fmi3SetInt16TYPE* setInt16;
    fmi3SetUInt16TYPE* setUInt16;
    fmi3SetInt32TYPE* setInt32;
    fmi3SetUInt32TYPE* setUInt32;
    fmi3SetInt64TYPE* setInt64;
    fmi3SetUInt64TYPE* setUInt64;
    fmi3SetBooleanTYPE* setBoolean;
    fmi3SetStringTYPE* setString;
    fmi3SetBinaryTYPE* setBinary;
    fmi3SetClockTYPE* setClock;
} Fmu;

/* Unpack the FMU below unpackDirectory, read its model description and load
   the platform binary.  Returns NULL and fills errorBuffer on failure. */
Fmu* fmuLoad(const char* fmuPath, const char* unpackDirectory, char* errorBuffer, size_t errorBufferSize);

void fmuUnload(Fmu* fmu);

/* Look up a scalar variable by name, or NULL if there is no such variable */
const FmuVariable* fmuFindVariable(const Fmu* fmu, const char* name);

/* Human readable names used in diagnostics */
const char* fmuTypeName(FmuVariableType type);

#endif /* FMI3SIM_FMU_H */
