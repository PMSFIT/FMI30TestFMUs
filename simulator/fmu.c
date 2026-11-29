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

#include "fmu.h"
#include "util.h"
#include "xml.h"
#include "zip.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#define LOAD_LIBRARY(path) ((void*)LoadLibraryA(path))
#define FIND_SYMBOL(handle, name) ((void*)GetProcAddress((HMODULE)(handle), (name)))
#define FREE_LIBRARY(handle) FreeLibrary((HMODULE)(handle))
#else
#include <dlfcn.h>
#define LOAD_LIBRARY(path) dlopen((path), RTLD_LAZY)
#define FIND_SYMBOL(handle, name) dlsym((handle), (name))
#define FREE_LIBRARY(handle) dlclose(handle)
#endif

static void setError(char* buffer, size_t size, const char* format, ...)
{
    va_list arguments;
    if (!buffer || size == 0) return;
    va_start(arguments, format);
    vsnprintf(buffer, size, format, arguments);
    va_end(arguments);
}

const char* fmuTypeName(FmuVariableType type)
{
    switch (type) {
        case FMU_TYPE_FLOAT32: return "Float32";
        case FMU_TYPE_FLOAT64: return "Float64";
        case FMU_TYPE_INT8: return "Int8";
        case FMU_TYPE_UINT8: return "UInt8";
        case FMU_TYPE_INT16: return "Int16";
        case FMU_TYPE_UINT16: return "UInt16";
        case FMU_TYPE_INT32: return "Int32";
        case FMU_TYPE_UINT32: return "UInt32";
        case FMU_TYPE_INT64: return "Int64";
        case FMU_TYPE_UINT64: return "UInt64";
        case FMU_TYPE_BOOLEAN: return "Boolean";
        case FMU_TYPE_STRING: return "String";
        case FMU_TYPE_BINARY: return "Binary";
        case FMU_TYPE_CLOCK: return "Clock";
    }
    return "Unknown";
}

static int variableTypeFromElementName(const char* name, FmuVariableType* type)
{
    static const struct { const char* name; FmuVariableType type; } kTypes[] = {
        { "Float32", FMU_TYPE_FLOAT32 },
        { "Float64", FMU_TYPE_FLOAT64 },
        { "Int8", FMU_TYPE_INT8 },
        { "UInt8", FMU_TYPE_UINT8 },
        { "Int16", FMU_TYPE_INT16 },
        { "UInt16", FMU_TYPE_UINT16 },
        { "Int32", FMU_TYPE_INT32 },
        { "UInt32", FMU_TYPE_UINT32 },
        { "Int64", FMU_TYPE_INT64 },
        { "UInt64", FMU_TYPE_UINT64 },
        { "Boolean", FMU_TYPE_BOOLEAN },
        { "String", FMU_TYPE_STRING },
        { "Binary", FMU_TYPE_BINARY },
        { "Enumeration", FMU_TYPE_INT64 },
        { "Clock", FMU_TYPE_CLOCK }
    };
    size_t index;
    for (index = 0; index < sizeof(kTypes) / sizeof(kTypes[0]); index++) {
        if (strcmp(name, kTypes[index].name) == 0) {
            *type = kTypes[index].type;
            return 1;
        }
    }
    return 0;
}

static FmuCausality causalityFromString(const char* causality)
{
    if (!causality) return FMU_CAUSALITY_LOCAL;
    if (strcmp(causality, "parameter") == 0) return FMU_CAUSALITY_PARAMETER;
    if (strcmp(causality, "calculatedParameter") == 0) return FMU_CAUSALITY_CALCULATED_PARAMETER;
    if (strcmp(causality, "structuralParameter") == 0) return FMU_CAUSALITY_STRUCTURAL_PARAMETER;
    if (strcmp(causality, "input") == 0) return FMU_CAUSALITY_INPUT;
    if (strcmp(causality, "output") == 0) return FMU_CAUSALITY_OUTPUT;
    if (strcmp(causality, "independent") == 0) return FMU_CAUSALITY_INDEPENDENT;
    return FMU_CAUSALITY_LOCAL;
}

/* Parse a whitespace separated list of value references */
static void parseValueReferenceList(const char* text, fmi3ValueReference** list, size_t* count)
{
    const char* cursor = text;
    size_t capacity = 0;

    *list = NULL;
    *count = 0;
    if (!text) return;

    while (*cursor) {
        char* end;
        unsigned long value;
        while (*cursor == ' ' || *cursor == '\t' || *cursor == '\n' || *cursor == '\r') cursor++;
        if (!*cursor) break;
        value = strtoul(cursor, &end, 10);
        if (end == cursor) break;
        cursor = end;
        if (*count == capacity) {
            size_t newCapacity = capacity ? capacity * 2 : 4;
            fmi3ValueReference* grown = (fmi3ValueReference*)realloc(*list, newCapacity * sizeof(fmi3ValueReference));
            if (!grown) return;
            *list = grown;
            capacity = newCapacity;
        }
        (*list)[(*count)++] = (fmi3ValueReference)value;
    }
}

static const char* kPlatformTuples[] = {
#ifdef _WIN32
#if defined(_WIN64) || defined(__x86_64__)
    "x86_64-windows",
#else
    "i686-windows",
#endif
#elif defined(__APPLE__)
    "x86_64-darwin", "aarch64-darwin", "darwin64",
#else
#if defined(__x86_64__) || defined(_LP64)
    "x86_64-linux",
#else
    "i686-linux",
#endif
#endif
    NULL
};

#ifdef _WIN32
#define SHARED_LIBRARY_EXTENSION ".dll"
#elif defined(__APPLE__)
#define SHARED_LIBRARY_EXTENSION ".dylib"
#else
#define SHARED_LIBRARY_EXTENSION ".so"
#endif

static char* findBinary(const char* unpackDirectory, const char* modelIdentifier)
{
    size_t index;
    for (index = 0; kPlatformTuples[index]; index++) {
        char relative[512];
        char* candidate;
        snprintf(relative, sizeof(relative), "binaries/%s/%s%s",
                 kPlatformTuples[index], modelIdentifier, SHARED_LIBRARY_EXTENSION);
        candidate = utilPathJoin(unpackDirectory, relative);
        if (candidate && utilFileExists(candidate)) return candidate;
        free(candidate);
    }
    return NULL;
}

static int bindFunctions(Fmu* fmu, char* errorBuffer, size_t errorBufferSize)
{
    struct { void** slot; const char* name; int required; } bindings[] = {
        { (void**)&fmu->instantiateCoSimulation, "fmi3InstantiateCoSimulation", 1 },
        { (void**)&fmu->freeInstance, "fmi3FreeInstance", 1 },
        { (void**)&fmu->enterInitializationMode, "fmi3EnterInitializationMode", 1 },
        { (void**)&fmu->exitInitializationMode, "fmi3ExitInitializationMode", 1 },
        { (void**)&fmu->enterEventMode, "fmi3EnterEventMode", 0 },
        { (void**)&fmu->enterStepMode, "fmi3EnterStepMode", 0 },
        { (void**)&fmu->updateDiscreteStates, "fmi3UpdateDiscreteStates", 0 },
        { (void**)&fmu->evaluateDiscreteStates, "fmi3EvaluateDiscreteStates", 0 },
        { (void**)&fmu->getIntervalDecimal, "fmi3GetIntervalDecimal", 0 },
        { (void**)&fmu->getShiftDecimal, "fmi3GetShiftDecimal", 0 },
        { (void**)&fmu->doStep, "fmi3DoStep", 1 },
        { (void**)&fmu->terminate, "fmi3Terminate", 1 },
        { (void**)&fmu->getFloat32, "fmi3GetFloat32", 0 },
        { (void**)&fmu->getFloat64, "fmi3GetFloat64", 0 },
        { (void**)&fmu->getInt8, "fmi3GetInt8", 0 },
        { (void**)&fmu->getUInt8, "fmi3GetUInt8", 0 },
        { (void**)&fmu->getInt16, "fmi3GetInt16", 0 },
        { (void**)&fmu->getUInt16, "fmi3GetUInt16", 0 },
        { (void**)&fmu->getInt32, "fmi3GetInt32", 0 },
        { (void**)&fmu->getUInt32, "fmi3GetUInt32", 0 },
        { (void**)&fmu->getInt64, "fmi3GetInt64", 0 },
        { (void**)&fmu->getUInt64, "fmi3GetUInt64", 0 },
        { (void**)&fmu->getBoolean, "fmi3GetBoolean", 0 },
        { (void**)&fmu->getString, "fmi3GetString", 0 },
        { (void**)&fmu->getBinary, "fmi3GetBinary", 0 },
        { (void**)&fmu->getClock, "fmi3GetClock", 0 },
        { (void**)&fmu->setFloat32, "fmi3SetFloat32", 0 },
        { (void**)&fmu->setFloat64, "fmi3SetFloat64", 0 },
        { (void**)&fmu->setInt8, "fmi3SetInt8", 0 },
        { (void**)&fmu->setUInt8, "fmi3SetUInt8", 0 },
        { (void**)&fmu->setInt16, "fmi3SetInt16", 0 },
        { (void**)&fmu->setUInt16, "fmi3SetUInt16", 0 },
        { (void**)&fmu->setInt32, "fmi3SetInt32", 0 },
        { (void**)&fmu->setUInt32, "fmi3SetUInt32", 0 },
        { (void**)&fmu->setInt64, "fmi3SetInt64", 0 },
        { (void**)&fmu->setUInt64, "fmi3SetUInt64", 0 },
        { (void**)&fmu->setBoolean, "fmi3SetBoolean", 0 },
        { (void**)&fmu->setString, "fmi3SetString", 0 },
        { (void**)&fmu->setBinary, "fmi3SetBinary", 0 },
        { (void**)&fmu->setClock, "fmi3SetClock", 0 }
    };
    size_t index;

    for (index = 0; index < sizeof(bindings) / sizeof(bindings[0]); index++) {
        *bindings[index].slot = FIND_SYMBOL(fmu->libraryHandle, bindings[index].name);
        if (!*bindings[index].slot && bindings[index].required) {
            setError(errorBuffer, errorBufferSize, "%s does not export %s",
                     fmu->libraryPath, bindings[index].name);
            return -1;
        }
    }
    return 0;
}

static const FmuVariable* findVariableByValueReference(const Fmu* fmu, fmi3ValueReference valueReference)
{
    size_t index;
    for (index = 0; index < fmu->nVariables; index++)
        if (fmu->variables[index].valueReference == valueReference) return &fmu->variables[index];
    return NULL;
}

/* The extent of one array dimension is either given literally or by another
   variable, which for a fixed size array is a structural parameter carrying
   the extent as its start value */
static size_t dimensionExtent(const Fmu* fmu, const XmlElement* dimension)
{
    const char* text = xmlAttribute(dimension, "start");
    const FmuVariable* variable;

    if (text) return (size_t)strtoul(text, NULL, 10);

    text = xmlAttribute(dimension, "valueReference");
    if (!text) return 0;
    variable = findVariableByValueReference(fmu, (fmi3ValueReference)strtoul(text, NULL, 10));
    if (!variable || !variable->start) return 0;
    return (size_t)strtoul(variable->start, NULL, 10);
}

static int readModelDescription(Fmu* fmu, char* errorBuffer, size_t errorBufferSize)
{
    char* descriptionPath;
    char parseError[512];
    XmlElement* root;
    XmlElement* coSimulation;
    XmlElement* experiment;
    XmlElement* variables;
    XmlElement* variable;
    const char* text;
    size_t capacity = 0;

    descriptionPath = utilPathJoin(fmu->unpackDirectory, "modelDescription.xml");
    if (!descriptionPath) {
        setError(errorBuffer, errorBufferSize, "Out of memory");
        return -1;
    }
    root = xmlParseFile(descriptionPath, parseError, sizeof(parseError));
    free(descriptionPath);
    if (!root) {
        setError(errorBuffer, errorBufferSize, "%s", parseError);
        return -1;
    }

    text = xmlAttribute(root, "fmiVersion");
    if (!text || strncmp(text, "3.", 2) != 0) {
        setError(errorBuffer, errorBufferSize,
                 "Only FMI 3.0 FMUs are supported, but the FMU declares FMI version %s",
                 text ? text : "(none)");
        xmlFree(root);
        return -1;
    }

    fmu->modelName = utilStrdup(xmlAttribute(root, "modelName"));
    fmu->instantiationToken = utilStrdup(xmlAttribute(root, "instantiationToken"));

    coSimulation = xmlChild(root, "CoSimulation");
    if (!coSimulation) {
        setError(errorBuffer, errorBufferSize, "The FMU does not provide a Co-Simulation interface");
        xmlFree(root);
        return -1;
    }
    fmu->modelIdentifier = utilStrdup(xmlAttribute(coSimulation, "modelIdentifier"));
    text = xmlAttribute(coSimulation, "hasEventMode");
    fmu->hasEventMode = text && strcmp(text, "true") == 0;
    text = xmlAttribute(coSimulation, "canHandleVariableCommunicationStepSize");
    fmu->canHandleVariableCommunicationStepSize = text && strcmp(text, "true") == 0;
    text = xmlAttribute(coSimulation, "providesEvaluateDiscreteStates");
    fmu->providesEvaluateDiscreteStates = text && strcmp(text, "true") == 0;

    experiment = xmlChild(root, "DefaultExperiment");
    if (experiment) {
        if ((text = xmlAttribute(experiment, "startTime")) != NULL) {
            fmu->defaultStartTime = atof(text);
            fmu->hasDefaultStartTime = 1;
        }
        if ((text = xmlAttribute(experiment, "stopTime")) != NULL) {
            fmu->defaultStopTime = atof(text);
            fmu->hasDefaultStopTime = 1;
        }
        if ((text = xmlAttribute(experiment, "stepSize")) != NULL) {
            fmu->defaultStepSize = atof(text);
            fmu->hasDefaultStepSize = 1;
        }
    }

    variables = xmlChild(root, "ModelVariables");
    for (variable = variables ? variables->firstChild : NULL; variable; variable = variable->nextSibling) {
        FmuVariableType type;
        FmuVariable* entry;

        if (!variableTypeFromElementName(variable->name, &type)) continue;
        text = xmlAttribute(variable, "valueReference");
        if (!text) continue;

        if (fmu->nVariables == capacity) {
            size_t newCapacity = capacity ? capacity * 2 : 32;
            FmuVariable* grown = (FmuVariable*)realloc(fmu->variables, newCapacity * sizeof(FmuVariable));
            if (!grown) {
                setError(errorBuffer, errorBufferSize, "Out of memory");
                xmlFree(root);
                return -1;
            }
            fmu->variables = grown;
            capacity = newCapacity;
        }

        entry = &fmu->variables[fmu->nVariables++];
        memset(entry, 0, sizeof(*entry));
        entry->name = utilStrdup(xmlAttribute(variable, "name"));
        entry->valueReference = (fmi3ValueReference)strtoul(text, NULL, 10);
        entry->type = type;
        entry->causality = causalityFromString(xmlAttribute(variable, "causality"));
        entry->start = utilStrdup(xmlAttribute(variable, "start"));
        parseValueReferenceList(xmlAttribute(variable, "clocks"), &entry->clocks, &entry->nClocks);

        if (type == FMU_TYPE_CLOCK) {
            text = xmlAttribute(variable, "intervalVariability");
            entry->periodic = text && (strcmp(text, "constant") == 0 || strcmp(text, "fixed") == 0 ||
                                       strcmp(text, "tunable") == 0);
            entry->intervalQueried = text && (strcmp(text, "fixed") == 0 || strcmp(text, "tunable") == 0);
            entry->countdown = text && strcmp(text, "countdown") == 0;
            text = xmlAttribute(variable, "intervalDecimal");
            entry->hasInterval = text != NULL;
            entry->interval = text ? atof(text) : 0.0;
            text = xmlAttribute(variable, "shiftDecimal");
            entry->shift = text ? atof(text) : 0.0;
        }

        /* String and Binary start values are given as Start child elements,
           one per array element */
        if (!entry->start) {
            XmlElement* start;
            size_t count = 0;
            for (start = xmlChild(variable, "Start"); start; start = xmlNext(start, "Start")) count++;
            if (count > 0) {
                entry->starts = (char**)calloc(count, sizeof(char*));
                if (!entry->starts) {
                    setError(errorBuffer, errorBufferSize, "Out of memory");
                    xmlFree(root);
                    return -1;
                }
                for (start = xmlChild(variable, "Start"); start; start = xmlNext(start, "Start")) {
                    const char* value = xmlAttribute(start, "value");
                    entry->starts[entry->nStarts++] = utilStrdup(value ? value : "");
                }
                entry->start = utilStrdup(entry->starts[0]);
            }
        }
    }

    /* The array extents can only be resolved once all variables are known,
       since a dimension may refer to a variable declared further down */
    {
        size_t index = 0;
        for (variable = variables ? variables->firstChild : NULL; variable; variable = variable->nextSibling) {
            FmuVariableType type;
            XmlElement* dimension;
            size_t count = 1;

            if (!variableTypeFromElementName(variable->name, &type)) continue;
            if (!xmlAttribute(variable, "valueReference")) continue;

            for (dimension = xmlChild(variable, "Dimension"); dimension;
                 dimension = xmlNext(dimension, "Dimension")) {
                size_t extent = dimensionExtent(fmu, dimension);
                count = extent > 0 ? count * extent : 0;
                if (count == 0) break;
            }
            fmu->variables[index++].nValues = count;
        }
    }

    xmlFree(root);
    return 0;
}

Fmu* fmuLoad(const char* fmuPath, const char* unpackDirectory, char* errorBuffer, size_t errorBufferSize)
{
    Fmu* fmu;
    char zipError[512];

    if (errorBuffer && errorBufferSize) errorBuffer[0] = '\0';

    fmu = (Fmu*)calloc(1, sizeof(Fmu));
    if (!fmu) {
        setError(errorBuffer, errorBufferSize, "Out of memory");
        return NULL;
    }
    fmu->unpackDirectory = utilStrdup(unpackDirectory);

    if (zipExtract(fmuPath, unpackDirectory, zipError, sizeof(zipError)) != 0) {
        setError(errorBuffer, errorBufferSize, "%s", zipError);
        fmuUnload(fmu);
        return NULL;
    }

    if (readModelDescription(fmu, errorBuffer, errorBufferSize) != 0) {
        fmuUnload(fmu);
        return NULL;
    }

    if (!fmu->modelIdentifier) {
        setError(errorBuffer, errorBufferSize, "The FMU does not declare a model identifier");
        fmuUnload(fmu);
        return NULL;
    }

    fmu->libraryPath = findBinary(fmu->unpackDirectory, fmu->modelIdentifier);
    if (!fmu->libraryPath) {
        setError(errorBuffer, errorBufferSize,
                 "%s does not contain a binary for this platform (looking for binaries/%s/%s%s)",
                 fmuPath, kPlatformTuples[0], fmu->modelIdentifier, SHARED_LIBRARY_EXTENSION);
        fmuUnload(fmu);
        return NULL;
    }

    /* The binary path is handed to the loader of the platform, so it has to
       use the separators of the platform as well */
    utilNativeSeparators(fmu->libraryPath);

    fmu->libraryHandle = LOAD_LIBRARY(fmu->libraryPath);
    if (!fmu->libraryHandle) {
#ifdef _WIN32
        setError(errorBuffer, errorBufferSize, "Cannot load %s (error %lu)",
                 fmu->libraryPath, (unsigned long)GetLastError());
#else
        setError(errorBuffer, errorBufferSize, "Cannot load %s (%s)", fmu->libraryPath, dlerror());
#endif
        fmuUnload(fmu);
        return NULL;
    }

    if (bindFunctions(fmu, errorBuffer, errorBufferSize) != 0) {
        fmuUnload(fmu);
        return NULL;
    }

    /* The resource path is handed to the FMU, which resolves its own files
       against it, so it has to use the separators of the platform rather than
       the forward slashes the simulator uses internally */
    fmu->resourcePath = utilPathJoin(fmu->unpackDirectory, "resources");
    utilNativeSeparators(fmu->resourcePath);
    return fmu;
}

void fmuUnload(Fmu* fmu)
{
    size_t index;
    if (!fmu) return;

    if (fmu->libraryHandle) FREE_LIBRARY(fmu->libraryHandle);
    for (index = 0; index < fmu->nVariables; index++) {
        free(fmu->variables[index].name);
        size_t start;
        free(fmu->variables[index].start);
        for (start = 0; start < fmu->variables[index].nStarts; start++) free(fmu->variables[index].starts[start]);
        free(fmu->variables[index].starts);
        free(fmu->variables[index].clocks);
    }
    free(fmu->variables);
    free(fmu->modelName);
    free(fmu->modelIdentifier);
    free(fmu->instantiationToken);
    free(fmu->unpackDirectory);
    free(fmu->resourcePath);
    free(fmu->libraryPath);
    free(fmu);
}

const FmuVariable* fmuFindVariable(const Fmu* fmu, const char* name)
{
    size_t index;
    if (!fmu || !name) return NULL;
    for (index = 0; index < fmu->nVariables; index++)
        if (fmu->variables[index].name && strcmp(fmu->variables[index].name, name) == 0)
            return &fmu->variables[index];
    return NULL;
}
