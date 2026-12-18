Countdown Partition Test FMU using FMI 3.0 Variable Types
=========================================================

This example FMU demonstrates a focused FMI 3.0 co-simulation model
with only `Float64` variables and `Clock` variables, showing the use
of countdown clocks.

It is based on `TriggeredPartitionTest`, but replaces the triggered
output clock `Partition2Clock` with a countdown clock.  The first
partition has one `Float64` input and one `Float64` output, the second
partition, driven by the countdown clock, has one `Float64` output:

- `Partition1Clock` is a triggered input clock that triggers partition1.
- `Partition2Clock` is an input clock with `intervalVariability`
  `countdown`.  Whenever `Partition1Clock` is deactivated in event mode,
  the FMU starts a countdown of a constant 0.02 s for `Partition2Clock`.
  The importer learns about the countdown by calling
  `fmi3GetIntervalDecimal` for `Partition2Clock` in event mode, which
  returns the time remaining until the clock ticks together with the
  qualifier `fmi3IntervalChanged` once for every new countdown,
  `fmi3IntervalUnchanged` while the countdown is pending, and
  `fmi3IntervalNotYetKnown` if no countdown is pending.  The importer
  then has to activate `Partition2Clock` via `fmi3SetClock` in event
  mode when the countdown has expired.  If partition1 is triggered
  again before that, the countdown is restarted.
- `Partition2Output` is clocked by `Partition2Clock` and outputs the
  value of `Partition1Input` at the time `Partition2Clock` ticks, i.e.
  the value set at the last activation of `Partition1Clock`.

In contrast to `TriggeredPartitionTest` the FMU therefore never needs to
return early or to request event handling: the importer schedules the
activation of `Partition2Clock` itself.  The FMU logs a warning if the
importer steps past the tick of `Partition2Clock`, or activates it at
any other time.

The partition outputs are updated in event mode based on the clock
activations. `fmi3UpdateDiscreteStates` evaluates the active
partitions even if `fmi3EvaluateDiscreteStates` was not called first.

In order to compile the sample FMU the build process can be started
normaly via CMake (no further requirements have to be fulfilled).

In order to test the proper functioning of the FMU, it is advisable
to switch on either `PUBLIC_LOGGING` (which logs via the standard FMI
logging callback), and/or `PRIVATE_LOGGING` (which logs to a fixed
file without interaction with the host implementation).  If very
fine-grained logging of actual FMI API calls is wanted, the flag
`VERBOSE_FMI_LOGGING` can be switched on.

The FMU provides only these non-clock scalar variables:

- `Time` (independent)
- `Float64Input`, `Float64Output`, `Float64Constant`, `Float64Parameter`,
  `Float64CalculatedParameter`
- `Partition1Input`, `Partition1Output`, `Partition2Output`

`Float64CalculatedParameter` is computed as:

- `Float64Parameter * Float64Constant`

`Float64Output` is computed as:

- `Float64Parameter * Float64Input`

Partition outputs are computed as:

- `Partition1Output = 2 * Partition1Input`
- `Partition2Output = Partition1Input` (at the tick of `Partition2Clock`)
