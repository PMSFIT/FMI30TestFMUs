/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#ifdef _WIN32
#define FMI3_Export __declspec(dllimport)
#else
#define FMI3_Export
#endif
#define FMU_SHARED_OBJECT
#if defined(TEST_ClockedPartitionTest)
#include "../ClockedPartitionTest/ClockedPartitionTest.h"
typedef ClockedPartitionTest Component;
#elif defined(TEST_TriggeredPartitionTest)
#include "../TriggeredPartitionTest/TriggeredPartitionTest.h"
typedef TriggeredPartitionTest Component;
#elif defined(TEST_CountdownPartitionTest)
#include "../CountdownPartitionTest/CountdownPartitionTest.h"
typedef CountdownPartitionTest Component;
#else
#include "fmi3Functions.h"
#endif
#include <stdio.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static fmi3Status update(fmi3Instance instance)
{
    fmi3Boolean needUpdate, terminate, nominalsChanged, valuesChanged, nextDefined;
    fmi3Float64 nextTime;
    return fmi3UpdateDiscreteStates(instance, &needUpdate, &terminate,
                                    &nominalsChanged, &valuesChanged, &nextDefined, &nextTime);
}

static fmi3Status setFloat(fmi3Instance instance, fmi3ValueReference vr, fmi3Float64 value)
{
    return fmi3SetFloat64(instance, &vr, 1, &value, 1);
}

#ifdef TEST_EventCoSimTest
static fmi3Status getFloat(fmi3Instance instance, fmi3ValueReference vr, fmi3Float64* value)
{
    return fmi3GetFloat64(instance, &vr, 1, value, 1);
}
#else
static fmi3Status activate(fmi3Instance instance, fmi3ValueReference vr)
{
    fmi3Clock active = fmi3True;
    return fmi3SetClock(instance, &vr, 1, &active);
}
#endif

#ifdef TEST_CountdownPartitionTest
static int countdownIs(fmi3Instance instance, fmi3IntervalQualifier expected, fmi3Float64 interval)
{
    const fmi3ValueReference vr = FMI_CLOCK_BASE_VR + FMI_CLOCK_PARTITION2_IDX;
    fmi3Float64 value = -1.0;
    fmi3IntervalQualifier qualifier = fmi3IntervalUnchanged;
    if (fmi3GetIntervalDecimal(instance, &vr, 1, &value, &qualifier) != fmi3OK) return 0;
    return qualifier == expected && (expected == fmi3IntervalNotYetKnown || value == interval);
}
#endif

int main(void)
{
    fmi3Instance instance = fmi3InstantiateCoSimulation("test", NULL, NULL,
        fmi3False, fmi3False, fmi3True, fmi3False, NULL, 0, NULL, NULL, NULL);
    CHECK(instance != NULL);
    CHECK(fmi3EnterInitializationMode(instance, fmi3False, 0, 0, fmi3False, 0) == fmi3OK);
#ifdef TEST_CountdownPartitionTest
    /* The first countdown is queried in initialization mode; none is pending */
    CHECK(countdownIs(instance, fmi3IntervalNotYetKnown, 0.0));
#endif
    CHECK(fmi3ExitInitializationMode(instance) == fmi3OK);

#ifdef TEST_EventCoSimTest
    fmi3Float64 value;
    CHECK(setFloat(instance, 1, 3.0) == fmi3OK);
    CHECK(update(instance) == fmi3OK);
    CHECK(getFloat(instance, 2, &value) == fmi3OK && value == 12.0);
    CHECK(setFloat(instance, 1, 5.0) == fmi3OK);
    CHECK(fmi3EvaluateDiscreteStates(instance) == fmi3OK);
    CHECK(update(instance) == fmi3OK);
    CHECK(getFloat(instance, 2, &value) == fmi3OK && value == 20.0);
#else
    /* GetFloat64 recalculates partition outputs, so inspect the stored values. */
    Component component = (Component)instance;
#ifdef TEST_ClockedPartitionTest
    const fmi3ValueReference clock1 = 10, clock2 = 11;
#elif defined(TEST_CountdownPartitionTest)
    const fmi3ValueReference clock1 = 9, clock2 = 10;
    fmi3Float64 interval;
    fmi3IntervalQualifier qualifier;
    CHECK(countdownIs(instance, fmi3IntervalNotYetKnown, 0.0));
    CHECK(fmi3GetIntervalDecimal(instance, &clock1, 1, &interval, &qualifier) == fmi3Error);
#else
    const fmi3ValueReference clock1 = 8;
#endif
    CHECK(activate(instance, clock1) == fmi3OK);
    CHECK(setFloat(instance, 6, 3.0) == fmi3OK);
    CHECK(update(instance) == fmi3OK);
    CHECK(component->float64_vars[FMI_FLOAT64_PARTITION1OUTPUT_IDX] == 6.0);
    CHECK(!component->clock_vars[FMI_CLOCK_PARTITION1_IDX]);
#if defined(TEST_TriggeredPartitionTest) || defined(TEST_CountdownPartitionTest)
    CHECK(component->partition2_scheduled);
    CHECK(component->next_partition2_time == FMI_CLOCK_PARTITION2_OFFSET);
#endif
#ifdef TEST_CountdownPartitionTest
    /* A new countdown is reported as changed exactly once */
    CHECK(countdownIs(instance, fmi3IntervalChanged, FMI_CLOCK_PARTITION2_OFFSET));
    CHECK(countdownIs(instance, fmi3IntervalUnchanged, FMI_CLOCK_PARTITION2_OFFSET));
#endif

    CHECK(setFloat(instance, 6, 5.0) == fmi3OK);
    CHECK(update(instance) == fmi3OK);
    CHECK(component->float64_vars[FMI_FLOAT64_PARTITION1OUTPUT_IDX] == 6.0);

    CHECK(activate(instance, clock1) == fmi3OK);
    CHECK(fmi3EvaluateDiscreteStates(instance) == fmi3OK);
    CHECK(component->float64_vars[FMI_FLOAT64_PARTITION1OUTPUT_IDX] == 10.0);
    CHECK(update(instance) == fmi3OK);
    CHECK(component->float64_vars[FMI_FLOAT64_PARTITION1OUTPUT_IDX] == 10.0);

#ifdef TEST_ClockedPartitionTest
    CHECK(activate(instance, clock2) == fmi3OK);
    CHECK(setFloat(instance, 8, 4.0) == fmi3OK);
    CHECK(update(instance) == fmi3OK);
    CHECK(component->float64_vars[FMI_FLOAT64_PARTITION2OUTPUT_IDX] == 12.0);
    CHECK(!component->clock_vars[FMI_CLOCK_PARTITION2_IDX]);

    CHECK(activate(instance, clock1) == fmi3OK);
    CHECK(activate(instance, clock2) == fmi3OK);
    CHECK(setFloat(instance, 6, 7.0) == fmi3OK);
    CHECK(setFloat(instance, 8, 8.0) == fmi3OK);
    CHECK(update(instance) == fmi3OK);
    CHECK(component->float64_vars[FMI_FLOAT64_PARTITION1OUTPUT_IDX] == 14.0);
    CHECK(component->float64_vars[FMI_FLOAT64_PARTITION2OUTPUT_IDX] == 24.0);
#endif
#ifdef TEST_CountdownPartitionTest
    /* Retriggering partition1 restarted the countdown, whose expiry the
       importer signals by activating Partition2Clock */
    CHECK(countdownIs(instance, fmi3IntervalChanged, FMI_CLOCK_PARTITION2_OFFSET));
    CHECK(fmi3EnterStepMode(instance) == fmi3OK);
    {
        fmi3Boolean eventHandlingNeeded, terminate, earlyReturn;
        fmi3Float64 lastSuccessfulTime;
        CHECK(fmi3DoStep(instance, 0.0, FMI_CLOCK_PARTITION2_OFFSET, fmi3True, &eventHandlingNeeded,
                         &terminate, &earlyReturn, &lastSuccessfulTime) == fmi3OK);
        CHECK(!eventHandlingNeeded && !earlyReturn && lastSuccessfulTime == FMI_CLOCK_PARTITION2_OFFSET);
    }
    CHECK(countdownIs(instance, fmi3IntervalUnchanged, 0.0));
    CHECK(fmi3EnterEventMode(instance) == fmi3OK);
    CHECK(activate(instance, clock2) == fmi3OK);
    CHECK(component->clock_vars[FMI_CLOCK_PARTITION2_IDX]);
    CHECK(!component->partition2_scheduled);
    CHECK(countdownIs(instance, fmi3IntervalNotYetKnown, 0.0));
    CHECK(component->float64_vars[FMI_FLOAT64_PARTITION2OUTPUT_IDX] == 1.0);
    CHECK(update(instance) == fmi3OK);
    /* Partition2Output holds Partition1Input of the last partition1 activation */
    CHECK(component->float64_vars[FMI_FLOAT64_PARTITION2OUTPUT_IDX] == 5.0);
    CHECK(!component->clock_vars[FMI_CLOCK_PARTITION2_IDX]);
    CHECK(countdownIs(instance, fmi3IntervalNotYetKnown, 0.0));

    /* Countdown clocks are input clocks, so they cannot be read */
    {
        fmi3Clock value;
        CHECK(fmi3GetClock(instance, &clock2, 1, &value) == fmi3Error);
    }
#endif
#endif

    CHECK(fmi3EnterStepMode(instance) == fmi3OK);
    CHECK(update(instance) == fmi3Error);
    fmi3FreeInstance(instance);
    return 0;
}
