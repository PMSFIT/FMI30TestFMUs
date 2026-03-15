/*
 * PMSF FMU Framework for FMI 3.0 Co-Simulation FMUs
 *
 * (C) 2016 -- 2026 PMSF IT Consulting Pierre R. Mai
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "ClockedPartitionVariableTest.h"
#include "CommonUtil.h"

/* Private File-based Logging just for Debugging */
#ifdef PRIVATE_LOG_PATH
static FILE* private_log_file = NULL;
#endif

void fmi_verbose_log_global(const char* format, ...)
{
#ifdef VERBOSE_FMI_LOGGING
#ifdef PRIVATE_LOG_PATH
    va_list ap;
    va_start(ap, format);
    if (private_log_file == NULL)
        private_log_file = fopen(PRIVATE_LOG_PATH,"a");
    if (private_log_file != NULL) {
        fprintf(private_log_file,"ClockedPartitionVariableTest::Global: ");
        vfprintf(private_log_file, format, ap);
        fputc('\n',private_log_file);
        fflush(private_log_file);
    }
#endif
#endif
}

void internal_log(ClockedPartitionVariableTest component,const char* category, const char* format, va_list arg)
{
#if defined(PRIVATE_LOG_PATH) || defined(PUBLIC_LOGGING)
    char buffer[1024];
#ifdef _WIN32
    vsnprintf_s(buffer, 1024, _TRUNCATE, format, arg);
#else
    vsnprintf(buffer, 1024, format, arg);
    buffer[1023]='\0';
#endif
#ifdef PRIVATE_LOG_PATH
    if (private_log_file == NULL)
        private_log_file = fopen(PRIVATE_LOG_PATH,"a");
    if (private_log_file != NULL) {
        fprintf(private_log_file,"ClockedPartitionVariableTest::%s<%p>: %s\n",component->instanceName,component,buffer);
        fflush(private_log_file);
    }
#endif
#ifdef PUBLIC_LOGGING
    if (component->loggingOn) {
        size_t i;
        int active = component->nCategories == 0;
        for (i=0;i<component->nCategories;i++) {
            if (0==strcmp(category,component->loggingCategories[i])) {
                active = 1;
                break;
            }
        }
        if (active)
            component->functions.logMessage(component->functions.instanceEnvironment,fmi3OK,category,buffer);
    }
#endif
#endif
}

void fmi_verbose_log(ClockedPartitionVariableTest component,const char* format, ...)
{
#if defined(VERBOSE_FMI_LOGGING) && (defined(PRIVATE_LOG_PATH) || defined(PUBLIC_LOGGING))
    va_list ap;
    va_start(ap, format);
    internal_log(component,"FMI",format,ap);
    va_end(ap);
#endif
}

/* Normal Logging */
void normal_log(ClockedPartitionVariableTest component, const char* category, const char* format, ...) {
#if defined(PRIVATE_LOG_PATH) || defined(PUBLIC_LOGGING)
    va_list ap;
    va_start(ap, format);
    internal_log(component,category,format,ap);
    va_end(ap);
#endif
}

/* Mandatory Error Logging */
void error_log(ClockedPartitionVariableTest component, const char* format, ...) {
    va_list ap;
    va_start(ap, format);
    char buffer[1024];
#ifdef _WIN32
    vsnprintf_s(buffer, 1024, _TRUNCATE, format, ap);
#else
    vsnprintf(buffer, 1024, format, ap);
    buffer[1023]='\0';
#endif
    if (component->loggingOn && component->functions.logMessage) {
        size_t i;
        int active = component->nCategories == 0;
        for (i=0;i<component->nCategories;i++) {
            if (0==strcmp("FMI",component->loggingCategories[i])) {
                active = 1;
                break;
            }
        }
        if (active)
            component->functions.logMessage(component->functions.instanceEnvironment,fmi3Error,"FMI",buffer);
    }
    va_end(ap);
}

void warning_log(ClockedPartitionVariableTest component, const char* format, ...) {
    va_list ap;
    va_start(ap, format);
    char buffer[1024];
#ifdef _WIN32
    vsnprintf_s(buffer, 1024, _TRUNCATE, format, ap);
#else
    vsnprintf(buffer, 1024, format, ap);
    buffer[1023]='\0';
#endif
    if (component->loggingOn && component->functions.logMessage) {
        size_t i;
        int active = component->nCategories == 0;
        for (i=0;i<component->nCategories;i++) {
            if (0==strcmp("FMI",component->loggingCategories[i])) {
                active = 1;
                break;
            }
        }
        if (active)
            component->functions.logMessage(component->functions.instanceEnvironment,fmi3Warning,"FMI",buffer);
    }
    va_end(ap);
}


/*
 * Actual Core Content
 */

fmi3Status doInit(ClockedPartitionVariableTest component)
{
    int i;

    DEBUGBREAK();

    /* Reals */
    for (i = 0; i<FMI_FLOAT64_VARS; i++) {
        switch (i) {
            case FMI_FLOAT64_TIME_IDX:
                component->float64_vars[i] = 0.0;
                break;
            case FMI_FLOAT64_FLOAT64INPUT_IDX:
                component->float64_vars[i] = 1;
                break;
            case FMI_FLOAT64_FLOAT64OUTPUT_IDX:
                component->float64_vars[i] = 4;
                break;
            case FMI_FLOAT64_FLOAT64CONSTANT_IDX:
                component->float64_vars[i] = 5;
                break;
            case FMI_FLOAT64_FLOAT64PARAMETER_IDX:
                component->float64_vars[i] = 4;
                break;
            case FMI_FLOAT64_FLOAT64CALCULATEDPARAMETER_IDX:
                component->float64_vars[i] = 20;
                break;
            case FMI_FLOAT64_PARTITION1INPUT_IDX:
                component->float64_vars[i] = 1.0;
                break;
            case FMI_FLOAT64_PARTITION1OUTPUT_IDX:
                component->float64_vars[i] = 2.0;
                break;
            case FMI_FLOAT64_PARTITION2INPUT_IDX:
                component->float64_vars[i] = 2.0;
                break;
            case FMI_FLOAT64_PARTITION2OUTPUT_IDX:
                component->float64_vars[i] = 6.0;
                break;
        }
    }
    for (i = 0; i < FMI_CLOCK_VARS; i++) {
        component->clock_vars[i] = fmi3False;
        if (i==FMI_CLOCK_PARTITION1_IDX) {
            component->clock_intervals[i] = FMI_CLOCK_PARTITION1_INTERVAL;
            component->clock_shifts[i] = FMI_CLOCK_PARTITION1_SHIFT;
        } else if (i==FMI_CLOCK_PARTITION2_IDX) {
            component->clock_intervals[i] = FMI_CLOCK_PARTITION2_INTERVAL;
            component->clock_shifts[i] = FMI_CLOCK_PARTITION2_SHIFT;
        } else {
            component->clock_intervals[i] = 0.0;
            component->clock_shifts[i] = 0.0;
        }
    }

    return fmi3OK;
}

fmi3Status doInitCalc(ClockedPartitionVariableTest component)
{
    DEBUGBREAK();

    component->float64_vars[FMI_FLOAT64_FLOAT64CALCULATEDPARAMETER_IDX] =
        component->float64_vars[FMI_FLOAT64_FLOAT64PARAMETER_IDX] * component->float64_vars[FMI_FLOAT64_FLOAT64CONSTANT_IDX];

    return fmi3OK;
}

fmi3Status doEnterInitializationMode(ClockedPartitionVariableTest component, fmi3Boolean toleranceDefined, fmi3Float64 tolerance, fmi3Float64 startTime, fmi3Boolean stopTimeDefined, fmi3Float64 stopTime)
{
    component->last_time = startTime;
    component->float64_vars[FMI_FLOAT64_TIME_IDX] = component->last_time;
    component->init_mode = fmi3True;
    doInitCalc(component);
    return fmi3OK;
}

fmi3Status doExitInitializationMode(ClockedPartitionVariableTest component)
{
    component->init_mode = fmi3False;
    component->event_mode = component->eventModeUsed;
    return fmi3OK;
}

fmi3Status doCalc(ClockedPartitionVariableTest component, fmi3Float64 currentCommunicationPoint, fmi3Float64 communicationStepSize, fmi3Boolean noSetFMUStatePriorToCurrentPoint, fmi3Boolean* eventHandlingNeeded, fmi3Boolean* terminateSimulation, fmi3Boolean* earlyReturn, fmi3Float64* lastSuccessfulTime)
{
    DEBUGBREAK();

    doInitCalc(component);

    component->float64_vars[FMI_FLOAT64_FLOAT64OUTPUT_IDX] =
        component->float64_vars[FMI_FLOAT64_FLOAT64PARAMETER_IDX] * component->float64_vars[FMI_FLOAT64_FLOAT64INPUT_IDX];
    component->last_time=currentCommunicationPoint+communicationStepSize;
    component->float64_vars[FMI_FLOAT64_TIME_IDX] = component->last_time;
    *lastSuccessfulTime = component->last_time;
    *eventHandlingNeeded = fmi3False;
    *earlyReturn = fmi3False;
    *terminateSimulation = fmi3False;
    return fmi3OK;
}

fmi3Status doActivatePartition1(ClockedPartitionVariableTest component)
{
    DEBUGBREAK();

    return fmi3OK;
}

fmi3Status doCalcPartition1(ClockedPartitionVariableTest component)
{
    DEBUGBREAK();

    component->float64_vars[FMI_FLOAT64_PARTITION1OUTPUT_IDX] =
        2.0 * component->float64_vars[FMI_FLOAT64_PARTITION1INPUT_IDX];
    return fmi3OK;
}

fmi3Status doUpdatePartition1(ClockedPartitionVariableTest component)
{
    DEBUGBREAK();

    return fmi3OK;
}

fmi3Status doDeactivatePartition1(ClockedPartitionVariableTest component)
{
    DEBUGBREAK();

    return fmi3OK;
}

fmi3Status doActivatePartition2(ClockedPartitionVariableTest component)
{
    DEBUGBREAK();

    return fmi3OK;
}

fmi3Status doCalcPartition2(ClockedPartitionVariableTest component)
{
    DEBUGBREAK();

    component->float64_vars[FMI_FLOAT64_PARTITION2OUTPUT_IDX] =
        3.0 * component->float64_vars[FMI_FLOAT64_PARTITION2INPUT_IDX];
    return fmi3OK;
}

fmi3Status doUpdatePartition2(ClockedPartitionVariableTest component)
{
    DEBUGBREAK();

    return fmi3OK;
}

fmi3Status doDeactivatePartition2(ClockedPartitionVariableTest component)
{
    DEBUGBREAK();

    return fmi3OK;
}

fmi3Status doTerm(ClockedPartitionVariableTest component)
{
    DEBUGBREAK();
    return fmi3OK;
}

void doFree(ClockedPartitionVariableTest component)
{
    DEBUGBREAK();
}

/*
 * FMI 3.0 Co-Simulation Interface API
 */

FMI3_Export const char* fmi3GetVersion()
{
    return fmi3Version;
}

FMI3_Export fmi3Status fmi3SetDebugLogging(fmi3Instance instance, fmi3Boolean loggingOn, size_t nCategories, const fmi3String categories[])
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    fmi_verbose_log(myc,"fmi3SetDebugLogging(%s)", loggingOn ? "true" : "false");
    myc->loggingOn = loggingOn ? 1 : 0;

    for (;myc->loggingCategories!=NULL && myc->nCategories>0;) free(myc->loggingCategories[--(myc->nCategories)]);
    free(myc->loggingCategories);
    myc->loggingCategories = NULL;
    myc->nCategories = 0;

    if (categories && (nCategories > 0)) {
        myc->loggingCategories = calloc(nCategories,sizeof(char*));
        if (myc->loggingCategories != NULL) {
            size_t i;
            myc->nCategories = nCategories;
            for (i=0;i<nCategories;i++) myc->loggingCategories[i]=safe_strdup(categories[i],strdup(""));
        }
    } else {
        myc->loggingCategories = calloc(1,sizeof(char*));
        if (myc->loggingCategories != NULL) {
            myc->nCategories = 1;
            myc->loggingCategories[0] = strdup("FMI");
        }
    }

    return fmi3OK;
}

/*
 * Functions for Co-Simulation
 */
FMI3_Export fmi3Instance fmi3InstantiateCoSimulation(
    fmi3String                     instanceName,
    fmi3String                     instantiationToken,
    fmi3String                     resourcePath,
    fmi3Boolean                    visible,
    fmi3Boolean                    loggingOn,
    fmi3Boolean                    eventModeUsed,
    fmi3Boolean                    earlyReturnAllowed,
    const fmi3ValueReference       requiredIntermediateVariables[],
    size_t                         nRequiredIntermediateVariables,
    fmi3InstanceEnvironment        instanceEnvironment,
    fmi3LogMessageCallback         logMessage,
    fmi3IntermediateUpdateCallback intermediateUpdate)
{
    ClockedPartitionVariableTest myc = NULL;

#ifdef FMU_TOKEN
    if (instantiationToken!=NULL && 0!=strcmp(instantiationToken,FMU_TOKEN)) {
        fmi_verbose_log_global("fmi3InstantiateCoSimulation(\"%s\",\"%s\",\"%s\",%d,%d,%d,%d,...) = NULL (GUID mismatch, expected %s)",
            instanceName, instantiationToken,
            (resourcePath != NULL) ? resourcePath : "<NULL>",
            visible, loggingOn, eventModeUsed, earlyReturnAllowed,
            FMU_TOKEN);
        return NULL;
    }
#endif

    myc = calloc(1,sizeof(struct ClockedPartitionVariableTest));

    if (myc == NULL) {
        fmi_verbose_log_global("fmi3InstantiateCoSimulation(\"%s\",\"%s\",\"%s\",%d,%d,%d,%d,...) = NULL (alloc failure)",
            instanceName, instantiationToken,
            (resourcePath != NULL) ? resourcePath : "<NULL>",
            visible, loggingOn, eventModeUsed, earlyReturnAllowed);
        return NULL;
    }

    myc->instanceName=safe_strdup(instanceName,strdup(FMU_MODEL_NAME));
    myc->instantiationToken=safe_strdup(instantiationToken,strdup(FMU_TOKEN));
    myc->resourcePath=safe_strdup(resourcePath,NULL);
    myc->visible=visible;
    myc->loggingOn=loggingOn;
    myc->eventModeUsed=eventModeUsed;
    myc->earlyReturnAllowed=earlyReturnAllowed;
    myc->functions.logMessage=logMessage;
    myc->functions.intermediateUpdate=intermediateUpdate;
    myc->functions.instanceEnvironment=instanceEnvironment;

    myc->last_time=0.0;

    myc->loggingCategories = calloc(1,sizeof(char*));
    if (myc->loggingCategories != NULL) {
        myc->nCategories = 1;
        myc->loggingCategories[0] = strdup("FMI");
    }

    if (doInit(myc) != fmi3OK) {
        fmi_verbose_log_global("fmi3InstantiateCoSimulation(\"%s\",\"%s\",\"%s\",%d,%d,%d,%d,...) = NULL (doInit failure)",
            instanceName, instantiationToken,
            (resourcePath != NULL) ? resourcePath : "<NULL>",
            visible, loggingOn, eventModeUsed, earlyReturnAllowed);
        free(myc->resourcePath);
        free(myc->instantiationToken);
        free(myc->instanceName);
        for (;myc->loggingCategories!=NULL && myc->nCategories>0;) free(myc->loggingCategories[--(myc->nCategories)]);
        free(myc->loggingCategories);
        free(myc);
        return NULL;
    }
    fmi_verbose_log_global("fmi3InstantiateCoSimulation(\"%s\",\"%s\",\"%s\",%d,%d,%d,%d,...) = %p",
        instanceName, instantiationToken,
        (resourcePath != NULL) ? resourcePath : "<NULL>",
        visible, loggingOn, eventModeUsed, earlyReturnAllowed,
        myc);

    return (fmi3Instance)myc;
}

FMI3_Export fmi3Status fmi3EnterInitializationMode(fmi3Instance instance,
    fmi3Boolean toleranceDefined,
    fmi3Float64 tolerance,
    fmi3Float64 startTime,
    fmi3Boolean stopTimeDefined,
    fmi3Float64 stopTime)
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    fmi_verbose_log(myc,"fmi3EnterInitializationMode(%d,%g,%g,%d,%g)", toleranceDefined, tolerance, startTime, stopTimeDefined, stopTime);
    return doEnterInitializationMode(myc,toleranceDefined, tolerance, startTime, stopTimeDefined, stopTime);
}

FMI3_Export fmi3Status fmi3ExitInitializationMode(fmi3Instance instance)
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    fmi_verbose_log(myc,"fmi3ExitInitializationMode()");
    return doExitInitializationMode(myc);
}

FMI3_Export fmi3Status fmi3DoStep(fmi3Instance instance,
                                  fmi3Float64 currentCommunicationPoint,
                                  fmi3Float64 communicationStepSize,
                                  fmi3Boolean noSetFMUStatePriorToCurrentPoint,
                                  fmi3Boolean* eventHandlingNeeded,
                                  fmi3Boolean* terminateSimulation,
                                  fmi3Boolean* earlyReturn,
                                  fmi3Float64* lastSuccessfulTime)
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    fmi_verbose_log(myc,"fmi3DoStep(%g,%g,%d,%p,%p,%p,%p)", currentCommunicationPoint, communicationStepSize, noSetFMUStatePriorToCurrentPoint, eventHandlingNeeded, terminateSimulation, earlyReturn, lastSuccessfulTime);
    return doCalc(myc,currentCommunicationPoint, communicationStepSize, noSetFMUStatePriorToCurrentPoint, eventHandlingNeeded, terminateSimulation, earlyReturn, lastSuccessfulTime);
}

FMI3_Export fmi3Status fmi3Terminate(fmi3Instance instance)
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    fmi_verbose_log(myc,"fmi3Terminate()");
    return doTerm(myc);
}

FMI3_Export fmi3Status fmi3Reset(fmi3Instance instance)
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    fmi_verbose_log(myc,"fmi3Reset()");
    doFree(myc);
    return doInit(myc);
}

FMI3_Export void fmi3FreeInstance(fmi3Instance instance)
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    fmi_verbose_log(myc,"fmi3FreeInstance()");
    doFree(myc);

    free(myc->resourcePath);
    free(myc->instantiationToken);
    free(myc->instanceName);
    for (;myc->loggingCategories!=NULL && myc->nCategories>0;) free(myc->loggingCategories[--(myc->nCategories)]);
    free(myc->loggingCategories);
    free(myc);
}

/*
 * Data Exchange Functions
 */

#define check_scalar_sizes() \
    do { \
        if (nValues != nValueReferences) { \
            error_log(instance,"nValues %zu is not equal to nValueReferences %zu for scalar variable acccess!",nValues,nValueReferences); \
            return fmi3Error; \
        } \
    } while(0)

#define checked_vr_idx(idx,i,type) \
    fmi3ValueReference idx; \
    do { \
        idx = valueReferences[i] - FMI_##type##_BASE_VR; \
        if (valueReferences[i]<FMI_##type##_BASE_VR || idx>=FMI_##type##_VARS) { \
            error_log(instance,"Invalid value reference %zu for type %s: Must be between %zu and %zu.",valueReferences[i],#type,FMI_##type##_BASE_VR,FMI_##type##_BASE_VR + FMI_##type##_VARS - 1); \
            return fmi3Error; \
        } \
    } while(0)

FMI3_Export fmi3Status fmi3GetFloat64(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, fmi3Float64 values[], size_t nValues)
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    size_t i;
    fmi_verbose_log(myc,"fmi3GetFloat64(...)");
    check_scalar_sizes();
    for (i = 0; i<nValueReferences; i++) {        
        checked_vr_idx(idx,i,FLOAT64);
        if (valueReferences[i] == FMI_FLOAT64_TIME_IDX) {
            fmi_verbose_log(myc,"Accessed value for Time is %g.", myc->float64_vars[FMI_FLOAT64_TIME_IDX]);
        } else if (valueReferences[i] == FMI_FLOAT64_FLOAT64INPUT_IDX) {
            fmi_verbose_log(myc,"Accessed value for Float64Input is %g.", myc->float64_vars[FMI_FLOAT64_FLOAT64INPUT_IDX]);
        } else if (valueReferences[i] == FMI_FLOAT64_FLOAT64OUTPUT_IDX) {
            fmi_verbose_log(myc,"Accessed value for Float64Output is %g.", myc->float64_vars[FMI_FLOAT64_FLOAT64OUTPUT_IDX]);
        } else if (valueReferences[i] == FMI_FLOAT64_FLOAT64CONSTANT_IDX) {
            fmi_verbose_log(myc,"Accessed value for Float64Constant is %g.", myc->float64_vars[FMI_FLOAT64_FLOAT64CONSTANT_IDX]);
        } else if (valueReferences[i] == FMI_FLOAT64_FLOAT64PARAMETER_IDX) {
            fmi_verbose_log(myc,"Accessed value for Float64Parameter is %g.", myc->float64_vars[FMI_FLOAT64_FLOAT64PARAMETER_IDX]);
        } else if (valueReferences[i] == FMI_FLOAT64_FLOAT64CALCULATEDPARAMETER_IDX) {
            fmi_verbose_log(myc,"Accessed value for Float64CalculatedParameter is %g.", myc->float64_vars[FMI_FLOAT64_FLOAT64CALCULATEDPARAMETER_IDX]);
        } else if (valueReferences[i] == FMI_FLOAT64_PARTITION1INPUT_IDX) {
            if (!myc->clock_vars[FMI_CLOCK_PARTITION1_IDX] && !myc->init_mode) {
                warning_log(instance,"Allowing illegal variable access to clocked variable Partition1Input without active Partition1Clock.");
            }
            fmi_verbose_log(myc,"Accessed value for Partition1Input is %g.", myc->float64_vars[FMI_FLOAT64_PARTITION1INPUT_IDX]);
        } else if (valueReferences[i] == FMI_FLOAT64_PARTITION1OUTPUT_IDX) {
            if (!myc->clock_vars[FMI_CLOCK_PARTITION1_IDX] && !myc->init_mode) {
                warning_log(instance,"Allowing illegal variable access to clocked variable Partition1Output without active Partition1Clock.");
            }
            fmi_verbose_log(myc,"Calculating value for Partition1Output due to access.");
            doCalcPartition1(myc);
            fmi_verbose_log(myc,"Accessed value for Partition1Output is %g.", myc->float64_vars[FMI_FLOAT64_PARTITION1OUTPUT_IDX]);
        } else if (valueReferences[i] == FMI_FLOAT64_PARTITION2INPUT_IDX) {
            if (!myc->clock_vars[FMI_CLOCK_PARTITION2_IDX] && !myc->init_mode) {
                warning_log(instance,"Allowing illegal variable access to clocked variable Partition2Input without active Partition2Clock.");
            }
            fmi_verbose_log(myc,"Accessed value for Partition2Input is %g.", myc->float64_vars[FMI_FLOAT64_PARTITION2INPUT_IDX]);
        } else if (valueReferences[i] == FMI_FLOAT64_PARTITION2OUTPUT_IDX) {
            if (!myc->clock_vars[FMI_CLOCK_PARTITION2_IDX] && !myc->init_mode) {
                warning_log(instance,"Allowing illegal variable access to clocked variable Partition2Output without active Partition2Clock.");
            }
            fmi_verbose_log(myc,"Calculating value for Partition2Output due to access.");
            doCalcPartition2(myc);
            fmi_verbose_log(myc,"Accessed value for Partition2Output is %g.", myc->float64_vars[FMI_FLOAT64_PARTITION2OUTPUT_IDX]);
        } else {
            fmi_verbose_log(myc,"Accessed value for variable with value reference %zu is %g.", valueReferences[i], myc->float64_vars[idx]);
        }
        values[i] = myc->float64_vars[idx];
    }
    return fmi3OK;
}

#define unsupported_data_exchange(x) { \
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance; \
    error_log(myc,"Unsupported data exchange function %s called: No declared variables of this type!",#x); \
    return fmi3Error; \
}

FMI3_Export fmi3Status fmi3GetFloat32(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, fmi3Float32 values[], size_t nValues)
    unsupported_data_exchange(fmi3GetFloat32)

FMI3_Export fmi3Status fmi3GetUInt64(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, fmi3UInt64 values[], size_t nValues)
    unsupported_data_exchange(fmi3GetUInt64)

FMI3_Export fmi3Status fmi3GetInt64(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, fmi3Int64 values[], size_t nValues)
    unsupported_data_exchange(fmi3GetInt64)

FMI3_Export fmi3Status fmi3GetUInt32(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, fmi3UInt32 values[], size_t nValues)
    unsupported_data_exchange(fmi3GetUInt32)

FMI3_Export fmi3Status fmi3GetInt32(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, fmi3Int32 values[], size_t nValues)
    unsupported_data_exchange(fmi3GetInt32)

FMI3_Export fmi3Status fmi3GetUInt16(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, fmi3UInt16 values[], size_t nValues)
    unsupported_data_exchange(fmi3GetUInt16)

FMI3_Export fmi3Status fmi3GetInt16(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, fmi3Int16 values[], size_t nValues)
    unsupported_data_exchange(fmi3GetInt16)

FMI3_Export fmi3Status fmi3GetUInt8(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, fmi3UInt8 values[], size_t nValues)
    unsupported_data_exchange(fmi3GetUInt8)

FMI3_Export fmi3Status fmi3GetInt8(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, fmi3Int8 values[], size_t nValues)
    unsupported_data_exchange(fmi3GetInt8)

FMI3_Export fmi3Status fmi3GetBoolean(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, fmi3Boolean values[], size_t nValues)
    unsupported_data_exchange(fmi3GetBoolean)

FMI3_Export fmi3Status fmi3GetString(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, fmi3String values[], size_t nValues)
    unsupported_data_exchange(fmi3GetString)

FMI3_Export fmi3Status fmi3GetBinary(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, size_t valueSizes[], fmi3Binary values[], size_t nValues)
    unsupported_data_exchange(fmi3GetBinary)

FMI3_Export fmi3Status fmi3SetFloat64(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const fmi3Float64 values[], size_t nValues)
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    size_t i;
    int tuned = 0;
    fmi_verbose_log(myc,"fmi3SetFloat64(...)");
    check_scalar_sizes();
    for (i = 0; i<nValueReferences; i++) {
        checked_vr_idx(idx,i,FLOAT64);
        if (valueReferences[i] == FMI_FLOAT64_TIME_IDX) {
            error_log(instance,"Illegal attempt to set value for Time variable, which is read-only.");
            return fmi3Error;
        } else if (valueReferences[i] == FMI_FLOAT64_FLOAT64INPUT_IDX) {
            fmi_verbose_log(myc,"Setting value for Float64Input to %g.", values[i]);
        } else if (valueReferences[i] == FMI_FLOAT64_FLOAT64OUTPUT_IDX) {
            error_log(instance,"Illegal attempt to set value for Float64Output variable, which is read-only.");
            return fmi3Error;
        } else if (valueReferences[i] == FMI_FLOAT64_FLOAT64CONSTANT_IDX) {
            error_log(instance,"Illegal attempt to set value for Float64Constant variable, which is read-only.");
            return fmi3Error;
        } else if (valueReferences[i] == FMI_FLOAT64_FLOAT64PARAMETER_IDX) {
            fmi_verbose_log(myc,"Setting value for Float64Parameter to %g.", values[i]);
        } else if (valueReferences[i] == FMI_FLOAT64_FLOAT64CALCULATEDPARAMETER_IDX) {
            fmi_verbose_log(myc,"Setting value for Float64CalculatedParameter to %g, which will be overwritten by the next calculation step.", values[i]);
        } else if (valueReferences[i] == FMI_FLOAT64_PARTITION1INPUT_IDX) {
            if (!myc->clock_vars[FMI_CLOCK_PARTITION1_IDX] && !myc->init_mode)
                warning_log(instance,"Allowing illegal variable access to clocked variable Partition1Input without active Partition1Clock.");
            fmi_verbose_log(myc,"Setting value for Partition1Input to %g.", values[i]);
        } else if (valueReferences[i] == FMI_FLOAT64_PARTITION1OUTPUT_IDX) {
            error_log(instance,"Illegal attempt to set value for Partition1Output variable, which is read-only.");
            return fmi3Error;
        } else if (valueReferences[i] == FMI_FLOAT64_PARTITION2INPUT_IDX) {
            if (!myc->clock_vars[FMI_CLOCK_PARTITION2_IDX] && !myc->init_mode)
                warning_log(instance,"Allowing illegal variable access to clocked variable Partition2Input without active Partition2Clock.");
            fmi_verbose_log(myc,"Setting value for Partition2Input to %g.", values[i]);
        } else if (valueReferences[i] == FMI_FLOAT64_PARTITION2OUTPUT_IDX) {
            error_log(instance,"Illegal attempt to set value for Partition2Output variable, which is read-only.");
            return fmi3Error;
        } else {
            fmi_verbose_log(myc,"Setting value for variable with value reference %zu to %g.", valueReferences[i], values[i]);
        }
        myc->float64_vars[idx] = values[i];
        tuned |= (idx == FMI_FLOAT64_FLOAT64PARAMETER_IDX);
    }
    if (myc->init_mode || tuned)
        doInitCalc(myc);
    return fmi3OK;
}

FMI3_Export fmi3Status fmi3SetFloat32(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const fmi3Float32 values[], size_t nValues)
    unsupported_data_exchange(fmi3SetFloat32)

FMI3_Export fmi3Status fmi3SetUInt64(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const fmi3UInt64 values[], size_t nValues)
    unsupported_data_exchange(fmi3SetUInt64)

FMI3_Export fmi3Status fmi3SetInt64(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const fmi3Int64 values[], size_t nValues)
    unsupported_data_exchange(fmi3SetInt64)

FMI3_Export fmi3Status fmi3SetUInt32(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const fmi3UInt32 values[], size_t nValues)
    unsupported_data_exchange(fmi3SetUInt32)

FMI3_Export fmi3Status fmi3SetInt32(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const fmi3Int32 values[], size_t nValues)
    unsupported_data_exchange(fmi3SetInt32)

FMI3_Export fmi3Status fmi3SetUInt16(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const fmi3UInt16 values[], size_t nValues)
    unsupported_data_exchange(fmi3SetUInt16)

FMI3_Export fmi3Status fmi3SetInt16(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const fmi3Int16 values[], size_t nValues)
    unsupported_data_exchange(fmi3SetInt16)

FMI3_Export fmi3Status fmi3SetUInt8(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const fmi3UInt8 values[], size_t nValues)
    unsupported_data_exchange(fmi3SetUInt8)

FMI3_Export fmi3Status fmi3SetInt8(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const fmi3Int8 values[], size_t nValues)
    unsupported_data_exchange(fmi3SetInt8)

FMI3_Export fmi3Status fmi3SetBoolean(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const fmi3Boolean values[], size_t nValues)
    unsupported_data_exchange(fmi3SetBoolean)

FMI3_Export fmi3Status fmi3SetString(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const fmi3String values[], size_t nValues)
    unsupported_data_exchange(fmi3SetString)

FMI3_Export fmi3Status fmi3SetBinary(fmi3Instance instance, const fmi3ValueReference valueReferences[], size_t nValueReferences, const size_t valueSizes[], const fmi3Binary values[], size_t nValues)
    unsupported_data_exchange(fmi3SetBinary)

#undef unsupported_data_exchange

/*
 * Event Mode and Clock-Related Functions
 */

FMI3_Export fmi3Status fmi3EnterEventMode(fmi3Instance instance)
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    fmi_verbose_log(myc,"fmi3EnterEventMode()");
    myc->event_mode = fmi3True;
    return fmi3OK;
}

FMI3_Export fmi3Status fmi3EnterStepMode(fmi3Instance instance)
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    fmi_verbose_log(myc,"fmi3EnterStepMode()");
    myc->event_mode = fmi3False;
    return fmi3OK;
}

FMI3_Export fmi3Status fmi3EvaluateDiscreteStates(fmi3Instance instance)
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    fmi_verbose_log(myc,"fmi3EvaluateDiscreteStates()");
    if (myc->event_mode) {
        if (myc->clock_vars[FMI_CLOCK_PARTITION1_IDX]) {
            doCalcPartition1(myc);
        }
        if (myc->clock_vars[FMI_CLOCK_PARTITION2_IDX]) {
            doCalcPartition2(myc);
        }
    } else {
        error_log(instance,"fmi3EvaluateDiscreteStates called in Step Mode, which is not allowed.");
        return fmi3Error;
    }
    return fmi3OK;
}

FMI3_Export fmi3Status fmi3UpdateDiscreteStates(fmi3Instance instance,
                                                fmi3Boolean* discreteStatesNeedUpdate,
                                                fmi3Boolean* terminateSimulation,
                                                fmi3Boolean* nominalsOfContinuousStatesChanged,
                                                fmi3Boolean* valuesOfContinuousStatesChanged,
                                                fmi3Boolean* nextEventTimeDefined,
                                                fmi3Float64* nextEventTime) 
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    fmi_verbose_log(myc,"fmi3UpdateDiscreteStates()");
    if (!myc->event_mode) {
        error_log(instance,"fmi3UpdateDiscreteStates called in Step Mode, which is not allowed.");
        return fmi3Error;
    }
    if (myc->clock_vars[FMI_CLOCK_PARTITION1_IDX]) {
        fmi_verbose_log(myc,"Partition1Clock active, updating discrete states for active Partition1Clock, then deactivating.");
        doUpdatePartition1(myc);
        doDeactivatePartition1(myc);
        myc->clock_vars[FMI_CLOCK_PARTITION1_IDX] = fmi3False;
    }
    if (myc->clock_vars[FMI_CLOCK_PARTITION2_IDX]) {
        fmi_verbose_log(myc,"Partition2Clock active, updating discrete states for active Partition2Clock, then deactivating.");
        doUpdatePartition2(myc);
        doDeactivatePartition2(myc);
        myc->clock_vars[FMI_CLOCK_PARTITION2_IDX] = fmi3False;
    }
    *discreteStatesNeedUpdate = fmi3False;
    *terminateSimulation = fmi3False;
    *nominalsOfContinuousStatesChanged = fmi3False;
    *valuesOfContinuousStatesChanged = fmi3False;
    *nextEventTimeDefined = fmi3False;
    *nextEventTime = 0.0;
    return fmi3OK;
}

FMI3_Export fmi3Status fmi3GetClock(fmi3Instance instance,
                                    const fmi3ValueReference valueReferences[],
                                    size_t nValueReferences,
                                    fmi3Clock values[])
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    size_t i;
    fmi_verbose_log(myc,"fmi3GetClock(...)");
    if (values == NULL && nValueReferences > 0) {
        error_log(instance,"values argument is NULL in fmi3GetClock for %zu references.", nValueReferences);
        return fmi3Error;
    }
    for (i = 0; i<nValueReferences; i++) {
        checked_vr_idx(idx,i,CLOCK);
        if (idx == FMI_CLOCK_PARTITION1_IDX) {
            fmi_verbose_log(myc,"Accessed value for Partition1Clock is %s.", myc->clock_vars[FMI_CLOCK_PARTITION1_IDX] ? "true" : "false");
        } else if (idx == FMI_CLOCK_PARTITION2_IDX) {
            fmi_verbose_log(myc,"Accessed value for Partition2Clock is %s.", myc->clock_vars[FMI_CLOCK_PARTITION2_IDX] ? "true" : "false");
        }
        values[i] = myc->clock_vars[idx];
        myc->clock_vars[idx] = fmi3False;
    }
    return fmi3OK;
}

FMI3_Export fmi3Status fmi3SetClock(fmi3Instance instance,
                                    const fmi3ValueReference valueReferences[],
                                    size_t nValueReferences,
                                    const fmi3Clock values[])
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    size_t i;
    fmi_verbose_log(myc,"fmi3SetClock(...)");
    if (values == NULL && nValueReferences > 0) {
        error_log(instance,"values argument is NULL in fmi3SetClock for %zu references.", nValueReferences);
        return fmi3Error;
    }
    for (i = 0; i<nValueReferences; i++) {
        checked_vr_idx(idx,i,CLOCK);
        if (idx == FMI_CLOCK_PARTITION1_IDX) {
            fmi_verbose_log(myc,"Setting clock variable Partition1Clock to %s, was %s.", values[i] ? "true" : "false", myc->clock_vars[FMI_CLOCK_PARTITION1_IDX] ? "true" : "false");
            if (values[i] && !myc->clock_vars[FMI_CLOCK_PARTITION1_IDX]) {
                fmi_verbose_log(myc,"Activating Partition1Clock.");
                myc->clock_vars[idx] = values[i] ? fmi3True : fmi3False;
                doActivatePartition1(myc);
            } else if (!values[i] && myc->clock_vars[FMI_CLOCK_PARTITION1_IDX]) {
                fmi_verbose_log(myc,"Deactivating Partition1Clock.");
                myc->clock_vars[idx] = values[i] ? fmi3True : fmi3False;
                doDeactivatePartition1(myc);
            }
        } else if (idx == FMI_CLOCK_PARTITION2_IDX) {
            fmi_verbose_log(myc,"Setting clock variable Partition2Clock to %s, was %s.", values[i] ? "true" : "false", myc->clock_vars[FMI_CLOCK_PARTITION2_IDX] ? "true" : "false");
            if (values[i] && !myc->clock_vars[FMI_CLOCK_PARTITION2_IDX]) {
                fmi_verbose_log(myc,"Activating Partition2Clock.");
                myc->clock_vars[idx] = values[i] ? fmi3True : fmi3False;
                doActivatePartition2(myc);
            } else if (!values[i] && myc->clock_vars[FMI_CLOCK_PARTITION2_IDX]) {
                fmi_verbose_log(myc,"Deactivating Partition2Clock.");
                myc->clock_vars[idx] = values[i] ? fmi3True : fmi3False;
                doDeactivatePartition2(myc);
            }
        } else {
            error_log(instance,"Invalid clock variable index %zu in fmi3SetClock.", idx);
            return fmi3Error;
        }
    }
    return fmi3OK;
}

FMI3_Export fmi3Status fmi3GetIntervalDecimal(fmi3Instance instance,
                                              const fmi3ValueReference valueReferences[],
                                              size_t nValueReferences,
                                              fmi3Float64 intervals[],
                                              fmi3IntervalQualifier qualifiers[])
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    size_t i;
    fmi_verbose_log(myc,"fmi3GetIntervalDecimal(...)");
    for (i = 0; i<nValueReferences; i++) {
        checked_vr_idx(idx,i,CLOCK);
        qualifiers[i] = fmi3IntervalUnchanged;
        if (idx == FMI_CLOCK_PARTITION1_IDX) {
            fmi_verbose_log(myc,"Accessed interval for Partition1Clock is %g, qualifier is %s.", myc->clock_intervals[FMI_CLOCK_PARTITION1_IDX], "fmi3IntervalUnchanged");
            intervals[i] = myc->clock_intervals[FMI_CLOCK_PARTITION1_IDX];
        } else if (idx == FMI_CLOCK_PARTITION2_IDX) {
            fmi_verbose_log(myc,"Accessed interval for Partition2Clock is %g, qualifier is %s.", myc->clock_intervals[FMI_CLOCK_PARTITION2_IDX], "fmi3IntervalUnchanged");
            intervals[i] = myc->clock_intervals[FMI_CLOCK_PARTITION2_IDX];
        } else
            return fmi3Error;
    }
    return fmi3OK;
}

FMI3_Export fmi3Status fmi3SetIntervalDecimal(fmi3Instance instance,
                                              const fmi3ValueReference valueReferences[],
                                              size_t nValueReferences,
                                              const fmi3Float64 intervals[])
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    size_t i;
    fmi_verbose_log(myc,"fmi3SetIntervalDecimal(...)");
    for (i = 0; i<nValueReferences; i++) {
        checked_vr_idx(idx,i,CLOCK);
        if (idx == FMI_CLOCK_PARTITION1_IDX) {
            #ifdef CLOCKED_PARTITION_VARIABLE_INTERVAL_CONSTANT
            error_log(instance,"Illegal attempt to set interval for Partition1Clock, which is defined as constant in the model description.");
            return fmi3Error;
            #endif
            #ifdef CLOCKED_PARTITION_VARIABLE_INTERVAL_FIXED
            if (!myc->init_mode) {
                error_log(instance,"Illegal attempt to set interval for Partition1Clock outside of initialization mode, which is defined as fixed in the model description.");
                return fmi3Error;
            }
            #endif
            #ifdef CLOCKED_PARTITION_VARIABLE_INTERVAL_TUNABLE
            if (!myc->init_mode && !myc->event_mode) {
                error_log(instance,"Setting interval for Partition1Clock outside of initialization or event mode, which is defined as tunable in the model description.");
                return fmi3Error;
            }
            #endif
            fmi_verbose_log(myc,"Setting interval for Partition1Clock to %g, was %g.", intervals[i], myc->clock_intervals[FMI_CLOCK_PARTITION1_IDX]);
            myc->clock_intervals[FMI_CLOCK_PARTITION1_IDX] = intervals[i];
        } else if (idx == FMI_CLOCK_PARTITION2_IDX) {
            #ifdef CLOCKED_PARTITION_VARIABLE_INTERVAL_CONSTANT
            error_log(instance,"Illegal attempt to set interval for Partition2Clock, which is defined as constant in the model description.");
            return fmi3Error;
            #endif
            #ifdef CLOCKED_PARTITION_VARIABLE_INTERVAL_FIXED
            if (!myc->init_mode) {
                error_log(instance,"Illegal attempt to set interval for Partition2Clock outside of initialization mode, which is defined as fixed in the model description.");
                return fmi3Error;
            }
            #endif
            #ifdef CLOCKED_PARTITION_VARIABLE_INTERVAL_TUNABLE
            if (!myc->init_mode && !myc->event_mode) {
                error_log(instance,"Setting interval for Partition2Clock outside of initialization or event mode, which is defined as tunable in the model description.");
                return fmi3Error;
            }
            #endif
            fmi_verbose_log(myc,"Setting interval for Partition2Clock to %g, was %g.", intervals[i], myc->clock_intervals[FMI_CLOCK_PARTITION2_IDX]);
            myc->clock_intervals[FMI_CLOCK_PARTITION2_IDX] = intervals[i];
        } else
            return fmi3Error;
    }
    return fmi3OK;
}

FMI3_Export fmi3Status fmi3GetShiftDecimal(fmi3Instance instance,
                                           const fmi3ValueReference valueReferences[],
                                           size_t nValueReferences,
                                           fmi3Float64 shifts[])
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    size_t i;
    fmi_verbose_log(myc,"fmi3GetShiftDecimal(...)");
    for (i = 0; i<nValueReferences; i++) {
        checked_vr_idx(idx,i,CLOCK);
        if (idx == FMI_CLOCK_PARTITION1_IDX) {
            fmi_verbose_log(myc,"Accessed shift for Partition1Clock is %g.", myc->clock_shifts[FMI_CLOCK_PARTITION1_IDX]);
            shifts[i] = myc->clock_shifts[FMI_CLOCK_PARTITION1_IDX];
        } else if (idx == FMI_CLOCK_PARTITION2_IDX) {
            fmi_verbose_log(myc,"Accessed shift for Partition2Clock is %g.", myc->clock_shifts[FMI_CLOCK_PARTITION2_IDX]);
            shifts[i] = myc->clock_shifts[FMI_CLOCK_PARTITION2_IDX];
        } else
            return fmi3Error;
    }
    return fmi3OK;
}

FMI3_Export fmi3Status fmi3SetShiftDecimal(fmi3Instance instance,
                                           const fmi3ValueReference valueReferences[],
                                           size_t nValueReferences,
                                           const fmi3Float64 shifts[])
{
    ClockedPartitionVariableTest myc = (ClockedPartitionVariableTest)instance;
    size_t i;
    fmi_verbose_log(myc,"fmi3SetShiftDecimal(...)");
    for (i = 0; i<nValueReferences; i++) {
        checked_vr_idx(idx,i,CLOCK);
        if (idx == FMI_CLOCK_PARTITION1_IDX) {
            #ifdef CLOCKED_PARTITION_VARIABLE_SHIFT_CONSTANT
            error_log(instance,"Illegal attempt to set shift for Partition1Clock, which is defined as constant in the model description.");
            return fmi3Error;
            #endif
            #ifdef CLOCKED_PARTITION_VARIABLE_SHIFT_FIXED
            if (!myc->init_mode) {
                error_log(instance,"Illegal attempt to set shift for Partition1Clock outside of initialization mode, which is defined as fixed in the model description.");
                return fmi3Error;
            }
            #endif
            #ifdef CLOCKED_PARTITION_VARIABLE_SHIFT_TUNABLE
            if (!myc->init_mode) {
                error_log(instance,"Setting shift for Partition1Clock outside of initialization mode, which is defined as tunable in the model description.");
                return fmi3Error;
            }
            #endif
            fmi_verbose_log(myc,"Setting shift for Partition1Clock to %g, was %g.", shifts[i], myc->clock_shifts[FMI_CLOCK_PARTITION1_IDX]);
            myc->clock_shifts[FMI_CLOCK_PARTITION1_IDX] = shifts[i];
        } else if (idx == FMI_CLOCK_PARTITION2_IDX) {
            fmi_verbose_log(myc,"Setting shift for Partition2Clock to %g, was %g.", shifts[i], myc->clock_shifts[FMI_CLOCK_PARTITION2_IDX]);
            myc->clock_shifts[FMI_CLOCK_PARTITION2_IDX] = shifts[i];
        } else
            return fmi3Error;
    }
    return fmi3OK;
}


/*
 * Unsupported Features (FMUState, Derivatives, Status Enquiries)
 */

#define unsupported(x) { error_log(instance,"Unsupported function %s called!",#x); return fmi3Error; }

FMI3_Export fmi3Status fmi3EnterConfigurationMode(fmi3Instance instance) unsupported(fmi3EnterConfigurationMode)

FMI3_Export fmi3Status fmi3ExitConfigurationMode(fmi3Instance instance) unsupported(fmi3ExitConfigurationMode)


FMI3_Export fmi3Status fmi3GetIntervalFraction(fmi3Instance instance,
                                               const fmi3ValueReference valueReferences[],
                                               size_t nValueReferences,
                                               fmi3UInt64 counters[],
                                               fmi3UInt64 resolutions[],
                                               fmi3IntervalQualifier qualifiers[]) unsupported(fmi3GetIntervalFraction)

FMI3_Export fmi3Status fmi3GetShiftFraction(fmi3Instance instance,
                                            const fmi3ValueReference valueReferences[],
                                            size_t nValueReferences,
                                            fmi3UInt64 counters[],
                                            fmi3UInt64 resolutions[]) unsupported(fmi3GetShiftFraction)

FMI3_Export fmi3Status fmi3SetIntervalFraction(fmi3Instance instance,
                                               const fmi3ValueReference valueReferences[],
                                               size_t nValueReferences,
                                               const fmi3UInt64 counters[],
                                               const fmi3UInt64 resolutions[]) unsupported(fmi3SetIntervalFraction)

FMI3_Export fmi3Status fmi3SetShiftFraction(fmi3Instance instance,
                                            const fmi3ValueReference valueReferences[],
                                            size_t nValueReferences,
                                            const fmi3UInt64 counters[],
                                            const fmi3UInt64 resolutions[]) unsupported(fmi3SetShiftFraction)

FMI3_Export fmi3Status fmi3GetNumberOfVariableDependencies(fmi3Instance instance, fmi3ValueReference valueReference, size_t* nDependencies) unsupported(fmi3GetNumberOfVariableDependencies)

FMI3_Export fmi3Status fmi3GetVariableDependencies(fmi3Instance instance,
                                                   fmi3ValueReference dependent,
                                                   size_t elementIndicesOfDependent[],
                                                   fmi3ValueReference independents[],
                                                   size_t elementIndicesOfIndependents[],
                                                   fmi3DependencyKind dependencyKinds[],
                                                   size_t nDependencies) unsupported(fmi3GetVariableDependencies)

FMI3_Export fmi3Status fmi3GetFMUState(fmi3Instance instance, fmi3FMUState* FMUState) unsupported(fmi3GetFMUState)

FMI3_Export fmi3Status fmi3SetFMUState(fmi3Instance instance, fmi3FMUState FMUState) unsupported(fmi3SetFMUState)

FMI3_Export fmi3Status fmi3FreeFMUState(fmi3Instance instance, fmi3FMUState* FMUState) unsupported(fmi3FreeFMUState)

FMI3_Export fmi3Status fmi3SerializedFMUStateSize(fmi3Instance instance, fmi3FMUState FMUState, size_t *size) unsupported(fmi3SerializedFMUStateSize)

FMI3_Export fmi3Status fmi3SerializeFMUState(fmi3Instance instance, fmi3FMUState FMUState, fmi3Byte serializedState[], size_t size) unsupported(fmi3SerializeFMUState)

FMI3_Export fmi3Status fmi3DeserializeFMUState(fmi3Instance instance, const fmi3Byte serializedState[], size_t size, fmi3FMUState* FMUState) unsupported(fmi3DeserializeFMUState)

FMI3_Export fmi3Status fmi3GetDirectionalDerivative(fmi3Instance instance,
                                                    const fmi3ValueReference unknowns[],
                                                    size_t nUnknowns,
                                                    const fmi3ValueReference knowns[],
                                                    size_t nKnowns,
                                                    const fmi3Float64 seed[],
                                                    size_t nSeed,
                                                    fmi3Float64 sensitivity[],
                                                    size_t nSensitivity) unsupported(fmi3GetDirectionalDerivative)

FMI3_Export fmi3Status fmi3GetAdjointDerivative(fmi3Instance instance,
                                                const fmi3ValueReference unknowns[],
                                                size_t nUnknowns,
                                                const fmi3ValueReference knowns[],
                                                size_t nKnowns,
                                                const fmi3Float64 seed[],
                                                size_t nSeed,
                                                fmi3Float64 sensitivity[],
                                                size_t nSensitivity) unsupported(fmi3GetAdjointDerivative)

FMI3_Export fmi3Status fmi3GetOutputDerivatives(fmi3Instance instance,
                                                const fmi3ValueReference valueReferences[],
                                                size_t nValueReferences,
                                                const fmi3Int32 orders[],
                                                fmi3Float64 values[],
                                                size_t nValues) unsupported(fmi3GetOutputDerivatives)

/*
 * Unsupported Interfaces (Model Exchange, Scheduled Execution)
 */

FMI3_Export fmi3Instance fmi3InstantiateModelExchange(
    fmi3String                 instanceName,
    fmi3String                 instantiationToken,
    fmi3String                 resourcePath,
    fmi3Boolean                visible,
    fmi3Boolean                loggingOn,
    fmi3InstanceEnvironment    instanceEnvironment,
    fmi3LogMessageCallback     logMessage)
{
    if (loggingOn && logMessage)
        logMessage(instanceEnvironment,fmi3Error,"FMI","Unsupported function fmi3InstantiateModelExchange called!");
    return NULL;
}

FMI3_Export fmi3Instance fmi3InstantiateScheduledExecution(
    fmi3String                     instanceName,
    fmi3String                     instantiationToken,
    fmi3String                     resourcePath,
    fmi3Boolean                    visible,
    fmi3Boolean                    loggingOn,
    fmi3InstanceEnvironment        instanceEnvironment,
    fmi3LogMessageCallback         logMessage,
    fmi3ClockUpdateCallback        clockUpdate,
    fmi3LockPreemptionCallback     lockPreemption,
    fmi3UnlockPreemptionCallback   unlockPreemption)
{
    if (loggingOn && logMessage)
        logMessage(instanceEnvironment,fmi3Error,"FMI","Unsupported function fmi3InstantiateScheduledExecution called!");
    return NULL;
}

FMI3_Export fmi3Status fmi3EnterContinuousTimeMode(fmi3Instance instance) unsupported(fmi3EnterContinuousTimeMode)

FMI3_Export fmi3Status fmi3CompletedIntegratorStep(fmi3Instance instance,
                                                   fmi3Boolean  noSetFMUStatePriorToCurrentPoint,
                                                   fmi3Boolean* enterEventMode,
                                                   fmi3Boolean* terminateSimulation) unsupported(fmi3CompletedIntegratorStep)

FMI3_Export fmi3Status fmi3SetTime(fmi3Instance instance, fmi3Float64 time) unsupported(fmi3SetTime)

FMI3_Export fmi3Status fmi3SetContinuousStates(fmi3Instance instance,
                                               const fmi3Float64 continuousStates[],
                                               size_t nContinuousStates) unsupported(fmi3SetContinuousStates)

FMI3_Export fmi3Status fmi3GetContinuousStateDerivatives(fmi3Instance instance,
                                                         fmi3Float64 derivatives[],
                                                         size_t nContinuousStates) unsupported(fmi3GetContinuousStateDerivatives)

FMI3_Export fmi3Status fmi3GetEventIndicators(fmi3Instance instance,
                                              fmi3Float64 eventIndicators[],
                                              size_t nEventIndicators) unsupported(fmi3GetEventIndicators)

FMI3_Export fmi3Status fmi3GetContinuousStates(fmi3Instance instance,
                                               fmi3Float64 continuousStates[],
                                               size_t nContinuousStates) unsupported(fmi3GetContinuousStates)

FMI3_Export fmi3Status fmi3GetNominalsOfContinuousStates(fmi3Instance instance,
                                                         fmi3Float64 nominals[],
                                                         size_t nContinuousStates) unsupported(fmi3GetNominalsOfContinuousStates)

FMI3_Export fmi3Status fmi3GetNumberOfEventIndicators(fmi3Instance instance,
                                                      size_t* nEventIndicators) unsupported(fmi3GetNumberOfEventIndicators)

FMI3_Export fmi3Status fmi3GetNumberOfContinuousStates(fmi3Instance instance,
                                                       size_t* nContinuousStates) unsupported(fmi3GetNumberOfContinuousStates)

FMI3_Export fmi3Status fmi3ActivateModelPartition(fmi3Instance instance,
                                                  fmi3ValueReference clockReference,
                                                  fmi3Float64 activationTime) unsupported(fmi3ActivateModelPartition)
