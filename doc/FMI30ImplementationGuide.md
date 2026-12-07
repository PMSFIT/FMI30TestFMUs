# FMI 3.0 Implementation Guide

## Overview

This guide helps guide the implementation of FMI 3.0 support in
simulators with existing FMI 2.0 support, using the Test FMUs from this
repository. For support of FMI 3.0-based vECUs, it also uses the
demonstration vECU FMUs from the VECUDemoFMUs repository, which can be
seen as a companion repository for the purposes of more SW and ECU
centered parts of this implementation guide.

Besides the test FMUs, the repository provides a small reference
importer, the command line simulator [`fmi3sim`](../simulator/README.md),
and an automated test suite that runs the test FMUs both directly
against their API and through `fmi3sim`. Together they show, for every
step of the implementation path below, one way of driving the FMUs
correctly, and the results to expect.

Similarly, the VECUDemoFMUs repository provides a small reference
importer for SSPs of connected FMUs of that repository, show-casing
the interactions of multiple FMUs with advanced features.

Note that none of the simulators are to be taken as full-fledged or
fully conforming implementations, but rather as illustrative code for
the purposes of these two repositories and this guide.

## Implementation Path

The test FMUs in this repository are geared to provide fine-granularly
increasing usage of FMI 3.0 features, thus allowing for an incremental
implementation path, and a choice of which features to implement.

Note that additional test FMUs, including the ReferenceFMUs provided by
the Modelica Association Project FMI, and others should be used to fully
test implementations, to take into account allowed behavior variation
between FMUs, as well as features not covered in the current set of
FMUs.

The current set of FMUs focus solely on Co-Simulation FMUs, ignoring at
the moment both Model Exchange and the new in FMI 3.0 Scheduled
Execution kind of FMUs. This might change in the future.

The underlying assumption is that the simulator already supports FMI 2.0
FMUs in co-simulation. If that is not the case, then the
`BasicCoSimTest` FMU still provides the easiest starting point for fresh
implementations.

The basic path to follow is to first implement basic co-simulation
support, with restricted data types, as embodied in Phase 1, using
`BasicCoSimTest`, which requires the minimal changes from FMI 2.0 to
support the new FMI 3.0 API and definitions, but otherwise provides no
new features when compared with FMI 2.0 co-simulation.

Afterwards, two extension paths are provided by Phase 2a and Phase 2b,
depending on the focus:

- Phase 2a provides more enhanced co-simulation support, in the form of
  event handling and clock support.
- Phase 2b provides full data type support, both in terms of the new FMI
  3.0 scalar data types, as well as support for array variables -
  including fixed size and resizable arrays - which also introduces
  (Re-)Configuration Mode.

If support for virtual ECUs (vECUs) employing the FMI-LS-BUS layered
standard is the goal, the specifics of FMI-LS-BUS that go beyond the
basic support of Phase 2, are covered in Phase 3.

The following diagram provides a flow chart through the overall
approach:

```mermaid
flowchart TD
  A([Start]) --> BC[BasicCoSimTest]
  BC --> B{Need enhanced co-simulation?}
  B -- Yes --> EC[EventCoSimTest]
  B -- No --> C([Full data-type support])
  EC --> D{Need clocks?}
  D -- Yes --> CP[ClockedPartitionTest]
  D -- No --> C
  CP --> T{Need triggered clocks?}
  T -- Yes --> TP[TriggeredPartitionTest]
  T -- No --> C
  TP --> CD{Need countdown clocks?}
  CD -- Yes --> CDP[CountdownPartitionTest]
  CD -- No --> C
  CDP --> C
  C --> SV[SimpleVariableTest]
  SV --> E{Need arrays?}
  E -- Yes --> SA[SimpleArrayTest]
  E -- No --> G
  SA --> F{Need resizable arrays?}
  F -- Yes --> DA[DynamicArrayTest]
  F -- No --> G
  DA --> G
  G{Support for FMI-LS-BUS?}
  G -- Yes --> VH[VECUDemo High-Cut]
  G -- No -->   X([Finished])
  VH --> H{Need FMI-LS-BUS Low-Cut?}
  H --> Yes --> VL[VECUDemo Low-Cut]
  H --> No --> X
  VL --> X
```

### Reference Simulator and Tests

The reference simulator `fmi3sim` (see
[simulator/README.md](../simulator/README.md)) is a self-contained,
dependency-free C implementation of a co-simulation master for a single
FMI 3.0 Co-Simulation FMU. It is built together with the test FMUs
(unless switched off with `-DWITH_SIMULATOR=OFF`) and covers the
importer side of Phases 1 and 2 of this guide:

- basic co-simulation (`-m basic`) and event mode co-simulation
  (`-m event`), with or without early return (`-e`), and optionally
  calling `fmi3EvaluateDiscreteStates` before `fmi3UpdateDiscreteStates`
  (`-E`),
- periodic input clocks with `constant`, `fixed` or `tunable` intervals,
  countdown input clocks, triggered input clocks and output clocks,
- all scalar data types and fixed-size arrays, with `String` and
  `Binary` values in the CSV files represented as double quoted strings
  and `xs:hexBinary`-like hexadecimal octets, respectively.

Inputs, including the activations of triggered input clocks, are read
from a CSV file (`-i`), and outputs as well as the activations of all
input and output clocks are recorded to a CSV file (`-o`), with one
column per clock holding `1` while it is active and `0` otherwise. The
master algorithm in [`master.c`](../simulator/master.c) is kept compact
and commented, so it can be read as a worked example of the FMI 3.0 event
mode and clock handling sequence, which the
[simulator README](../simulator/README.md#master-algorithm) summarizes.

Implementors can use `fmi3sim` in two ways:

- as a reference for the order of API calls, for example by running it
  with `-v` to trace the master algorithm and `-l` to enable the logging
  of the FMU (which needs the FMUs to be built with `PUBLIC_LOGGING`,
  and additionally `VERBOSE_FMI_LOGGING` to log every API call), and
- as an oracle, by simulating a test FMU with the same inputs, step size
  and mode in both `fmi3sim` and their own implementation and comparing
  the recorded outputs and clock activations.

The test suite in [`tests`](../tests) is run with `ctest` after the
build and contains:

- `<FMU>DiscreteStates` tests ([discrete_states.c](../tests/discrete_states.c)),
  which call the event mode and clock API of `EventCoSimTest`,
  `ClockedPartitionTest`, `TriggeredPartitionTest` and
  `CountdownPartitionTest` directly and check the resulting values and
  clock states, e.g. that `fmi3UpdateDiscreteStates` updates the outputs
  even if `fmi3EvaluateDiscreteStates` was not called,
- `<FMU>Sim-<mode>-<step>` smoke tests, which run `fmi3sim` on the
  co-simulation and clock test FMUs in all applicable modes with step
  sizes of 0.02 s, 0.03 s and 0.05 s, so that events fall both on and in
  between communication points, and
- result checking tests, which run `fmi3sim` with a prepared input file
  and compare the recorded results with the expected ones: string and
  binary exchange (`SimpleVariableTestSim-strings`), binary array
  outputs (`SimpleArrayTestSim-binary`), and the activation times of
  countdown clocks together with their clocked outputs
  (`CountdownPartitionTestSim-countdown-*`).

The input files and check scripts in [`tests`](../tests) double as
examples of how to stimulate the test FMUs, and can be reused for
comparing other implementations.

Note that `fmi3sim` is just as non-normative as the test FMUs: it does
not support FMI 2.0, Model Exchange or Scheduled Execution, changing
parameters, or (Re-)Configuration Mode, and it delays clock activations
and input changes that do not fall on a communication point of an FMU
without support for variable communication step sizes to the next
communication point.

### Phase 1: Basic Co-Simulation

**Objective:** FMI 2.0 equivalent baseline co-simulation, including
general XML and API changes.

This phase is the functional equivalent of basic FMI 2.0 co-simulation,
keeping away from additional features, new data types, arrays, etc., to
keep the overall implementation step to a minimum, while providing
already useful FMI 3.0 support.

Note that at least the support of additional data types, which is the
first step of Phase 2b, should be added on top of this, to ensure
suitable practical support for basic FMI 3.0, as otherwise no support
for boolean and integer types (let alone string and binary types) would
exist.

#### Basic co-simulation

- **Test FMU:** [`BasicCoSimTest`](../BasicCoSimTest/README.md)
- **Scope:** Standard co-simulation without events or clocks and only
  `fmi3Float64` (equivalent of `fmi2Real`) scalar variables.
- **Validation:** Verify basic XML processing, life-cycle, stepping and
  variable exchange API
- **Reference:** `fmi3sim -m basic`, tests `BasicCoSimTestSim-basic-*`

This FMU provides a strictly limited basic co-simulation FMU using only
`fmi3Float64` scalar variables, without any advanced features. It allows
the validation of the basic XML processing code for FMI 3.0, the FMI 3.0
overall FMU life-cycle handling, basic variable access API and the
co-simulation stepping API.

This encompasses the following API calls:

- `fmi3GetVersion`
- `fmi3InstantiateCoSimulation`
- `fmi3SetDebugLogging`
- `fmi3GetFloat64`
- `fmi3SetFloat64`
- `fmi3EnterInitializationMode`
- `fmi3ExitInitializationMode`
- `fmi3DoStep`
- `fmi3Terminate`
- `fmi3Reset`
- `fmi3FreeInstance`

as well as the `logMessage` callback.

### Phase 2a: Enhanced Co-Simulation Features

If you want to support the enhanced co-simulation features (including
event-handling, early return, and clocks), as are often needed as
pre-requisites for advanced plant models, controller models, and virtual
ECUs (vECUs), this phase provides simple steps to implement these
features.

Note that layered standards like FMI-LS-BUS are layered on top of
exactly these features, therefore implementation of this Phase provides
the basics needed for FMI-LS-BUS high-cut and low-cut. For low-cut the
additional support of the `Binary` data type is needed, as implemented
in Phase 2b, and both levels can benefit from support for FMI terminals.

The first step is the support for event handling, as all clock handling
is dependent on event handling itself (clocks are just more precise ways
to signal events and ensure synchronized handling of them).

Afterwards, if clock support is needed, then, depending on the types of
clocks that should be supported, any of the `ClockedPartitionTest`,
`TriggeredPartitionTest` and `CountdownPartitionTest` steps should be
performed. As countdown clocks are scheduled by the FMU, but activated by
the importer like triggered input clocks, the `CountdownPartitionTest`
step is best performed after the `TriggeredPartitionTest` step.

#### Event Handling

- **Test FMU:** [`EventCoSimTest`](../EventCoSimTest/README.md)
- **New concepts:** Event mode, event handling, early return
- **Validation:** Verify basic event mode API,
  `fmi3UpdateDiscreteStates`, event time prediction and handling,
  handling of early return from `fmi3DoStep`.
- **Reference:** `fmi3sim -m event` (`-e` for early return, `-E` for
  `fmi3EvaluateDiscreteStates`), tests `EventCoSimTestDiscreteStates`
  and `EventCoSimTestSim-*`

This step provides the initial support for event-handling in
co-simulation. This encompasses two separate parts:

- The ability to handle events, as signalled via `fmi3DoStep`, and/or
  predicted via `fmi3UpdateDiscreteStates`, using event mode and the
  related API, and
- The (optional) ability to handle early return of `fmi3DoStep`, which
  allows the signalling of events that have not been predicted and fall
  in between communication steps.

NOTE: While calling of `fmi3EvaluateDiscreteStates` is optional for the
importer, any outputs retrieved without a call to
`fmi3EvaluateDiscreteStates` might be stale, depending on the FMUs
internal discrete state handling: It allowsthe importer to retrieve the
outputs resulting from the current inputs and clock activations before
the discrete states are updated, e.g. to iterate algebraic loops between
FMUs. If it is not called, `fmi3UpdateDiscreteStates` performs the same
output updates. All event and clock test FMUs implement this, so
importers can be validated both with and without calls to
`fmi3EvaluateDiscreteStates` (in `fmi3sim` with and without `-E`), and
should yield the same results.

This encompasses the following additional API calls:

- `fmi3EnterEventMode`
- `fmi3EnterStepMode`
- `fmi3EvaluateDiscreteStates`
- `fmi3UpdateDiscreteStates`

#### Periodic Clocks and Clock-Based Scheduling

- **Test FMU:** [`ClockedPartitionTest`](../ClockedPartitionTest/README.md)
- **New concepts:** Periodic clocks, clocked variables, clock activation
- **Validation:** Processing of clocks and clocked variables in XML/API,
  handling of periodic clocks with varying interval variabilities.
- **Reference:** `fmi3sim -m event`, tests
  `ClockedPartitionTestDiscreteStates` and `ClockedPartitionTestSim-*`

This step adds periodic clock handling on top of event mode, including
clocked variable access rules and explicit clock activation/deactivation.
In this FMU, both `Partition1Clock` and `Partition2Clock` are input
clocks with periodic intervals and shifts, which are by default exposed
in the model description (`intervalDecimal`/`shiftDecimal`). Their associated
clocked `Float64` variables are declared with the `clocks` attribute,
and partition outputs are updated from partition-specific calculations.

From an importer perspective, this step validates that periodic clocks
are treated as regular co-simulation variables (via `fmi3GetClock` /
`fmi3SetClock`) and that discrete-state handling is performed in event
mode only. The FMU resets clock activations after they are consumed,
which makes correct activation timing and event sequencing visible in
the logs.

This step is also useful to validate interval/shift mutability rules:
the FMU implementation enforces different setter behavior for
`fmi3SetIntervalDecimal` / `fmi3SetShiftDecimal` depending on the
configured variability (constant/fixed/tunable), including mode
constraints (initialization mode and, for tunable intervals, event mode).

This encompasses the following additional API calls:

- `fmi3GetClock`
- `fmi3SetClock`
- `fmi3GetIntervalDecimal`
- `fmi3SetIntervalDecimal`
- `fmi3GetShiftDecimal`
- `fmi3SetShiftDecimal`

as well as continued use of:

- `fmi3EnterEventMode`
- `fmi3EvaluateDiscreteStates`
- `fmi3UpdateDiscreteStates`
- `fmi3EnterStepMode`

The interval variability of the periodic clocks is controlled via CMake
configuration variable `CLOCKED_PARTITION_INTERVAL_VARIABILITY`, and
the presence of interval/shift defaults in the XML is controlled via
the CMake configuration variable `CLOCKED_PARTITION_INTERVAL_DEFAULTS`.
Compile the FMU with all combinations that make sense and are to be
supported by the implementation to cover the periodic clock types.

Without defaults in the XML, the importer has to query the interval and
shift with `fmi3GetIntervalDecimal` and `fmi3GetShiftDecimal` in
initialization mode, i.e. between `fmi3EnterInitializationMode` and
`fmi3ExitInitializationMode`, as required by the standard. For `tunable` clocks the interval has to be queried again in event
mode, as it can change whenever tunable parameters change. `fmi3sim`
follows exactly this sequence, which can be verified with an FMU built
with `PUBLIC_LOGGING` and `VERBOSE_FMI_LOGGING` by running `fmi3sim -l`.

#### Triggered Input/Output Clocks

- **Test FMU:** [`TriggeredPartitionTest`](../TriggeredPartitionTest/README.md)
- **New concepts:** Triggered input and output clocks
- **Validation:** Handling of triggered input and output clocks.
- **Reference:** `fmi3sim -m event -i triggers.csv` (with `-e` for early
  return), tests `TriggeredPartitionTestDiscreteStates` and
  `TriggeredPartitionTestSim-*`

This step validates causality-specific triggered clock behavior.
`Partition1Clock` is a triggered input clock, while `Partition2Clock`
is a triggered output clock. The importer activates partition 1 via
`fmi3SetClock`; the FMU then schedules partition 2 at a fixed offset
and signals it back via output clock activation.

The implementation demonstrates two critical integration paths:

- With `earlyReturnAllowed=true`, `fmi3DoStep` may return early with
  `earlyReturn=true` and `eventHandlingNeeded=true` when the triggered
  output clock activation time is reached.
- With `earlyReturnAllowed=false`, `fmi3DoStep` returns at the normal
  communication step end and requests event handling there.

The FMU also enforces triggered-clock causality constraints in the API:
`fmi3SetClock` is rejected for the output clock, and `fmi3GetClock` is
rejected for the input clock. This is a useful conformance check for
importer-side clock access direction.

In the current FMU version, only `Partition1Input`/`Partition1Output`
remain as clocked scalar variables; partition 2 is represented by the
triggered output clock itself, and can hence be used to daisy-chain
to the input clock of another instance of this FMU, allowing checking
of proper clock propagation.

This encompasses the following additional API calls and behaviors:

- `fmi3SetClock` (triggered input clock activation)
- `fmi3GetClock` (triggered output clock polling/consumption)
- `fmi3DoStep` early-return handling
- `fmi3EnterEventMode`
- `fmi3EvaluateDiscreteStates`
- `fmi3UpdateDiscreteStates`

As triggered clocks do not support the periodic clock interval/shift
APIs, the FMU will fail all calls to `fmi3Get/SetInterval*` and
`fmi3Get/SetShift*`, as not appropriate for triggered clocks.

As the activation of triggered input clocks is up to the environment,
`fmi3sim` reads it from the input file: a column named after the clock
holds `1` at the times the clock is to be activated and `0` otherwise,
see [`tests/triggers.csv`](../tests/triggers.csv). The activations of
both clocks are recorded in the same way in the output file, which makes
the round trip from the input clock to the output clock directly
visible.

#### Countdown Clocks

- **Test FMU:** [`CountdownPartitionTest`](../CountdownPartitionTest/README.md)
- **New concepts:** Countdown (aperiodic) input clocks, interval
  qualifiers
- **Validation:** Querying of countdown intervals, scheduling and
  activation of countdown clocks by the importer.
- **Reference:** `fmi3sim -m event -i countdown.csv`, tests
  `CountdownPartitionTestDiscreteStates`,
  `CountdownPartitionTestSim-*` and
  `CountdownPartitionTestSim-countdown-*`

This step adds countdown clocks, which allow an FMU to schedule the
activation of one of its own model partitions at a time it determines
itself, e.g. some time after an event, without having to return early or
request event handling. The FMU is based on `TriggeredPartitionTest`,
but `Partition2Clock` is an input clock with `intervalVariability`
`countdown`: whenever `Partition1Clock` is deactivated, the FMU starts a
countdown of 0.02 s for `Partition2Clock`, restarting it if partition 1
is triggered again before the countdown expires. `Partition2Output`,
clocked by `Partition2Clock`, outputs the value of `Partition1Input` at
the time `Partition2Clock` ticks.

The importer is responsible for the scheduling of countdown clocks:

- It has to call `fmi3GetIntervalDecimal` (or `fmi3GetIntervalFraction`)
  for every countdown clock in initialization mode, and in every event
  mode after `fmi3UpdateDiscreteStates`.
- The qualifier `fmi3IntervalChanged` (re)starts the countdown, which
  expires `interval` seconds after the current time, i.e. it is relative
  to the time of the event mode, unlike the interval of a periodic
  clock. The FMU reports a new countdown with `fmi3IntervalChanged` only
  once, and then with `fmi3IntervalUnchanged` until the clock ticks.
  `fmi3IntervalNotYetKnown` signals that no countdown is pending, which
  is the case directly after the clock ticked.
- The importer must step exactly up to the expiry of the countdown and
  activate the clock with `fmi3SetClock` in the event mode at that time,
  neither earlier, nor later. A countdown of zero activates the clock in
  the same event mode, so the importer has to iterate the event mode
  until no further countdown expires.

The FMU logs warnings if the importer steps past the expiry of the
countdown or activates `Partition2Clock` at any other time, and, as
`Partition2Clock` is an input clock, rejects `fmi3GetClock` for it. The
simulator tests check the activation times and the values of
`Partition2Output`, including restarted countdowns, steps that do not
hit the expiry, countdowns that are very short compared to the step
size, and communication points just before the expiry, at which the
clock must not yet be activated.

This encompasses the following additional API calls and behaviors:

- `fmi3GetIntervalDecimal` (countdown and qualifier query in
  initialization and event mode)
- `fmi3SetClock` (activation of the countdown clock on expiry)
- `fmi3EvaluateDiscreteStates`
- `fmi3UpdateDiscreteStates`
- variable communication step sizes, in order to hit the expiry exactly

### Phase 2b: Data Type Support

#### All data-types

- **Test FMU:** [`SimpleVariableTest`](../SimpleVariableTest/README.md)
- **New concepts:** Support for all scalar data types of FMI 3.0,
  including floating-point, integer, boolean, enumeration, string, and
  binary data types.
- **Validation:** Ensure parsing and handling of scalar variables with
  differing causalities and variabilites for all FMI 3.0 data types
  works, and memory management is consistent with FMI 3.0 specification.
- **Reference:** `fmi3sim -i strings.csv`, test
  `SimpleVariableTestSim-strings`

This step validates comprehensive scalar type support for co-simulation
data exchange. The FMU exposes scalar variables for boolean, integer,
floating-point, string, and binary types with mixed causality and
variability (`input`, `output`, `parameter`, `calculatedParameter`,
`constant`, and one `independent` time variable).

From an implementation perspective, the key objective is robust handling
of all typed getter/setter entry points, including type-specific memory
ownership semantics for `String` and `Binary`. The FMU performs
type-consistent calculated-parameter and output updates for all
supported scalar types and can therefore be used to validate both
transport and semantics:

- boolean logic (`XOR`),
- numeric multiplication,
- string concatenation,
- binary byte-wise transformations (including variable-size payloads).

This step also validates that unsupported features remain explicitly
guarded (for example clocks and event-mode APIs in this FMU), so
importers can distinguish unsupported capability from data exchange
failures.

This encompasses the following additional API calls:

- `fmi3GetFloat64`, `fmi3SetFloat64`
- `fmi3GetFloat32`, `fmi3SetFloat32`
- `fmi3GetUInt64`, `fmi3SetUInt64`
- `fmi3GetInt64`, `fmi3SetInt64`
- `fmi3GetUInt32`, `fmi3SetUInt32`
- `fmi3GetInt32`, `fmi3SetInt32`
- `fmi3GetUInt16`, `fmi3SetUInt16`
- `fmi3GetInt16`, `fmi3SetInt16`
- `fmi3GetUInt8`, `fmi3SetUInt8`
- `fmi3GetInt8`, `fmi3SetInt8`
- `fmi3GetBoolean`, `fmi3SetBoolean`
- `fmi3GetString`, `fmi3SetString`
- `fmi3GetBinary`, `fmi3SetBinary`

#### Fixed-Size Arrays

- **Test FMU:** [`SimpleArrayTest`](../SimpleArrayTest/README.md)
- **New concepts:** Support for multi-dimensional fixed-size array
  variables
- **Validation:** Ensure parsing and handling of multi-dimensional
  fixed-size arrays for all FMI 3.0 data types.
- **Reference:** `fmi3sim -i binary_array.csv`, test
  `SimpleArrayTestSim-binary`

This step extends scalar-type support to fixed-size multidimensional
arrays. In this FMU, variables are declared as `2x3` arrays across all
supported base data types. The importer must flatten/unflatten array
payloads consistently with FMI value ordering and pass the correct total
element counts per value reference.

The implementation is especially useful for validating aggregated
read/write calls that include mixed variable references in one typed
accessor call. The FMU checks aggregate element counts (`nValues`) and
returns errors on mismatches, making array packing bugs easy to detect.

Like `SimpleVariableTest`, this FMU includes calculations across all
arrayed base types (element-wise boolean/numeric/string/binary logic),
which validates that type semantics are preserved when moving from
scalar variables to multidimensional arrays.

`fmi3sim` maps array elements to separate CSV columns named
`<variable>[<index>]`, with the index counting over the flattened array
in FMI value order, which allows comparing array results element by
element.

This encompasses the following additional API calls (array payload form
of the same typed interfaces):

- `fmi3GetFloat64`, `fmi3SetFloat64`
- `fmi3GetFloat32`, `fmi3SetFloat32`
- `fmi3GetUInt64`, `fmi3SetUInt64`
- `fmi3GetInt64`, `fmi3SetInt64`
- `fmi3GetUInt32`, `fmi3SetUInt32`
- `fmi3GetInt32`, `fmi3SetInt32`
- `fmi3GetUInt16`, `fmi3SetUInt16`
- `fmi3GetInt16`, `fmi3SetInt16`
- `fmi3GetUInt8`, `fmi3SetUInt8`
- `fmi3GetInt8`, `fmi3SetInt8`
- `fmi3GetBoolean`, `fmi3SetBoolean`
- `fmi3GetString`, `fmi3SetString`
- `fmi3GetBinary`, `fmi3SetBinary`

#### Dynamic Arrays

- **Test FMU:** [`DynamicArrayTest`](../DynamicArrayTest/README.md)
- **New concepts:** Resizable multi-dimensional arrays,
  (re-)configuration mode
- **Validation:** Ensure parsing and handling of dynamically resizable
  multi-dimensional arrays, including (re-)configuration mode.
- **Reference:** `fmi3sim` only simulates this FMU with the default
  dimensions, as it does not support changing structural parameters.

This step introduces structural parameters and dynamic dimensions.
`XSize` and `YSize` are exposed as `UInt64` structural parameters, and
the `Float64` parameter/input/output arrays reference those dimensions
in the model description. Importers must therefore support dimension
binding via value references and adjust payload sizes whenever
dimensions change.

The expected lifecycle for resizing is:

1. Enter configuration mode with `fmi3EnterConfigurationMode`.
2. Set structural parameters (`XSize`, `YSize`) via `fmi3SetUInt64`.
3. Exit configuration mode with `fmi3ExitConfigurationMode`.

The FMU enforces this contract by rejecting structural parameter
updates outside configuration mode and by reallocating internal arrays
on `fmi3ExitConfigurationMode`. This makes it suitable for validating
both importer mode-state handling and variable-size data exchange.

This FMU intentionally keeps dynamic arrays focused on `Float64`
variables and structural `UInt64` dimensions, while other type-specific
accessors are present but expected to return an error.

This encompasses the following additional API calls:

- `fmi3EnterConfigurationMode`
- `fmi3ExitConfigurationMode`
- `fmi3GetUInt64`, `fmi3SetUInt64` (structural parameters)
- `fmi3GetFloat64`, `fmi3SetFloat64` (dimension-dependent payloads)

### Phase 3: vECUs and layered standards

Once the relevant FMI 3.0 feature support of phases 2a and 2b have been
implemented, support for the layered standards that enable network
communication (FMI-LS-BUS), XCP/A2L calibration access (FMI-LS-XCP), or
provide better support for structured variable description (Lookup
tables, FMI-LS-STRUCT) can be implemented on top of the base layers.

The major feature that both FMI-LS-BUS and FMI-LS-STRUCT rely on to
provide the additional information needed is FMI 3.0 terminals. This
is a feature that can be ignored for runtime semantics at all times, as
the information terminals provide are only relevant for setting up
connections between FMUs (or the FMU and its simulation environment), or
configuring useful simulation behavior. However once this is performed,
the actual runtime interaction with the FMU does not take terminals into
account, as they are a purely informational concept of grouping
variables into sets of interelated variables and providing additional
information on those sets in terms of connection semantics and other
aspects.

#### FMI-LS-STRUCT

- **Test FMU:** [`TCU30Base`](../../VECUDemoFMUs/TCU30Base/README.md)
- **New concepts:** FMI-LS-STRUCT for lookup tables
- **Validation:** Parse FMI-LS-STRUCT defined terminal information to
  provide better editor support for lookup table parameters.

The example FMU can be compiled in any of its variants, as all variants
provide FMI-LS-STRUCT compatible terminal information for the lookup
tables.

This step validates importer support for terminal-driven structuring of
parameter sets, especially lookup-table parameters that are represented
as domain/codomain groups. In the TCU30Base FMU, this information is
provided via `terminalsAndIcons-struct.xml` and grouped into map
terminals such as `Lk_1stGear`, `Lk_2ndGear`, ..., `Lk_Unlock`.

The corresponding variables in `modelDescription` are dynamic arrays
with structural parameters (row/column sizes) and tunable table data.
This means editors and import tools can use terminal metadata for
semantic grouping while runtime remains based on standard FMI variable
access.

From an implementation perspective, this phase is primarily about:

- parsing `terminalsAndIcons.xml` and preserving terminal hierarchy,
  matching rules, and variable member mappings,
- mapping terminal groups to UI/editor workflows for calibration
  parameters,
- keeping runtime behavior independent of terminal processing (terminals
  are descriptive metadata, not executable semantics).

The FMU demonstrates this alongside dynamic-array support, including:

- `fmi3EnterConfigurationMode`
- `fmi3ExitConfigurationMode`
- `fmi3GetUInt64` / `fmi3SetUInt64` for structural dimensions
- `fmi3GetFloat64` / `fmi3SetFloat64` for table payloads

#### FMI-LS-BUS High-Cut

- **Test FMU:** [`TCU30Base`](../../VECUDemoFMUs/TCU30Base/README.md)
- **New concepts:** FMI-LS-BUS High-Cut interface description
- **Validation:** Ensure correct operation of FMI-LS-BUS High-Cut
  interface descriptions based on the underlying clocks and terminal
  information.

The example vECU has to be compiled with the `FMI_TIME_PARTITIONING`
CMake option enabled and the `FMI_LS_BUS_LOW` option disabled, thus
generating an FMU conforming to FMI-LS-BUS High-Cut.

This variant exposes a signal-oriented bus abstraction via terminals,
with explicit frame/pdu hierarchy and clocked scalar signal variables:

- `Powertrain.tcuSensors_Clock` + `Vehicle_speed`
- `Powertrain.ecuState_Clock` + `Driver_Accelerator`
- `Powertrain.tcuState_Clock` + `gear`, `lockup`

The runtime behavior is clock-partition based: importer-controlled clock
activation (`fmi3SetClock`) triggers partition processing, and discrete
state update deactivates clocks after processing. Clock timing is
defined via constant intervals/shifts in the model description (20 ms
cycle with 0/5/10 ms offsets).

Implementation focus for importers:

- parse and expose FMI-LS-BUS terminal structure from
  `terminalsAndIcons.xml` and layered-standard manifest,
- correctly schedule and activate input clocks,
- exchange clocked scalar values in sync with partition clocks,
- use event-mode APIs consistently for partition updates.

This phase exercises the following APIs on top of phase 2 support:

- `fmi3GetClock`
- `fmi3SetClock`
- `fmi3GetIntervalDecimal`
- `fmi3GetShiftDecimal`
- `fmi3EnterEventMode`
- `fmi3EvaluateDiscreteStates`
- `fmi3UpdateDiscreteStates`

#### FMI-LS-BUS Low-Cut

- **Test FMU:** [`TCU30Base`](../../VECUDemoFMUs/TCU30Base/README.md)
- **New concepts:** FMI-LS-BUS Low-Cut interface description
- **Validation:** Ensure correct operation of FMI-LS-BUS Low-Cut
  interface descriptions based on the underlying clocks and terminal
  information, as well as the binary message protocol used across the
  low-cut interface.

The example vECU has to be compiled with the `FMI_TIME_PARTITIONING`
CMake option enabled and the `FMI_LS_BUS_LOW` option enabled, thus
generating an FMU conforming to FMI-LS-BUS Low-Cut.

This variant switches from signal-level abstraction to frame-level
binary exchange. The FMU interface exposes:

- `PTCAN.Rx_Clock` + `PTCAN.Rx_Data` (input)
- `PTCAN.Tx_Clock` + `PTCAN.Tx_Data` (output)

At runtime, received binary CAN operations are parsed from
`PTCAN.Rx_Data` during RX-clock updates, mapped to internal signals
(`Vehicle_speed`, `Driver_Accelerator`), and output frames are generated
into `PTCAN.Tx_Data` on TX-clock updates. This directly validates the
combination of clock scheduling with binary payload transfer.

Implementation focus for importers:

- handle binary variable transport with clock synchronization,
- process frame-based bus payloads according to manifest/terminal
  metadata,
- ensure correct event-mode sequencing so received frames are consumed
  and transmit buffers are retrieved/cleared at the proper times.

This phase particularly exercises:

- `fmi3GetBinary` / `fmi3SetBinary`
- `fmi3GetClock` / `fmi3SetClock`
- `fmi3EnterEventMode`
- `fmi3UpdateDiscreteStates`
- `fmi3GetIntervalDecimal` / `fmi3GetShiftDecimal`

#### FMI-LS-XCP

- **Test FMU:** [`TCU30Base`](../../VECUDemoFMUs/TCU30Base/README.md)
- **New concepts:** FMI-LS-XCP with embedded XCP server
- **Validation:** Ensure minimal interoperability with XCP-based
  calibration tools through either manual or automatic configuration.

FMUs implementing FMI-LS-XCP carry with them information of how to
access internal parameters and variables for calibration and measurement
purposes through either XCP or direct memory access. They do this by
providing one or more embedded A2L files that describe the parameters
and variables that can be accessed, as well as the access mechanisms
(XCP, direct memory access), as well as XML configuration information
that describes how to enable/disable any XCP embedded server, its
default access port, and if and how to change that port (e.g. for
multi-instance or multi-FMU use cases).

Ensure compilation of the TCU30Base FMU enables the XCP support via the
`FMI_XCP_SERVER` CMake configuration setting, enabling additional
logging of the XCP server via `FMI_XCP_SERVER_DEBUG` and changing the
port of the XCP server via the `FMI_XCP_SERVER_PORT` setting.

Interaction with the normal operation of the FMU under different
execution schemes can be tested by compiling the FMU with and without
enabling `FMI_TIME_PARTITIONING` and `FMI_LS_BUS_LOW` settings.

The overall goal of implementation depends on the amount of XCP
integration that the importer is intended to provide:

- As a basic case, users can just manually use the information provided
  by FMI-LS-XCP to configure their calibration and measurement tool,
  without any support by the importer needed. In this case the testing
  provides assurance that there are not unintended interactions between
  the FMI-based runtime behavior and the XCP-based parallel data access.
- More advance support either automates the configuration and startup of
  calibration and measurement tools from the importer, or integrates
  calibration and measurement tools directly into the importer.

In TCU30Base, FMI-LS-XCP is enabled via `FMI_XCP_SERVER`, which adds an
embedded XCP server implementation and packages an XCP layered-standard
manifest plus generated A2L file in the FMU `extra` folder. The build
configuration also supports setting a dedicated XCP port and debug
logging.

Implementation focus for importers:

- discover FMI-LS-XCP metadata and packaged A2L definitions,
- support at least manual tool setup from provided metadata,
- optionally automate XCP connection setup (port, startup sequencing),
- validate coexistence of XCP access with normal FMI stepping/event
  execution.

Because XCP is orthogonal to signal/frame abstraction, testing should be
performed across both `FMI_TIME_PARTITIONING` variants (high-cut and
low-cut bus) and with time partitioning disabled, ensuring there are no
undesired interactions between runtime data exchange and concurrent XCP
measurement/calibration access.

## Overall implementation strategies for MBSE simulation platforms

The basic approach to follow for MBSE simulation platforms for
supporting FMI 3.0, and more advanced features of FMI 3.0 required for
e.g. advanced plant models and vECUs depends on the overall goals of
those platforms:

- At a minimum, basic support for FMI 3.0 is likely existential, as FMI
  3.0 is achieving ever broader adoption, remaining purely at 2.0
  support is likely untenable. Therefore support for basic FMI 3.0, as
  exemplified in phase 1 and relevant parts of phase 2b in terms of data
  type support  provides a minimum path.
- Based on this, advanced plant model support, e.g. for crank-shaft and
  other timing related models, should provide key benefits for general
  use, and thus at least some steps from phase 2a in terms of enhanced
  co-simulation support are likely beneficial. This also provides a
  better basis for the integration of vECUs or advanced controller
  models, thus should be of universal appeal.
- For full-blown vECU support, multiple approaches seem reasonable:
  - If support for vECUs is seen as essential for a given MBSE
    simulation platform, then following the relevant steps of phase 2
    (clocks and binary variable support), in combination with phase 3
    provides first tier support for vECUs directly in the platform.
  - Alternatively, vECUs can be integrated into an overall simulation by
    packaging them into an FMU that appears as a normal controller model
    to the outside, while keeping all the complexity of full-blown vECU
    and bus-simulation support inside that FMU. Using tools that provide
    this service, the integration into the overall MBSE platform can be
    undertaken with much less vECU-specific support inside this
    platform, either as a temporary stop-gap solution, or - depending on
    priorities - as a permanent solution approach.
  - A third option is the co-simulation on platform level between an
    MBSE simulator and a vECU-specialized simulator, either using FMU
    stubs for co-simulation integration, or using a custom co-simulation integration.

The following diagrams provide the alternative architectures resulting
from the different implementation approaches for a simulation of two
plant models and two vECUs with CAN bus communication (connections
between plant models are not shown for simplicity):

**Fully integrated vECU support:**

```mermaid
architecture-beta
    group mbse(cloud)[MBSE Simulator]

    service plant1(database)[Plant Model 1] in mbse
    service plant2(database)[Plant Model 2] in mbse
    service vECU1(server)[vECU 1] in mbse
    service vECU2(server)[vECU 2] in mbse
    service canbus(internet)[CAN BUS] in mbse

    plant1:B -- T:vECU1
    plant2:B -- T:vECU2
    vECU2:L -- R:canbus
    vECU1:R -- L:canbus
```

**vECU support via FMU encapsulation:**

```mermaid
architecture-beta
    group mbse(cloud)[MBSE Simulator]
    group vecu(cloud)[vECU Simulator] in mbse

    service plant1(database)[Plant Model 1] in mbse
    service plant2(database)[Plant Model 2] in mbse
    service vECU1(server)[vECU 1] in vecu
    service vECU2(server)[vECU 2] in vecu
    service canbus(internet)[CAN BUS] in vecu

    plant1:B -- T:vECU1
    plant2:B -- T:vECU2
    vECU2:L -- R:canbus
    vECU1:R -- L:canbus
```

**vECU support via vECU simulator co-simulation:**

```mermaid
architecture-beta
    group mbse(cloud)[MBSE Simulator]
    group vecu(cloud)[vECU Simulator]

    service plant1(database)[Plant Model 1] in mbse
    service plant2(database)[Plant Model 2] in mbse
    service vECU1(server)[vECU 1] in vecu
    service vECU2(server)[vECU 2] in vecu
    service canbus(internet)[CAN BUS] in vecu

    plant1:B -- T:vECU1
    plant2:B -- T:vECU2
    vECU2:L -- R:canbus
    vECU1:R -- L:canbus
```

The following diagram summarizes these alternative implementation
strategies for full-blown vECU support in MBSE simulation platforms
concentrating on the MBSE simulation platform choices:

```mermaid
flowchart TD
  A[Full-Blown vECU Support Needed] --> B{Integration strategy?}
  B --> C[Direct vECU FMU support in MBSE platform]
  B --> D[Encapsulate vECU FMUs into a packaging FMU or vECU co-simulation]

  C --> C1[Implement phase 2 clocks and binary handling]
  C1 --> C2[Implement phase 3 layered standards]
  C2 --> C3[Native import and runtime of vECU FMUs]

  D --> D1[Optional: Implement phase 2 clocks]
  D1 --> E{Packaging into FMU or custom co-simulation?}
  E --> F[Use vECU-capable packaging tool]
  E --> G[Use vECU-capable co-simulation tool]
  F --> F1[Build integration FMU containing vECU FMUs]
  F1 --> F2[Import packaged FMU as regular controller FMU]
  F2 --> F3[Keep vECU/bus complexity inside packaged FMU]
  G --> G1[Build co-simulation setup/bridge]
  G1 --> G2[Setup vECU co-simulation using vECUs]
  G2 --> G3[Keep vECU/bus complexity inside vECU simulator]
```

For the encapsulation/co-simulation approach, the necessary functionalities in
the MBSE platform can be selected based on needs: Ideally, support for
at least clock-based co-simulation should be present, as that will
enable high-precision snychronisation across the toolchain. However even
pure co-simulation support can be sufficient, if only very rough
synchronisation and/or small step sizes are sufficient to reach intended
fidelity levels.

Platforms that are currently providing or are planning to provide full
vECU FMU support, and which can be used for side-by-side testing
purposes when implementing vECU support include:

- Akkodis PROVEtech:RE
- Altair Twin Activate
- AVL Model.CONNECT
- dSPACE VEOS
- PMSF FMI Bench
- Synopsys Silver
- tracetronic ecu.test
- Vector SIL Kit FMU Importer

Platforms that are currently providing or are planning to provide vECU
export and packaging of vECUs into FMUs include:

- Altair Twin Activate
- AVL Model.CONNECT
- dSPACE SystemDesk
- PMSF FMI Bench
- Synopsys Silver
- Vector vVIRTUALtarget

Support for FMI-LS-BUS High-Cut, i.e. signal-based, clocked
communication is also available in common FMI 3.0 supporting
implementations, like

- MATLAB Simulink (2025b)
- Dymola 2026
- Keysight SimulationX

## Overall implementation strategies for SW development platforms

The basic approach for SW development platforms differs from MBSE
platforms in one key aspect: these platforms typically own the software
artifacts and scheduling semantics that should eventually execute on
ECU targets. Therefore FMI 3.0 support should not only focus on FMU
import, but on a complete round-trip between software design,
vECU export, and closed-loop validation with plant models.

As with MBSE platforms, the concrete implementation path depends on the
product goals:

- At a minimum, robust FMI 3.0 co-simulation import/export support
  should be available, including data type support from phase 2b, so
  generated controller/vECU FMUs can be exchanged without feature loss.
- For realistic software-in-the-loop and virtual integration, phase 2a
  features (event mode, early return, clocks) should be treated as core
  capabilities, not optional add-ons, because software task activation
  and bus communication are fundamentally event and clock driven.
- For communication-centric vECUs, support should extend to phase 3
  layered standards (in particular FMI-LS-BUS high-cut and low-cut)
  to preserve software-visible communication semantics in FMU form.

### Strategy A: Native vECU FMU generation from SW development models

In this strategy, the SW development platform directly exports an FMI
3.0 co-simulation FMU that contains generated executable code,
task/partition scheduling, and communication interfaces.

Implementation focus:

- map software tasks/runnables to FMI 3.0 partitions and clocks,
- expose software-relevant I/O either as signal-level (high-cut) or
  frame-level binary (low-cut) interfaces,
- preserve initialization/calibration parameters and, where needed,
  structural parameters,
- ensure that generated code and FMU runtime share identical timing and
  state-machine behavior.

This approach provides the strongest traceability from software model to
simulation artifact, and is usually preferred when the SW platform is
already the source of truth for task and communication architecture.

### Strategy B: vECU FMU integration into SW platform simulations

In this strategy, the SW platform acts as the primary simulation host
and imports one or more vECU FMUs (from internal or third-party tools),
integrating them with software components and test harnesses.

Implementation focus:

- deterministic orchestration of multiple imported FMUs,
- strict event-mode handling around software-triggered events,
- clock-aligned data exchange between platform-native components and
  imported FMUs,
- reproducible logging and trace correlation across platform and FMUs.

This approach is valuable when software architecture exploration and
test automation remain in one platform, while vECU generation may come
from multiple tools.

### Strategy C: Integrating advanced plant models with event and clock semantics

When SW platform simulations include advanced plant models (for example
drivetrain, power electronics, or communication-stack timing models),
event-based co-simulation and clocks should be used as primary
coordination mechanisms.

Recommended integration pattern:

1. Use periodic clocks for deterministic cyclic software activities
   (for example 1 ms, 5 ms, 10 ms tasks).
2. Use aperiodic clocks (changing or countdown clocks) for execution or
   communication activities with varying timing aspects (e.g. frame
   transmission when pre-predicted by the FMU).
3. Use triggered clocks and early return for asynchronous events
   (interrupt-like behavior, frame arrivals, threshold crossings).
4. Use event mode as the only place for discrete scheduling decisions,
   and avoid hidden scheduler state transitions in step mode.
5. Use binary transport for frame-level buses where payload boundaries
   and serialization are relevant for software behavior.

This pattern prevents loss of causality and timing intent when software
and plant models operate at different internal rates.

The following diagram summarizes architecture choices for SW development
platforms combining software models, vECUs, and advanced plants:

```mermaid
flowchart TD
  A[SW Development Platform] --> B{Primary usage?}

  B --> C[Generate native vECU FMUs]
  C --> C1[Map runnables to FMI 3.0 clocks/partitions]
  C1 --> C2[Export High-Cut or Low-Cut interfaces]
  C2 --> C3[Use FMUs in platform-internal and external simulations]

  B --> D[Import and orchestrate vECU FMUs]
  D --> D1[Implement deterministic clock/event scheduler]
  D1 --> D2[Integrate SW components with imported FMUs]
  D2 --> D3[Run SIL/HIL-style regression scenarios]

  B --> E[Co-simulate with advanced plant FMUs]
  E --> E1[Use periodic and triggered clocks]
  E1 --> E2[Use early return for asynchronous events]
  E2 --> E3[Validate timing-sensitive closed-loop behavior]
```

### Lingua Franca for communication timing design and implementation

Lingua Franca (LF) can be used as an executable timing specification
for communication and scheduling behavior before committing to a
concrete generated-code and FMU packaging chain.

#### Role of LF in the workflow

- Define communication topology (reactors, ports, logical connections).
- Define timing contracts (logical time, periods, offsets, deadlines,
  and event reactions).
- Define causality and precedence explicitly, avoiding implicit
  scheduler assumptions.

In practice, LF serves as a precise source for communication timing,
while the SW development platform provides production-oriented code
generation, calibration integration, and ECU-specific build tooling.

#### Transition from LF definitions to FMI 3.0 executable vECUs

A practical transition path is:

1. Model communication scheduling and timing in LF and execute LF
   simulation runs to stabilize task/frame timing.
2. Derive or generate software scheduling artifacts from LF (task
   periods, offsets, trigger conditions, communication sequencing).
3. Implement these artifacts in the SW platform code generation flow
   (runnables, communication stack, scheduler configuration).
4. Generate executable code and wrap it as FMI 3.0 co-simulation vECU
   FMUs with matching clocks and event behavior.
5. Validate that FMU-level clock/event traces match LF timing
   definitions under representative load and event scenarios, including
   realistic or worst-case bus simulation, to ensure robustness against
   real-world worst-case scenarios.

Key consistency rules during wrapping:

- LF periodic reactions map in the ideal case to periodic FMI clocks
  with equivalent interval and shift values.
- LF event-triggered reactions map to triggered clocks and event-mode
  transitions.
- LF communication actions that are payload-sensitive map to binary
  variables and explicit frame timing.

#### Short worked example: LF schedule to FMI 3.0 vECU behavior

Assume the communication timing is first defined in LF as follows:

```lf
main reactor VehicleControl {
  timer task10ms(offset: 0 msec, period: 10 msec)
  timer task20ms(offset: 5 msec, period: 20 msec)
  input canRx: frame
  output canTx: frame

  reaction(task10ms) -> canTx {=
    // prepare periodic status frame
  =}

  reaction(canRx) {=
    // update controller state on frame arrival
  =}

  reaction(task20ms) {=
    // slower supervisory control
  =}
}
```

A consistent FMI 3.0 vECU mapping is:

- `task10ms` -> periodic clock `Ctl10msClock` with `intervalDecimal=0.01`
  and `shiftDecimal=0.0`.
- `task20ms` -> periodic clock `Ctl20msClock` with `intervalDecimal=0.02`
  and `shiftDecimal=0.005`.
- `canRx` arrival -> triggered input clock `CanRxClock` plus binary input
  `CanRxData`.
- `canTx` emission -> triggered output clock `CanTxClock` plus binary
  output `CanTxData`.

In idealized co-simulation, expected scheduler behavior is:

1. At $t=0.000$, `Ctl10msClock` activates and the status-frame reaction is
   executed.
2. At $t=0.005$, `Ctl20msClock` activates and supervisory reaction is
   executed.
3. At asynchronous frame arrival $t=t_a$, `CanRxClock` is set,
   `fmi3DoStep` returns with event handling, and the `canRx` reaction is
   processed in event mode.
4. If transmission is produced, `CanTxClock` is signaled and
   `CanTxData` becomes available for retrieval.

The simulation can be moved from this idealized level to a more
realistic level by changing the periodic clocks to either aperiodic or
triggered clocks, thus reproducing some scheduling jitter as expected
during realisation in actual hardware.

Validation then compares LF reference trace and FMU trace on three
checks:

- periodic activations satisfy configured jitter bounds,
- ordering is preserved (`canRx` reaction precedes dependent outputs),
- each `CanTxClock` activation has exactly one matching `CanTxData`
  payload update.

#### Short worked example: pure High-Cut signal scheduling

For a pure High-Cut setup, communication remains signal-based and no
binary frame payload variables are used.

Assume LF defines two periodic communication reactions:

- 10 ms input-sampling reaction for `VehicleSpeed` and
  `DriverAccelerator`.
- 10 ms output reaction for `GearCmd` and `LockupCmd` with fixed
  reaction ordering after input sampling.

A consistent FMI 3.0 High-Cut mapping is:

- one periodic input clock `SensorsClock` for sampled input signals,
- one periodic output clock `ActuatorsClock` with the same period but a
  deterministic phase shift (for example 1 ms) to preserve ordering,
- clocked scalar variables for all exchanged signals.

Expected runtime sequence per major cycle is:

1. At cycle start, `SensorsClock` activates and input signals are
   consumed.
2. Discrete update computes control state in event mode.
3. At the configured phase offset, `ActuatorsClock` activates and
   output signals are produced.

Validation against LF then checks:

- all signal updates occur only on their assigned clock activations,
- actuator outputs never precede same-cycle sensor sampling,
- phase relation between `SensorsClock` and `ActuatorsClock` stays
  within tolerance across the full simulation horizon.

#### Using LF to validate FMI 3.0 vECU communication scheduling

LF definitions can be used as a reference model for schedule
conformance testing of generated vECU FMUs:

- Generate expected timing traces from LF (activation times, ordering,
  communication deadlines).
- Capture observed FMI traces from FMU logs (`fmi3DoStep`, early
  return, event mode entry/exit, clock activation and consumption).
- Compare LF expected vs. FMI observed traces for:
  - activation jitter bounds,
  - reaction/order preservation,
  - deadline misses,
  - causality violations at communication boundaries.

If mismatch appears, the correction loop should first inspect mapping
rules (LF to scheduler configuration), then generated software
configuration, and only afterwards FMU wrapping/runtime behavior.

This LF-guided validation approach provides a disciplined path from
timing architecture intent to executable FMI 3.0 artifacts and enables
regression testing when software scheduling, plant models, or
communication stacks evolve.

#### VECUDemoFMUs example generation scripting

The companion VECUDemoFMUs repository includes a Python generator that
demonstrates turning an LF description into a standalone FMI 3.0
high-cut project. It parses a deliberately limited, flat C-target LF
subset: one instance per reactor type, scalar `double` and fixed-size
`double` arrays, numeric state, startup and input-triggered reactions,
and periodic timers whose reactions publish outputs. It reuses the C
preamble and reaction bodies as trusted C code, so it does not require
an LF compiler; it is an example generator, not a general-purpose LF
toolchain.

From that input, the script generates per-reactor FMU sources and
metadata, including clocked signal variables, FMI-LS-BUS terminals and
manifest, and an SSP system structure that wires clocks and signals
according to the LF composition. The optional `--build` step configures
and builds the generated CMake project and packages the FMUs. The
generated output is disposable: change the LF input or generator
templates, then regenerate. In the example, the
`HydraulicsAndGearSets` reactor is only a voltage sink; it does not
implement the transmission plant dynamics.

#### Plant model integration

The LF composition can describe the plant's location and interface
without implementing its dynamics. There are two practical ways to
connect an actual plant-model FMU:

1. **Generate reactor FMUs, then substitute the plant FMU.** Generate
   FMUs for the LF reactors, including the plant placeholder, and use
   the real plant-model FMU in place of that placeholder when assembling
   the SSP or other composition. This keeps the controller and
   communication logic on the same LF-to-FMU generation path and lets
   the plant model be developed and validated independently. However,
   substitution is only safe when the replacement matches the
   placeholder's interface: variable names and types, array dimensions,
   units, clocks, and bus terminal/member mappings must agree. Any
   packaging step that patches generated output is also vulnerable to
   being lost on regeneration, so the substitution and compatibility
   checks need to be automated and kept outside disposable generated
   files.

2. **Have an LF reactor load the plant FMU at runtime.** Keep a
   plant-model placeholder in the LF architecture, but have generated
   integration code instantiate and drive the actual FMU on behalf of
   that reactor. LF remains the source of the system composition and
   scheduling, while the plant implementation stays a separate FMU
   that can be replaced without editing generated reactor behavior.
   This avoids post-generation substitution, but requires the LF
   runtime or generated wrapper to handle FMU lifecycle, variable
   mapping, stepping and event/clock semantics, error reporting, and
   binary/dependency packaging. Those responsibilities are
   particularly important for deterministic execution and portable
   builds.

Both approaches can work, but manual replacement couples integration
to packaging conventions, while runtime loading needs explicit support
in the generated code and runtime. Built-in FMI import and integration
support in LF-based toolchains would make the model boundary a normal
part of software development: developers could declare FMU interfaces
alongside reactors, build reproducible compositions, run them in local
tests and CI, and deploy the same composition without maintaining
hand-patched generated artifacts or bespoke wrappers. Such support
should make interface and scheduling compatibility visible and
testable, rather than treating an FMU as an opaque file copied into a
package.
