/*
 * Co-simulation master for a single FMI 3.0 Co-Simulation FMU.
 *
 * The master supports
 *
 *   - basic co-simulation, where the FMU is instantiated without event mode
 *     and handles all events internally,
 *   - event mode co-simulation, where the master takes the FMU into event
 *     mode whenever an input clock is due, the FMU requests event handling or
 *     a time event announced by fmi3UpdateDiscreteStates is reached,
 *
 * both with and without early return from fmi3DoStep being allowed.
 *
 * Periodic input clocks are activated by the master according to their
 * interval and shift, countdown input clocks when the countdown reported by
 * the FMU in event mode expires, triggered input clocks whenever the input
 * file asks for it, and output clocks are polled in every event mode.
 *
 * Inputs are read from and outputs written to CSV files, with String values
 * as double quoted strings and Binary values as hexadecimal octets.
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
#include "fmu.h"
#include "util.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_EVENT_ITERATIONS 100

/*
 * Model representation
 */

/* The value of a String or Binary element; strings are additionally NUL
   terminated, which is not included in the size */
typedef struct {
    unsigned char* data;
    size_t size;
} Octets;

typedef struct {
    int valid;
    size_t nValues;             /* number of array elements held */
    double* numbers;            /* values of numeric and Boolean variables */
    Octets* octets;             /* values of String and Binary variables */
} PortValue;

typedef struct {
    const FmuVariable* variable;
    PortValue value;
} Port;

typedef struct {
    const FmuVariable* variable;
    int input;                  /* input clock, activated by the master */
    int periodic;
    int countdown;              /* countdown clock, scheduled by the FMU */
    int scheduled;              /* the interval of the periodic clock is known,
                                   or the countdown of the countdown clock runs */
    double interval;
    double shift;
    double base;                /* time of the first activation of the schedule,
                                   or the tick of a running countdown */
    unsigned long activations;  /* activations performed since base */
    int triggerPending;         /* activation requested by the input file */
    int active;                 /* active in the current event iteration */
    int recorded;               /* active at the current communication point */
} Clock;

typedef struct {
    int port;                   /* index into the inputs, or -1 */
    size_t element;
    int clock;                  /* index into the clocks, or -1 */
    FmuVariableType type;       /* type of the input variable */
} InputColumn;

typedef struct {
    InputColumn* columns;
    size_t nColumns;
    double* times;
    double* values;             /* nRows x nColumns, NAN for empty cells */
    Octets* octets;             /* nRows x nColumns, values of String and Binary cells */
    size_t nRows;
    size_t nextRow;             /* first row not yet applied */
} InputTable;

typedef struct {
    size_t port;
    size_t element;
    char* label;
} RecordColumn;

typedef enum {
    SELECT_ALL,                 /* all variables */
    SELECT_UNCLOCKED,           /* variables not bound to a clock */
    SELECT_ACTIVE_CLOCKED       /* variables bound to a currently active clock */
} PortSelection;

typedef struct {
    const SimulatorOptions* options;
    Fmu* fmu;
    fmi3Instance instance;
    int initialized;

    int eventModeUsed;
    int earlyReturnAllowed;
    int inEventMode;

    Port* outputs;
    size_t nOutputs;
    Port* inputs;
    size_t nInputs;

    Clock* clocks;
    size_t nClocks;

    RecordColumn* columns;
    size_t nColumns;

    InputTable input;

    double startTime;
    double stopTime;
    double stepSize;
    double outputInterval;
    double tolerance;
    unsigned long sampleIndex;

    int nextEventTimeDefined;
    double nextEventTime;
    int eventPending;           /* the last fmi3DoStep asked for event handling */
    int terminated;

    unsigned long nEvents;
    unsigned long nEarlyReturns;

    int warnedAboutClockGrid;
    int warnedAboutTriggerDelay;
    int warnedAboutEvaluate;
} Simulator;

/*
 * Diagnostics
 */

static int gVerbose = 0;

static void trace(const char* format, ...)
{
    va_list arguments;
    if (!gVerbose) return;
    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);
    fputc('\n', stderr);
}

static void warn(const char* format, ...)
{
    va_list arguments;
    fputs("Warning: ", stderr);
    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);
    fputc('\n', stderr);
}

static void fail(const char* format, ...)
{
    va_list arguments;
    fputs("Error: ", stderr);
    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);
    fputc('\n', stderr);
}

static void logMessageCallback(fmi3InstanceEnvironment instanceEnvironment,
                               fmi3Status status, fmi3String category, fmi3String message)
{
    const char* instanceName = (const char*)instanceEnvironment;
    static const char* kStatus[] = { "OK", "Warning", "Discard", "Error", "Fatal" };
    if (status == fmi3OK && !gVerbose) return;
    fprintf(stderr, "[%s] %s%s%s: %s\n",
            instanceName ? instanceName : "?",
            kStatus[status <= fmi3Fatal ? (int)status : 0],
            category ? "/" : "", category ? category : "",
            message ? message : "");
}

/*
 * Port values
 */

static int isOctetType(FmuVariableType type)
{
    return type == FMU_TYPE_STRING || type == FMU_TYPE_BINARY;
}

/* Replace the contents of an element with a copy of the given octets, always
   followed by a NUL so that strings can be passed on directly */
static int octetsAssign(Octets* octets, const void* data, size_t size)
{
    unsigned char* copy = (unsigned char*)malloc(size + 1);
    if (!copy) return -1;
    if (size > 0) memcpy(copy, data, size);
    copy[size] = '\0';
    free(octets->data);
    octets->data = copy;
    octets->size = size;
    return 0;
}

static void octetsClear(Octets* octets)
{
    free(octets->data);
    octets->data = NULL;
    octets->size = 0;
}

static int hexDigit(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Decode the xs:hexBinary representation of a Binary value */
static int octetsFromHex(Octets* octets, const char* text)
{
    const size_t length = strlen(text);
    unsigned char* bytes;
    size_t index;
    int status;

    if (length % 2 != 0) return -1;
    bytes = (unsigned char*)malloc(length / 2 + 1);
    if (!bytes) return -1;
    for (index = 0; index < length / 2; index++) {
        int high = hexDigit((unsigned char)text[2 * index]);
        int low = hexDigit((unsigned char)text[2 * index + 1]);
        if (high < 0 || low < 0) {
            free(bytes);
            return -1;
        }
        bytes[index] = (unsigned char)(high * 16 + low);
    }
    status = octetsAssign(octets, bytes, length / 2);
    free(bytes);
    return status;
}

static void portValueClear(PortValue* value)
{
    size_t element;
    if (value->octets)
        for (element = 0; element < value->nValues; element++) octetsClear(&value->octets[element]);
    free(value->octets);
    value->octets = NULL;
    free(value->numbers);
    value->numbers = NULL;
    value->nValues = 0;
    value->valid = 0;
}

/* Scratch space for the array valued accessors, grown as needed, since the
   master is strictly single threaded */
static void* gScratch = NULL;
static size_t gScratchSize = 0;

static void* scratchBuffer(size_t bytes)
{
    if (bytes > gScratchSize) {
        void* grown = realloc(gScratch, bytes);
        if (!grown) return NULL;
        gScratch = grown;
        gScratchSize = bytes;
    }
    return gScratch;
}

static void scratchRelease(void)
{
    free(gScratch);
    gScratch = NULL;
    gScratchSize = 0;
}

/* The number of values a variable holds, which is one for scalars */
static size_t valueCount(const FmuVariable* variable)
{
    return variable->nValues > 0 ? variable->nValues : 1;
}


static int portValueAllocate(PortValue* value, size_t count, FmuVariableType type)
{
    if (value->nValues == count && (value->numbers || value->octets)) return 0;
    portValueClear(value);
    if (isOctetType(type))
        value->octets = (Octets*)calloc(count ? count : 1, sizeof(Octets));
    else
        value->numbers = (double*)calloc(count ? count : 1, sizeof(double));
    if (!value->numbers && !value->octets) return -1;
    value->nValues = count;
    return 0;
}

/* Initialize a port value from the start values of its variable: a whitespace
   separated list for numeric arrays, and one Start element per array element
   for String and Binary variables, where the last one applies to any
   remaining elements */
static int portValueFromStart(PortValue* value, const FmuVariable* variable)
{
    const char* cursor = variable->start;
    size_t element;

    if (portValueAllocate(value, valueCount(variable), variable->type) != 0) return -1;

    if (isOctetType(variable->type)) {
        for (element = 0; element < value->nValues; element++) {
            const char* start = variable->nStarts == 0 ? "" :
                variable->starts[element < variable->nStarts ? element : variable->nStarts - 1];
            int status = variable->type == FMU_TYPE_STRING ?
                octetsAssign(&value->octets[element], start, strlen(start)) :
                octetsFromHex(&value->octets[element], start);
            if (status != 0 && octetsAssign(&value->octets[element], "", 0) != 0) return -1;
        }
        return 0;
    }

    if (!cursor) return 0;

    for (element = 0; element < value->nValues && *cursor; element++) {
        char* end = NULL;
        while (*cursor == ' ' || *cursor == '\t' || *cursor == '\n' || *cursor == '\r') cursor++;
        if (strncmp(cursor, "true", 4) == 0) {
            value->numbers[element] = 1.0;
            cursor += 4;
            continue;
        }
        if (strncmp(cursor, "false", 5) == 0) {
            value->numbers[element] = 0.0;
            cursor += 5;
            continue;
        }
        value->numbers[element] = strtod(cursor, &end);
        if (end == cursor) break;
        cursor = end;
    }
    return 0;
}

/* Read a variable of any FMI 3.0 type except Clock into the cached value of a port */
#define PORT_GET_NUMERIC(TYPE_ENUM, CTYPE, GETTER)                                  \
    case TYPE_ENUM: {                                                               \
        CTYPE* buffer = (CTYPE*)scratchBuffer(count * sizeof(CTYPE));               \
        size_t element;                                                             \
        if (!fmu->GETTER || !buffer) break;                                         \
        status = fmu->GETTER(simulator->instance, &vr, 1, buffer, count);           \
        if (status > fmi3Warning) break;                                            \
        for (element = 0; element < count; element++)                               \
            port->value.numbers[element] = (double)buffer[element];                 \
        break;                                                                      \
    }

static fmi3Status portGet(Simulator* simulator, Port* port)
{
    const Fmu* fmu = simulator->fmu;
    const fmi3ValueReference vr = port->variable->valueReference;
    const size_t count = valueCount(port->variable);
    fmi3Status status = fmi3Error;

    if (portValueAllocate(&port->value, count, port->variable->type) != 0) return fmi3Error;

    switch (port->variable->type) {
        PORT_GET_NUMERIC(FMU_TYPE_FLOAT64, fmi3Float64, getFloat64)
        PORT_GET_NUMERIC(FMU_TYPE_FLOAT32, fmi3Float32, getFloat32)
        PORT_GET_NUMERIC(FMU_TYPE_INT8, fmi3Int8, getInt8)
        PORT_GET_NUMERIC(FMU_TYPE_UINT8, fmi3UInt8, getUInt8)
        PORT_GET_NUMERIC(FMU_TYPE_INT16, fmi3Int16, getInt16)
        PORT_GET_NUMERIC(FMU_TYPE_UINT16, fmi3UInt16, getUInt16)
        PORT_GET_NUMERIC(FMU_TYPE_INT32, fmi3Int32, getInt32)
        PORT_GET_NUMERIC(FMU_TYPE_UINT32, fmi3UInt32, getUInt32)
        PORT_GET_NUMERIC(FMU_TYPE_INT64, fmi3Int64, getInt64)
        PORT_GET_NUMERIC(FMU_TYPE_UINT64, fmi3UInt64, getUInt64)
        PORT_GET_NUMERIC(FMU_TYPE_BOOLEAN, fmi3Boolean, getBoolean)
        case FMU_TYPE_STRING: {
            fmi3String* buffer = (fmi3String*)scratchBuffer(count * sizeof(fmi3String));
            size_t element;
            if (!fmu->getString || !buffer) break;
            status = fmu->getString(simulator->instance, &vr, 1, buffer, count);
            if (status > fmi3Warning) break;
            for (element = 0; element < count; element++) {
                const char* text = buffer[element] ? buffer[element] : "";
                if (octetsAssign(&port->value.octets[element], text, strlen(text)) != 0) return fmi3Error;
            }
            break;
        }
        case FMU_TYPE_BINARY: {
            /* The value pointers and sizes share one scratch buffer */
            fmi3Binary* buffer = (fmi3Binary*)scratchBuffer(count * (sizeof(fmi3Binary) + sizeof(size_t)));
            size_t* sizes = buffer ? (size_t*)(void*)(buffer + count) : NULL;
            size_t element;
            if (!fmu->getBinary || !buffer) break;
            status = fmu->getBinary(simulator->instance, &vr, 1, sizes, buffer, count);
            if (status > fmi3Warning) break;
            for (element = 0; element < count; element++) {
                if (octetsAssign(&port->value.octets[element], buffer[element],
                                 buffer[element] ? sizes[element] : 0) != 0)
                    return fmi3Error;
            }
            break;
        }
        default:
            return fmi3OK;
    }

    if (status <= fmi3Warning) port->value.valid = 1;
    return status;
}

/* Write the cached value of a port to its variable */
#define PORT_SET_NUMERIC(TYPE_ENUM, CTYPE, SETTER)                                  \
    case TYPE_ENUM: {                                                               \
        CTYPE* buffer = (CTYPE*)scratchBuffer(count * sizeof(CTYPE));               \
        size_t element;                                                             \
        if (!fmu->SETTER || !buffer) break;                                         \
        for (element = 0; element < count; element++)                               \
            buffer[element] = (CTYPE)(element < value->nValues ? value->numbers[element] : 0.0); \
        return fmu->SETTER(simulator->instance, &vr, 1, buffer, count);             \
    }

static fmi3Status portSet(Simulator* simulator, const Port* port)
{
    const Fmu* fmu = simulator->fmu;
    const FmuVariable* variable = port->variable;
    const PortValue* value = &port->value;
    const fmi3ValueReference vr = variable->valueReference;
    const size_t count = valueCount(variable);

    if (!value->valid) return fmi3OK;

    switch (variable->type) {
        PORT_SET_NUMERIC(FMU_TYPE_FLOAT64, fmi3Float64, setFloat64)
        PORT_SET_NUMERIC(FMU_TYPE_FLOAT32, fmi3Float32, setFloat32)
        PORT_SET_NUMERIC(FMU_TYPE_INT8, fmi3Int8, setInt8)
        PORT_SET_NUMERIC(FMU_TYPE_UINT8, fmi3UInt8, setUInt8)
        PORT_SET_NUMERIC(FMU_TYPE_INT16, fmi3Int16, setInt16)
        PORT_SET_NUMERIC(FMU_TYPE_UINT16, fmi3UInt16, setUInt16)
        PORT_SET_NUMERIC(FMU_TYPE_INT32, fmi3Int32, setInt32)
        PORT_SET_NUMERIC(FMU_TYPE_UINT32, fmi3UInt32, setUInt32)
        PORT_SET_NUMERIC(FMU_TYPE_INT64, fmi3Int64, setInt64)
        PORT_SET_NUMERIC(FMU_TYPE_UINT64, fmi3UInt64, setUInt64)
        PORT_SET_NUMERIC(FMU_TYPE_BOOLEAN, fmi3Boolean, setBoolean)
        case FMU_TYPE_STRING: {
            fmi3String* buffer = (fmi3String*)scratchBuffer(count * sizeof(fmi3String));
            size_t element;
            if (!fmu->setString || !buffer) break;
            for (element = 0; element < count; element++)
                buffer[element] = element < value->nValues && value->octets[element].data ?
                    (fmi3String)value->octets[element].data : "";
            return fmu->setString(simulator->instance, &vr, 1, buffer, count);
        }
        case FMU_TYPE_BINARY: {
            static const fmi3Byte empty = 0;
            fmi3Binary* buffer = (fmi3Binary*)scratchBuffer(count * (sizeof(fmi3Binary) + sizeof(size_t)));
            size_t* sizes = buffer ? (size_t*)(void*)(buffer + count) : NULL;
            size_t element;
            if (!fmu->setBinary || !buffer) break;
            for (element = 0; element < count; element++) {
                const Octets* octets = element < value->nValues ? &value->octets[element] : NULL;
                buffer[element] = octets && octets->data ? octets->data : &empty;
                sizes[element] = octets ? octets->size : 0;
            }
            return fmu->setBinary(simulator->instance, &vr, 1, sizes, buffer, count);
        }
        default:
            return fmi3OK;
    }
    return fmi3Error;
}

/*
 * Model construction
 */

static int findClock(const Simulator* simulator, fmi3ValueReference valueReference)
{
    size_t index;
    for (index = 0; index < simulator->nClocks; index++)
        if (simulator->clocks[index].variable->valueReference == valueReference) return (int)index;
    return -1;
}

static int findInput(const Simulator* simulator, const FmuVariable* variable)
{
    size_t index;
    for (index = 0; index < simulator->nInputs; index++)
        if (simulator->inputs[index].variable == variable) return (int)index;
    return -1;
}

/* Whether a variable is bound to at least one clock known to the master */
static int isClocked(const Simulator* simulator, const FmuVariable* variable)
{
    size_t index;
    for (index = 0; index < variable->nClocks; index++)
        if (findClock(simulator, variable->clocks[index]) >= 0) return 1;
    return 0;
}

static int hasActiveClock(const Simulator* simulator, const FmuVariable* variable)
{
    size_t index;
    for (index = 0; index < variable->nClocks; index++) {
        int clock = findClock(simulator, variable->clocks[index]);
        if (clock >= 0 && simulator->clocks[clock].active) return 1;
    }
    return 0;
}

static int isSelected(const Simulator* simulator, const FmuVariable* variable, PortSelection selection)
{
    switch (selection) {
        case SELECT_ALL: return 1;
        case SELECT_UNCLOCKED: return !isClocked(simulator, variable);
        case SELECT_ACTIVE_CLOCKED: return isClocked(simulator, variable) && hasActiveClock(simulator, variable);
    }
    return 0;
}

static int buildModel(Simulator* simulator)
{
    const Fmu* fmu = simulator->fmu;
    size_t index, nOutputs = 0, nInputs = 0, nClocks = 0, nColumns = 0;

    for (index = 0; index < fmu->nVariables; index++) {
        const FmuVariable* variable = &fmu->variables[index];
        if (variable->type == FMU_TYPE_CLOCK) {
            if (variable->causality == FMU_CAUSALITY_INPUT || variable->causality == FMU_CAUSALITY_OUTPUT)
                nClocks++;
        } else {
            if (variable->causality == FMU_CAUSALITY_OUTPUT) {
                nOutputs++;
                nColumns += valueCount(variable);
            } else if (variable->causality == FMU_CAUSALITY_INPUT) {
                nInputs++;
            }
        }
    }

    simulator->clocks = (Clock*)calloc(nClocks ? nClocks : 1, sizeof(Clock));
    simulator->outputs = (Port*)calloc(nOutputs ? nOutputs : 1, sizeof(Port));
    simulator->inputs = (Port*)calloc(nInputs ? nInputs : 1, sizeof(Port));
    simulator->columns = (RecordColumn*)calloc(nColumns ? nColumns : 1, sizeof(RecordColumn));
    if (!simulator->clocks || !simulator->outputs || !simulator->inputs || !simulator->columns) return -1;

    for (index = 0; index < fmu->nVariables; index++) {
        const FmuVariable* variable = &fmu->variables[index];
        if (variable->type == FMU_TYPE_CLOCK) {
            Clock* clock;
            if (variable->causality != FMU_CAUSALITY_INPUT && variable->causality != FMU_CAUSALITY_OUTPUT)
                continue;
            clock = &simulator->clocks[simulator->nClocks++];
            clock->variable = variable;
            clock->input = variable->causality == FMU_CAUSALITY_INPUT;
            clock->periodic = clock->input && variable->periodic;
            clock->countdown = clock->input && variable->countdown;
            clock->interval = variable->interval;
            clock->shift = variable->shift;
        } else {
            Port* port;
            if (variable->causality == FMU_CAUSALITY_OUTPUT) {
                port = &simulator->outputs[simulator->nOutputs++];
            } else if (variable->causality == FMU_CAUSALITY_INPUT) {
                port = &simulator->inputs[simulator->nInputs++];
            } else {
                continue;
            }
            port->variable = variable;
            if (portValueFromStart(&port->value, variable) != 0) return -1;
        }
    }

    for (index = 0; index < simulator->nOutputs; index++) {
        const FmuVariable* variable = simulator->outputs[index].variable;
        size_t element, elements = valueCount(variable);
        for (element = 0; element < elements; element++) {
            RecordColumn* column = &simulator->columns[simulator->nColumns++];
            char label[512];
            column->port = index;
            column->element = element;
            if (variable->nValues > 1)
                snprintf(label, sizeof(label), "%s[%u]", variable->name, (unsigned)element);
            else
                snprintf(label, sizeof(label), "%s", variable->name);
            column->label = utilStrdup(label);
            if (!column->label) return -1;
        }
    }
    return 0;
}

/*
 * Input file
 */

/* A cell of the input file, unescaped in place */
typedef struct {
    char* text;
    int quoted;                 /* the cell was given as a double quoted string */
} Cell;

static int isBlank(int c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

/* Parse the next record of the input file in place, following RFC 4180:
   cells are separated by commas, and quoted cells may contain commas, line
   breaks and quotes doubled as "".  Returns the number of cells, 0 at the end
   of the file, or (size_t)-1 on errors, with *cursor advanced past the record
   and *lineNumber counting the lines consumed. */
static size_t parseRecord(char** cursor, Cell** cells, size_t* capacity, size_t* lineNumber,
                          const char** error)
{
    char* read = *cursor;
    size_t count = 0;

    *error = NULL;
    if (!read || !*read) return 0;

    for (;;) {
        Cell cell;
        char* write;
        char terminator;

        if (count == *capacity) {
            size_t newCapacity = *capacity ? *capacity * 2 : 16;
            Cell* grown = (Cell*)realloc(*cells, newCapacity * sizeof(Cell));
            if (!grown) {
                *error = "out of memory";
                return (size_t)-1;
            }
            *cells = grown;
            *capacity = newCapacity;
        }

        while (isBlank((unsigned char)*read)) read++;
        cell.text = write = read;
        cell.quoted = *read == '"';
        if (cell.quoted) {
            cell.text = write = ++read;
            for (;;) {
                if (*read == '\0') {
                    *error = "unterminated quoted string";
                    return (size_t)-1;
                }
                if (*read == '"') {
                    if (read[1] != '"') break;
                    read++;
                }
                if (*read == '\n') (*lineNumber)++;
                *write++ = *read++;
            }
            read++;
            while (isBlank((unsigned char)*read)) read++;
            if (*read != ',' && *read != '\n' && *read != '\0') {
                *error = "unexpected characters after a quoted string";
                return (size_t)-1;
            }
            terminator = *read;
        } else {
            while (*read != ',' && *read != '\n' && *read != '\0') read++;
            terminator = *read;
            write = read;
            while (write > cell.text && isBlank((unsigned char)write[-1])) write--;
        }
        *write = '\0';
        (*cells)[count++] = cell;

        if (terminator == '\0') {
            *cursor = read;
            break;
        }
        read++;
        if (terminator == '\n') {
            (*lineNumber)++;
            *cursor = read;
            break;
        }
    }
    return count;
}

static int parseNumber(const char* text, double* value)
{
    char* end = NULL;
    if (strcmp(text, "true") == 0) { *value = 1.0; return 0; }
    if (strcmp(text, "false") == 0) { *value = 0.0; return 0; }
    *value = strtod(text, &end);
    return (!*text || end == text || *end) ? -1 : 0;
}

/* Parse a cell for a column, giving NAN for empty cells, which keep the
   previous value: strings have to be double quoted, binaries are given in
   hexadecimal without quotes, with "" for an empty binary */
static int parseCell(const Cell* cell, const InputColumn* column, double* value, Octets* octets,
                     const char** error)
{
    *value = NAN;
    if (!cell->quoted && !*cell->text) return 0;

    if (column->port >= 0 && column->type == FMU_TYPE_STRING) {
        if (!cell->quoted) {
            *error = "strings have to be double quoted";
            return -1;
        }
        if (octetsAssign(octets, cell->text, strlen(cell->text)) != 0) {
            *error = "out of memory";
            return -1;
        }
        *value = 0.0;
        return 0;
    }
    if (column->port >= 0 && column->type == FMU_TYPE_BINARY) {
        if (cell->quoted && *cell->text) {
            *error = "binaries have to be given in hexadecimal without quotes";
            return -1;
        }
        if (octetsFromHex(octets, cell->text) != 0) {
            *error = "invalid hexadecimal binary";
            return -1;
        }
        *value = 0.0;
        return 0;
    }
    if (parseNumber(cell->text, value) != 0) {
        *error = "invalid number";
        return -1;
    }
    return 0;
}

/* Map a column header to an input variable or input clock of the FMU, which
   for array variables may address a single element as name[index] */
static int mapInputColumn(Simulator* simulator, const char* name, InputColumn* column)
{
    const FmuVariable* variable = fmuFindVariable(simulator->fmu, name);
    size_t element = 0;
    int port;

    column->port = -1;
    column->clock = -1;
    column->element = 0;

    if (!variable) {
        const char* bracket = strrchr(name, '[');
        size_t length = strlen(name);
        if (bracket && length > 0 && name[length - 1] == ']') {
            char* base = utilStrndup(name, (size_t)(bracket - name));
            char* end = NULL;
            unsigned long parsed = strtoul(bracket + 1, &end, 10);
            if (base && end && *end == ']') {
                variable = fmuFindVariable(simulator->fmu, base);
                element = (size_t)parsed;
            }
            free(base);
        }
    }

    if (!variable) {
        warn("Input file column %s does not match any variable of the FMU and is ignored", name);
        return 0;
    }

    if (variable->type == FMU_TYPE_CLOCK) {
        int clock = findClock(simulator, variable->valueReference);
        if (clock < 0 || !simulator->clocks[clock].input) {
            warn("Input file column %s is not an input clock and is ignored", name);
        } else if (simulator->clocks[clock].periodic) {
            warn("Input file column %s is a periodic clock, which is activated by the "
                 "simulator according to its interval, and is ignored", name);
        } else if (simulator->clocks[clock].countdown) {
            warn("Input file column %s is a countdown clock, which is activated by the "
                 "simulator when the countdown of the FMU expires, and is ignored", name);
        } else {
            column->clock = clock;
        }
        return 0;
    }

    port = findInput(simulator, variable);
    if (port < 0) {
        warn("Input file column %s is not an input of the FMU and is ignored", name);
        return 0;
    }
    if (element >= valueCount(variable)) {
        warn("Input file column %s addresses an element beyond the %u elements of %s and is ignored",
             name, (unsigned)valueCount(variable), variable->name);
        return 0;
    }
    column->port = port;
    column->element = element;
    column->type = variable->type;
    return 0;
}

static int readInputFile(Simulator* simulator, const char* path)
{
    InputTable* table = &simulator->input;
    unsigned char* data = NULL;
    size_t size = 0, cellCapacity = 0, rowCapacity = 0, lineNumber = 1;
    Cell* cells = NULL;
    char* cursor;
    int haveHeader = 0;
    int status = -1;

    if (utilReadFile(path, &data, &size) != 0) {
        fail("Cannot read the input file %s", path);
        return -1;
    }

    cursor = (char*)data;
    for (;;) {
        const size_t recordLine = lineNumber;
        const char* error = NULL;
        size_t nCells, index, row;

        if (*cursor == '#') {
            /* Comment lines */
            char* newline = strchr(cursor, '\n');
            if (!newline) break;
            cursor = newline + 1;
            lineNumber++;
            continue;
        }

        nCells = parseRecord(&cursor, &cells, &cellCapacity, &lineNumber, &error);
        if (nCells == (size_t)-1) {
            fail("%s:%u: %s", path, (unsigned)recordLine, error);
            goto cleanup;
        }
        if (nCells == 0) break;
        if (nCells == 1 && !cells[0].quoted && !*cells[0].text) continue;

        if (!haveHeader) {
            /* The first column holds the time, whatever its name */
            table->nColumns = nCells - 1;
            table->columns = (InputColumn*)calloc(table->nColumns ? table->nColumns : 1, sizeof(InputColumn));
            if (!table->columns) {
                fail("Out of memory");
                goto cleanup;
            }
            for (index = 0; index < table->nColumns; index++)
                if (mapInputColumn(simulator, cells[index + 1].text, &table->columns[index]) != 0) goto cleanup;
            haveHeader = 1;
            continue;
        }

        if (table->nRows == rowCapacity) {
            const size_t width = table->nColumns ? table->nColumns : 1;
            size_t newCapacity = rowCapacity ? rowCapacity * 2 : 64;
            double* times = (double*)realloc(table->times, newCapacity * sizeof(double));
            double* values;
            Octets* octets;
            if (!times) {
                fail("Out of memory");
                goto cleanup;
            }
            table->times = times;
            values = (double*)realloc(table->values, newCapacity * width * sizeof(double));
            if (!values) {
                fail("Out of memory");
                goto cleanup;
            }
            table->values = values;
            octets = (Octets*)realloc(table->octets, newCapacity * width * sizeof(Octets));
            if (!octets) {
                fail("Out of memory");
                goto cleanup;
            }
            memset(octets + rowCapacity * width, 0, (newCapacity - rowCapacity) * width * sizeof(Octets));
            table->octets = octets;
            rowCapacity = newCapacity;
        }

        row = table->nRows;
        if (parseNumber(cells[0].text, &table->times[row]) != 0) {
            fail("%s:%u: invalid time %s", path, (unsigned)recordLine, cells[0].text);
            goto cleanup;
        }
        if (row > 0 && table->times[row] < table->times[row - 1]) {
            fail("%s:%u: the time %s is smaller than the time of the previous row",
                 path, (unsigned)recordLine, cells[0].text);
            goto cleanup;
        }
        table->nRows++;
        for (index = 0; index < table->nColumns; index++) {
            double* value = &table->values[row * table->nColumns + index];
            Octets* octets = &table->octets[row * table->nColumns + index];
            if (index + 1 >= nCells) {
                *value = NAN;
            } else if (parseCell(&cells[index + 1], &table->columns[index], value, octets, &error) != 0) {
                fail("%s:%u: %s in column %u: %s",
                     path, (unsigned)recordLine, error, (unsigned)(index + 2), cells[index + 1].text);
                goto cleanup;
            }
        }
    }

    if (!haveHeader) {
        fail("The input file %s does not contain a header line", path);
        goto cleanup;
    }
    trace("Read %u rows with %u columns from %s", (unsigned)table->nRows, (unsigned)table->nColumns, path);
    status = 0;

cleanup:
    free(cells);
    free(data);
    return status;
}

/* Apply all rows of the input file up to the given time: values are held
   until the next row giving a value for the same column, and triggered clocks
   become pending for activation at the next communication point */
static int advanceInputs(Simulator* simulator, double time)
{
    InputTable* table = &simulator->input;

    while (table->nextRow < table->nRows && table->times[table->nextRow] <= time + simulator->tolerance) {
        const double rowTime = table->times[table->nextRow];
        const double* row = &table->values[table->nextRow * table->nColumns];
        const Octets* octets = &table->octets[table->nextRow * table->nColumns];
        size_t index;

        for (index = 0; index < table->nColumns; index++) {
            const InputColumn* column = &table->columns[index];
            if (isnan(row[index])) continue;
            if (column->clock >= 0) {
                if (row[index] == 0.0) continue;
                simulator->clocks[column->clock].triggerPending = 1;
                if (!simulator->warnedAboutTriggerDelay && rowTime < time - simulator->tolerance) {
                    warn("Clock %s is triggered at %g, which is not a communication point; "
                         "its activation is delayed to %g",
                         simulator->clocks[column->clock].variable->name, rowTime, time);
                    simulator->warnedAboutTriggerDelay = 1;
                }
            } else if (column->port >= 0) {
                Port* port = &simulator->inputs[column->port];
                if (isOctetType(column->type)) {
                    if (octetsAssign(&port->value.octets[column->element],
                                     octets[index].data, octets[index].size) != 0) {
                        fail("Out of memory");
                        return -1;
                    }
                } else {
                    port->value.numbers[column->element] = row[index];
                }
                port->value.valid = 1;
            }
        }
        table->nextRow++;
    }
    return 0;
}

/*
 * Experiment settings
 */

static void determineExperiment(Simulator* simulator)
{
    const SimulatorOptions* options = simulator->options;
    const Fmu* fmu = simulator->fmu;

    simulator->startTime = 0.0;
    if (fmu->hasDefaultStartTime) simulator->startTime = fmu->defaultStartTime;
    if (options->hasStartTime) simulator->startTime = options->startTime;

    simulator->stopTime = simulator->startTime + 1.0;
    if (fmu->hasDefaultStopTime) simulator->stopTime = fmu->defaultStopTime;
    if (options->hasStopTime) simulator->stopTime = options->stopTime;

    simulator->stepSize = 0.001;
    if (fmu->hasDefaultStepSize && fmu->defaultStepSize > 0.0) simulator->stepSize = fmu->defaultStepSize;
    if (options->hasStepSize) simulator->stepSize = options->stepSize;

    simulator->outputInterval = simulator->stepSize;
    if (options->hasOutputInterval) simulator->outputInterval = options->outputInterval;

    simulator->tolerance = simulator->stepSize * 1e-6;
}

/*
 * Clock schedules
 */

/* Determine the intervals of the periodic input clocks in initialization
   mode, querying the FMU for the ones that are not constant or lack an
   interval in the model description */
static void initializeClockSchedules(Simulator* simulator)
{
    const Fmu* fmu = simulator->fmu;
    size_t index;

    for (index = 0; index < simulator->nClocks; index++) {
        Clock* clock = &simulator->clocks[index];
        const FmuVariable* variable = clock->variable;

        if (!clock->periodic) continue;

        if ((variable->intervalQueried || !variable->hasInterval) && fmu->getIntervalDecimal) {
            fmi3ValueReference vr = variable->valueReference;
            fmi3Float64 interval = 0.0, shift = clock->shift;
            fmi3IntervalQualifier qualifier = fmi3IntervalNotYetKnown;

            if (fmu->getIntervalDecimal(simulator->instance, &vr, 1, &interval, &qualifier) <= fmi3Warning) {
                if (qualifier != fmi3IntervalNotYetKnown) clock->interval = interval;
                if (fmu->getShiftDecimal &&
                    fmu->getShiftDecimal(simulator->instance, &vr, 1, &shift) <= fmi3Warning)
                    clock->shift = shift;
                trace("Clock %s: queried interval %g, shift %g", variable->name, clock->interval, clock->shift);
            } else if (!variable->hasInterval) {
                warn("Cannot query the interval of clock %s", variable->name);
            }
        }

        clock->scheduled = clock->interval > 0.0;
        clock->base = simulator->startTime + clock->shift;
        clock->activations = 0;
        if (!clock->scheduled)
            warn("Clock %s has no known interval, so it is not activated", variable->name);
    }
}

/* Tunable clocks may change their interval at every activation */
static void updateClockSchedules(Simulator* simulator, double time)
{
    const Fmu* fmu = simulator->fmu;
    size_t index;

    if (!fmu->getIntervalDecimal) return;

    for (index = 0; index < simulator->nClocks; index++) {
        Clock* clock = &simulator->clocks[index];
        fmi3ValueReference vr = clock->variable->valueReference;
        fmi3Float64 interval = 0.0;
        fmi3IntervalQualifier qualifier = fmi3IntervalUnchanged;

        if (!clock->periodic || !clock->variable->intervalQueried) continue;
        if (!clock->recorded && clock->scheduled) continue;
        if (fmu->getIntervalDecimal(simulator->instance, &vr, 1, &interval, &qualifier) > fmi3Warning) continue;

        if ((qualifier == fmi3IntervalChanged || !clock->scheduled) &&
            qualifier != fmi3IntervalNotYetKnown && interval > 0.0) {
            trace("t=%g: clock %s changes its interval to %g", time, clock->variable->name, interval);
            clock->interval = interval;
            clock->base = time;
            clock->activations = 1;
            clock->scheduled = 1;
        }
    }
}

static double nextClockActivation(const Clock* clock)
{
    if (clock->countdown) return clock->base;
    return clock->base + (double)clock->activations * clock->interval;
}

/* Query the countdowns of the countdown clocks in event mode: a changed
   interval (re)starts the countdown, which expires interval seconds from now,
   while unchanged or not yet known intervals leave the countdown as it is */
static int queryCountdownClocks(Simulator* simulator, double time)
{
    const Fmu* fmu = simulator->fmu;
    size_t index;

    for (index = 0; index < simulator->nClocks; index++) {
        Clock* clock = &simulator->clocks[index];
        fmi3ValueReference vr = clock->variable->valueReference;
        fmi3Float64 interval = 0.0;
        fmi3IntervalQualifier qualifier = fmi3IntervalNotYetKnown;

        if (!clock->countdown) continue;
        if (!fmu->getIntervalDecimal) {
            fail("The FMU has countdown clocks but does not export fmi3GetIntervalDecimal");
            return -1;
        }
        if (fmu->getIntervalDecimal(simulator->instance, &vr, 1, &interval, &qualifier) > fmi3Warning) {
            fail("Cannot query the countdown of clock %s at %g", clock->variable->name, time);
            return -1;
        }
        if (qualifier != fmi3IntervalChanged) continue;
        if (interval < 0.0) {
            warn("Clock %s reports the negative countdown %g at %g, which is ignored",
                 clock->variable->name, interval, time);
            continue;
        }
        trace("t=%g: clock %s counts down to %g", time, clock->variable->name, time + interval);
        clock->scheduled = 1;
        clock->base = time + interval;
    }
    return 0;
}

/* Activate the countdown clocks whose countdown has expired at the given time */
static int markExpiredCountdowns(Simulator* simulator, double time)
{
    const double tolerance = simulator->tolerance;
    size_t index;
    int count = 0;

    for (index = 0; index < simulator->nClocks; index++) {
        Clock* clock = &simulator->clocks[index];
        if (!clock->countdown || !clock->scheduled) continue;
        /* Never activate a countdown clock before its countdown has expired:
           steps are cut exactly at the expiry, so no tolerance is needed */
        if (clock->base > time) continue;
        if (!simulator->warnedAboutClockGrid && fabs(clock->base - time) > tolerance) {
            warn("Clock %s activates at %g, which is not a communication point; "
                 "its activation is delayed to %g", clock->variable->name, clock->base, time);
            simulator->warnedAboutClockGrid = 1;
        }
        clock->active = 1;
        clock->scheduled = 0;
        count++;
    }
    return count;
}

/* Mark the input clocks that are due at the given communication point */
static int markDueClocks(Simulator* simulator, double time)
{
    const double tolerance = simulator->tolerance;
    size_t index;
    int count = 0;

    for (index = 0; index < simulator->nClocks; index++) {
        Clock* clock = &simulator->clocks[index];
        clock->active = 0;
        if (!clock->input) continue;

        if (clock->periodic && clock->scheduled) {
            double next = nextClockActivation(clock);
            if (next <= time + tolerance) {
                if (!simulator->warnedAboutClockGrid && fabs(next - time) > tolerance) {
                    warn("Clock %s activates at %g, which is not a communication point; "
                         "its activation is delayed to %g", clock->variable->name, next, time);
                    simulator->warnedAboutClockGrid = 1;
                }
                clock->active = 1;
                /* Skip over any further activations that fall into the same step */
                do {
                    clock->activations++;
                } while (nextClockActivation(clock) <= time + tolerance);
            }
        }

        if (clock->triggerPending) {
            clock->active = 1;
            clock->triggerPending = 0;
        }

        if (clock->active) count++;
    }
    return count + markExpiredCountdowns(simulator, time);
}

/*
 * Data exchange
 */

static int setInputs(Simulator* simulator, PortSelection selection, double time)
{
    size_t index;
    for (index = 0; index < simulator->nInputs; index++) {
        const Port* port = &simulator->inputs[index];
        if (!port->value.valid || !isSelected(simulator, port->variable, selection)) continue;
        if (portSet(simulator, port) > fmi3Warning) {
            fail("Cannot set %s at %g", port->variable->name, time);
            return -1;
        }
    }
    return 0;
}

static int readOutputs(Simulator* simulator, PortSelection selection, double time)
{
    size_t index;
    for (index = 0; index < simulator->nOutputs; index++) {
        Port* port = &simulator->outputs[index];
        if (!isSelected(simulator, port->variable, selection)) continue;
        if (portGet(simulator, port) > fmi3Warning) {
            fail("Cannot read %s at %g", port->variable->name, time);
            return -1;
        }
    }
    return 0;
}

/*
 * Event handling
 */

/* Handle the event mode at a communication point if anything calls for it,
   setting *handled if an event actually took place */
static int handleEvents(Simulator* simulator, double time, int* handled)
{
    const Fmu* fmu = simulator->fmu;
    const double tolerance = simulator->tolerance;
    fmi3Boolean needUpdate = fmi3True, terminate = fmi3False;
    fmi3Boolean nominalsChanged = fmi3False, valuesChanged = fmi3False;
    fmi3Boolean nextEventTimeDefined = fmi3False;
    fmi3Float64 nextEventTime = 0.0;
    size_t index;
    int iteration, round = 0;
    int dueClocks, activeOutputClocks = 0;
    int timeEvent, stepEvent;

    *handled = 0;
    dueClocks = markDueClocks(simulator, time);
    timeEvent = simulator->nextEventTimeDefined && simulator->nextEventTime <= time + tolerance;
    stepEvent = simulator->eventPending;

    if (!simulator->inEventMode && dueClocks == 0 && !timeEvent && !stepEvent) return 0;

    if (!simulator->inEventMode) {
        if (fmu->enterEventMode(simulator->instance) > fmi3Warning) {
            fail("Cannot enter event mode at %g", time);
            return -1;
        }
        simulator->inEventMode = 1;
    }
    trace("t=%g: event mode%s%s%s", time,
          dueClocks ? " (input clocks)" : "", timeEvent ? " (time event)" : "",
          stepEvent ? " (requested by fmi3DoStep)" : "");

    simulator->eventPending = 0;
    if (timeEvent) simulator->nextEventTimeDefined = 0;

    /* Countdowns expiring immediately activate their clocks in a further round
       of the same event mode */
    for (;;) {
        int expired;

        for (index = 0; index < simulator->nClocks; index++) {
            Clock* clock = &simulator->clocks[index];
            if (clock->active) clock->recorded = 1;
        }

        for (index = 0; index < simulator->nClocks; index++) {
            Clock* clock = &simulator->clocks[index];
            fmi3ValueReference vr = clock->variable->valueReference;
            fmi3Clock activeValue = fmi3ClockActive;

            if (!clock->input || !clock->active) continue;
            if (!fmu->setClock) {
                fail("The FMU has input clocks but does not export fmi3SetClock");
                return -1;
            }
            trace("t=%g: activating clock %s", time, clock->variable->name);
            if (fmu->setClock(simulator->instance, &vr, 1, &activeValue) > fmi3Warning) {
                fail("Cannot activate clock %s at %g", clock->variable->name, time);
                return -1;
            }
        }

        if (setInputs(simulator, SELECT_ACTIVE_CLOCKED, time) != 0) return -1;

        for (index = 0; index < simulator->nClocks; index++) {
            Clock* clock = &simulator->clocks[index];
            fmi3ValueReference vr = clock->variable->valueReference;
            fmi3Clock value = fmi3ClockInactive;

            if (clock->input || !fmu->getClock) continue;
            if (fmu->getClock(simulator->instance, &vr, 1, &value) > fmi3Warning) {
                fail("Cannot read clock %s at %g", clock->variable->name, time);
                return -1;
            }
            clock->active = value ? 1 : 0;
            if (clock->active) {
                trace("t=%g: output clock %s is active", time, clock->variable->name);
                clock->recorded = 1;
                activeOutputClocks++;
            }
        }

        if (simulator->options->evaluate) {
            if (fmu->providesEvaluateDiscreteStates && fmu->evaluateDiscreteStates) {
                if (fmu->evaluateDiscreteStates(simulator->instance) > fmi3Warning) {
                    fail("Cannot evaluate the discrete states at %g", time);
                    return -1;
                }
            } else if (!simulator->warnedAboutEvaluate) {
                warn("The FMU does not provide fmi3EvaluateDiscreteStates, so it is not called");
                simulator->warnedAboutEvaluate = 1;
            }
        }

        /* Clocked outputs can only be read while their clock is active */
        if (readOutputs(simulator, SELECT_ACTIVE_CLOCKED, time) != 0) return -1;

        if (!fmu->updateDiscreteStates) {
            fail("The FMU has an event mode but does not export fmi3UpdateDiscreteStates");
            return -1;
        }
        needUpdate = fmi3True;
        iteration = 0;
        while (needUpdate && iteration++ < MAX_EVENT_ITERATIONS) {
            if (fmu->updateDiscreteStates(simulator->instance, &needUpdate, &terminate,
                                          &nominalsChanged, &valuesChanged,
                                          &nextEventTimeDefined, &nextEventTime) > fmi3Warning) {
                fail("Cannot update the discrete states at %g", time);
                return -1;
            }
            if (terminate) {
                printf("The FMU requested termination at %g s\n", time);
                simulator->terminated = 1;
                break;
            }
        }
        if (needUpdate && !terminate)
            warn("The discrete states did not settle at %g", time);
        if (simulator->terminated) break;

        if (queryCountdownClocks(simulator, time) != 0) return -1;
        for (index = 0; index < simulator->nClocks; index++) simulator->clocks[index].active = 0;
        expired = markExpiredCountdowns(simulator, time);
        if (expired == 0) break;
        if (++round > MAX_EVENT_ITERATIONS) {
            fail("The countdown clocks keep expiring at %g", time);
            return -1;
        }
        dueClocks += expired;
        trace("t=%g: countdown clocks expire immediately", time);
    }

    if (nextEventTimeDefined) {
        if (nextEventTime > time + tolerance) {
            trace("t=%g: next time event at %g", time, nextEventTime);
            simulator->nextEventTimeDefined = 1;
            simulator->nextEventTime = nextEventTime;
        } else {
            trace("t=%g: ignoring next event time %g, which is not in the future", time, nextEventTime);
        }
    }

    updateClockSchedules(simulator, time);

    if (!simulator->terminated) {
        if (fmu->enterStepMode(simulator->instance) > fmi3Warning) {
            fail("Cannot enter step mode at %g", time);
            return -1;
        }
        simulator->inEventMode = 0;
    }

    *handled = dueClocks > 0 || activeOutputClocks > 0 || timeEvent || stepEvent;
    if (*handled) simulator->nEvents++;
    return 0;
}

/*
 * Simulation loop
 */

/* The next communication point is the next point of the regular grid of
   communication steps, unless the FMU can handle a variable step size, in
   which case the step is cut at clock activations, time events, input file
   rows and output samples falling into it */
static double nextCommunicationPoint(const Simulator* simulator, double time)
{
    const double tolerance = simulator->tolerance;
    double steps = floor((time - simulator->startTime) / simulator->stepSize + 1e-6) + 1.0;
    double next = simulator->startTime + steps * simulator->stepSize;
    size_t index;

    if (next <= time + tolerance) next = simulator->startTime + (steps + 1.0) * simulator->stepSize;

    if (simulator->fmu->canHandleVariableCommunicationStepSize) {
        double candidates[3];
        size_t nCandidates = 0;

        if (simulator->input.nextRow < simulator->input.nRows)
            candidates[nCandidates++] = simulator->input.times[simulator->input.nextRow];
        if (simulator->nextEventTimeDefined)
            candidates[nCandidates++] = simulator->nextEventTime;
        candidates[nCandidates++] = simulator->startTime + (double)simulator->sampleIndex * simulator->outputInterval;

        for (index = 0; index < nCandidates; index++)
            if (candidates[index] > time + tolerance && candidates[index] < next) next = candidates[index];

        if (simulator->eventModeUsed) {
            for (index = 0; index < simulator->nClocks; index++) {
                const Clock* clock = &simulator->clocks[index];
                double activation;
                if ((!clock->periodic && !clock->countdown) || !clock->scheduled) continue;
                activation = nextClockActivation(clock);
                /* Countdowns may be shorter than the tolerance */
                if ((clock->countdown ? activation > time : activation > time + tolerance) &&
                    activation < next) next = activation;
            }
        }

        if (next > simulator->stopTime && simulator->stopTime > time + tolerance) next = simulator->stopTime;
    }
    return next;
}

/* Write a string as a double quoted CSV cell, doubling embedded quotes */
static void writeQuoted(FILE* file, const char* text)
{
    fputc('"', file);
    for (; *text; text++) {
        if (*text == '"') fputc('"', file);
        fputc(*text, file);
    }
    fputc('"', file);
}

/* Write a header cell, quoted only where the name would otherwise not be
   read back as a single cell */
static void writeName(FILE* file, const char* name)
{
    fputc(',', file);
    if (strpbrk(name, ",\"\r\n") || isBlank((unsigned char)name[0]) ||
        (*name && isBlank((unsigned char)name[strlen(name) - 1])))
        writeQuoted(file, name);
    else
        fputs(name, file);
}

static void writeHeader(const Simulator* simulator, FILE* file)
{
    size_t index;
    fputs("time", file);
    for (index = 0; index < simulator->nColumns; index++)
        writeName(file, simulator->columns[index].label);
    for (index = 0; index < simulator->nClocks; index++)
        writeName(file, simulator->clocks[index].variable->name);
    fputc('\n', file);
}

static void writeValue(FILE* file, const Port* port, size_t element)
{
    fputc(',', file);
    if (!port->value.valid || element >= port->value.nValues) return;
    switch (port->variable->type) {
        case FMU_TYPE_STRING:
            writeQuoted(file, port->value.octets[element].data ? (const char*)port->value.octets[element].data : "");
            break;
        case FMU_TYPE_BINARY: {
            const Octets* octets = &port->value.octets[element];
            size_t index;
            if (octets->size == 0) {
                fputs("\"\"", file);
                break;
            }
            for (index = 0; index < octets->size; index++) fprintf(file, "%02X", octets->data[index]);
            break;
        }
        default:
            fprintf(file, "%.10g", port->value.numbers[element]);
            break;
    }
}

static void writeSample(const Simulator* simulator, FILE* file, double time)
{
    size_t index;
    fprintf(file, "%.10g", time);
    for (index = 0; index < simulator->nColumns; index++) {
        const RecordColumn* column = &simulator->columns[index];
        writeValue(file, &simulator->outputs[column->port], column->element);
    }
    for (index = 0; index < simulator->nClocks; index++)
        fprintf(file, ",%d", simulator->clocks[index].recorded ? 1 : 0);
    fputc('\n', file);
}

static void recordSample(Simulator* simulator, FILE* output, double time, int force)
{
    const double tolerance = simulator->tolerance;
    double nextSample = simulator->startTime + (double)simulator->sampleIndex * simulator->outputInterval;

    if (output && (force || time >= nextSample - tolerance)) writeSample(simulator, output, time);
    while (simulator->startTime + (double)simulator->sampleIndex * simulator->outputInterval <= time + tolerance)
        simulator->sampleIndex++;
}

static void clearClockActivity(Simulator* simulator)
{
    size_t index;
    for (index = 0; index < simulator->nClocks; index++) {
        simulator->clocks[index].active = 0;
        simulator->clocks[index].recorded = 0;
    }
}

static int runLoop(Simulator* simulator, FILE* output, double* endTime)
{
    const Fmu* fmu = simulator->fmu;
    const double tolerance = simulator->tolerance;
    double time = simulator->startTime;
    unsigned long stalls = 0;

    if (output) writeHeader(simulator, output);

    for (;;) {
        fmi3Boolean eventHandlingNeeded = fmi3False, terminate = fmi3False, earlyReturn = fmi3False;
        fmi3Float64 lastSuccessfulTime = time;
        double next, reached;
        int handled = 0;
        size_t index;

        trace("t=%g", time);
        if (advanceInputs(simulator, time) != 0) return -1;
        if (setInputs(simulator, SELECT_UNCLOCKED, time) != 0) return -1;

        if (simulator->eventModeUsed) {
            if (handleEvents(simulator, time, &handled) != 0) return -1;
        } else {
            for (index = 0; index < simulator->nClocks; index++) simulator->clocks[index].triggerPending = 0;
        }

        if (readOutputs(simulator, SELECT_UNCLOCKED, time) != 0) return -1;
        recordSample(simulator, output, time, handled || simulator->terminated);
        clearClockActivity(simulator);

        if (simulator->terminated || time >= simulator->stopTime - tolerance) break;

        next = nextCommunicationPoint(simulator, time);
        if (fmu->doStep(simulator->instance, time, next - time, fmi3True,
                        &eventHandlingNeeded, &terminate, &earlyReturn,
                        &lastSuccessfulTime) > fmi3Warning) {
            fail("The FMU failed to step from %g by %g", time, next - time);
            return -1;
        }

        reached = next;
        if (earlyReturn) {
            if (!simulator->earlyReturnAllowed)
                warn("The FMU returned early at %g although early return is not allowed", lastSuccessfulTime);
            if (lastSuccessfulTime < time - tolerance || lastSuccessfulTime > next + tolerance) {
                fail("The FMU returned early at %g, which is outside of the step from %g to %g",
                     lastSuccessfulTime, time, next);
                return -1;
            }
            reached = lastSuccessfulTime;
            simulator->nEarlyReturns++;
            trace("t=%g: early return from the step to %g", reached, next);
        }

        if (terminate) {
            printf("The FMU requested termination at %g s\n", reached);
            simulator->terminated = 1;
            time = reached;
            if (readOutputs(simulator, SELECT_UNCLOCKED, time) != 0) return -1;
            recordSample(simulator, output, time, 1);
            break;
        }

        if (eventHandlingNeeded && simulator->eventModeUsed) {
            trace("t=%g: the FMU requests event handling", reached);
            simulator->eventPending = 1;
        }

        /* An early return may not make any progress, which is fine as long as
           the FMU eventually does */
        if (reached <= time) {
            if (++stalls > MAX_EVENT_ITERATIONS) {
                fail("The FMU does not make any progress at %g", time);
                return -1;
            }
            reached = time;
        } else {
            stalls = 0;
        }
        time = reached;
    }

    *endTime = time;
    return 0;
}

/*
 * Setup and teardown
 */

static int instantiateAndInitialize(Simulator* simulator)
{
    const Fmu* fmu = simulator->fmu;
    const char* name = fmu->modelIdentifier ? fmu->modelIdentifier : "instance";

    simulator->instance = fmu->instantiateCoSimulation(
        name, fmu->instantiationToken, fmu->resourcePath,
        fmi3False, simulator->options->fmuLogging ? fmi3True : fmi3False,
        simulator->eventModeUsed ? fmi3True : fmi3False,
        simulator->earlyReturnAllowed ? fmi3True : fmi3False,
        NULL, 0,
        (fmi3InstanceEnvironment)name, logMessageCallback, NULL);
    if (!simulator->instance) {
        fail("Cannot instantiate %s", name);
        return -1;
    }
    trace("Instantiated %s (%s)", name, fmu->modelName ? fmu->modelName : "?");

    if (fmu->enterInitializationMode(simulator->instance, fmi3False, 0.0,
                                     simulator->startTime, fmi3True,
                                     simulator->stopTime) > fmi3Warning) {
        fail("Cannot enter initialization mode");
        return -1;
    }
    simulator->initialized = 1;

    /* The values of the input file at the start time are the initial values
       of the inputs, including the clocked ones */
    if (advanceInputs(simulator, simulator->startTime) != 0) return -1;
    if (setInputs(simulator, SELECT_ALL, simulator->startTime) != 0) return -1;
    if (readOutputs(simulator, SELECT_ALL, simulator->startTime) != 0) return -1;

    /* The intervals and shifts of the periodic clocks and the first countdown,
       relative to the start time, must be queried in initialization mode */
    if (simulator->eventModeUsed) {
        initializeClockSchedules(simulator);
        if (queryCountdownClocks(simulator, simulator->startTime) != 0) return -1;
    }

    if (fmu->exitInitializationMode(simulator->instance) > fmi3Warning) {
        fail("Cannot exit initialization mode");
        return -1;
    }

    /* An FMU using event mode is in event mode after the initialization, which
       is used for the events of the start time */
    simulator->inEventMode = simulator->eventModeUsed;
    trace("Initialized %s", name);
    return 0;
}

static void simulatorRelease(Simulator* simulator)
{
    size_t index;

    if (simulator->instance) {
        if (simulator->initialized && simulator->fmu->terminate)
            simulator->fmu->terminate(simulator->instance);
        simulator->fmu->freeInstance(simulator->instance);
        simulator->instance = NULL;
    }
    for (index = 0; index < simulator->nOutputs; index++) portValueClear(&simulator->outputs[index].value);
    for (index = 0; index < simulator->nInputs; index++) portValueClear(&simulator->inputs[index].value);
    free(simulator->outputs);
    free(simulator->inputs);
    for (index = 0; index < simulator->nColumns; index++) free(simulator->columns[index].label);
    free(simulator->columns);
    free(simulator->clocks);
    free(simulator->input.columns);
    free(simulator->input.times);
    free(simulator->input.values);
    if (simulator->input.octets) {
        for (index = 0; index < simulator->input.nRows * simulator->input.nColumns; index++)
            octetsClear(&simulator->input.octets[index]);
        free(simulator->input.octets);
    }
    if (simulator->fmu) fmuUnload(simulator->fmu);
    scratchRelease();
}

static const char* modeDescription(const Simulator* simulator)
{
    if (!simulator->eventModeUsed)
        return simulator->earlyReturnAllowed ? "basic co-simulation with early return"
                                             : "basic co-simulation";
    return simulator->earlyReturnAllowed ? "event mode co-simulation with early return"
                                         : "event mode co-simulation without early return";
}

int simulatorRun(const SimulatorOptions* options)
{
    Simulator simulator;
    char error[1024];
    char* workDirectory = NULL;
    int ownsWorkDirectory = 0;
    FILE* output = NULL;
    double endTime = 0.0;
    size_t index;
    int status = -1;

    memset(&simulator, 0, sizeof(simulator));
    simulator.options = options;
    gVerbose = options->verbose;

    if (options->extractDirectory) {
        workDirectory = utilStrdup(options->extractDirectory);
        if (!workDirectory || utilMakeDirs(workDirectory) != 0) {
            fail("Cannot create the working directory %s", options->extractDirectory);
            free(workDirectory);
            return -1;
        }
    } else {
        if (utilMakeTempDir("fmi3sim", &workDirectory) != 0) {
            fail("Cannot create a temporary working directory");
            return -1;
        }
        ownsWorkDirectory = !options->keepExtracted;
    }
    /* The work directory is reported to the user, who has to be able to find
       it again with the tools of the platform */
    utilNativeSeparators(workDirectory);
    trace("Unpacking below %s", workDirectory);

    simulator.fmu = fmuLoad(options->fmuPath, workDirectory, error, sizeof(error));
    if (!simulator.fmu) {
        fail("Cannot load %s: %s", options->fmuPath, error);
        goto cleanup;
    }
    printf("FMU: %s\n", simulator.fmu->modelName ? simulator.fmu->modelName : options->fmuPath);

    switch (options->mode) {
        case SIMULATOR_MODE_DEFAULT:
            simulator.eventModeUsed = simulator.fmu->hasEventMode;
            break;
        case SIMULATOR_MODE_BASIC:
            simulator.eventModeUsed = 0;
            break;
        case SIMULATOR_MODE_EVENT:
            if (!simulator.fmu->hasEventMode) {
                fail("The FMU does not support event mode co-simulation");
                goto cleanup;
            }
            simulator.eventModeUsed = 1;
            break;
    }
    if (simulator.eventModeUsed && (!simulator.fmu->enterEventMode || !simulator.fmu->enterStepMode)) {
        fail("The FMU declares an event mode but does not export fmi3EnterEventMode and fmi3EnterStepMode");
        goto cleanup;
    }
    simulator.earlyReturnAllowed = options->earlyReturn;

    if (buildModel(&simulator) != 0) {
        fail("Out of memory while building the simulation model");
        goto cleanup;
    }
    if (!simulator.eventModeUsed && simulator.nClocks > 0)
        warn("Clocks are not activated in basic co-simulation");

    determineExperiment(&simulator);

    if (options->inputPath && readInputFile(&simulator, options->inputPath) != 0) goto cleanup;
    if (!simulator.fmu->canHandleVariableCommunicationStepSize) {
        for (index = 0; index < simulator.input.nRows; index++) {
            double steps = (simulator.input.times[index] - simulator.startTime) / simulator.stepSize;
            if (fabs(steps - floor(steps + 0.5)) > 1e-6) {
                warn("The FMU cannot handle a variable communication step size, so input file rows "
                     "between communication points are applied at the next communication point");
                break;
            }
        }
    }

    printf("Mode: %s\n", modeDescription(&simulator));
    printf("Inputs: %u, outputs: %u, clocks: %u\n",
           (unsigned)simulator.nInputs, (unsigned)simulator.nOutputs, (unsigned)simulator.nClocks);
    printf("Simulating from %g s to %g s with a step size of %g s\n",
           simulator.startTime, simulator.stopTime, simulator.stepSize);

    if (instantiateAndInitialize(&simulator) != 0) goto cleanup;

    if (options->outputPath) {
        output = fopen(options->outputPath, "w");
        if (!output) {
            fail("Cannot write the result file %s", options->outputPath);
            goto cleanup;
        }
    }

    status = runLoop(&simulator, output, &endTime);

    if (output) {
        fclose(output);
        output = NULL;
        if (status == 0)
            printf("Recorded %u output values and %u clocks to %s\n",
                   (unsigned)simulator.nColumns, (unsigned)simulator.nClocks, options->outputPath);
    }
    if (status == 0) {
        if (simulator.eventModeUsed || simulator.nEarlyReturns > 0)
            printf("Events: %lu, early returns: %lu\n", simulator.nEvents, simulator.nEarlyReturns);
        printf("Simulation finished at %g s\n", endTime);
    }

cleanup:
    if (output) fclose(output);
    simulatorRelease(&simulator);
    if (workDirectory) {
        if (ownsWorkDirectory) utilRemoveTree(workDirectory);
        else if (options->keepExtracted) printf("Unpacked files are kept below %s\n", workDirectory);
        free(workDirectory);
    }
    return status;
}
