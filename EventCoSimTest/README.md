Event Co-Simulation Test FMU using FMI 3.0 Variable Types
==========================================================

This example FMU demonstrates a focused FMI 3.0 co-simulation model
with event mode and early return, using only scalar `Float64` variables
and no clock variables.

In order to compile the sample FMU the build process can be started
normaly via CMake (no further requirements have to be fulfilled).

In order to test the proper functioning of the FMU, it is advisable
to switch on either `PUBLIC_LOGGING` (which logs via the standard FMI
logging callback), and/or `PRIVATE_LOGGING` (which logs to a fixed
file without interaction with the host implementation). If very
fine-grained logging of actual FMI API calls is wanted, the flag
`VERBOSE_FMI_LOGGING` can be switched on.

The FMU provides these scalar variables:

- `Time` (independent)
- `Float64Input`, `Float64Output`, `Float64Constant`, `Float64Parameter`,
  `Float64CalculatedParameter`

`Float64CalculatedParameter` is computed as:

- `Float64Parameter * Float64Constant`

`Float64Output` is computed as:

- `Float64Parameter * Float64Input`

Internally, events are scheduled every 20ms. When `earlyReturnAllowed=true`,
`fmi3DoStep` returns early for these events with `earlyReturn=true` and
`eventHandlingNeeded=true`, unless the event falls on the end of the
current communication step, when it returns normally with
`eventHandlingNeeded=true`. The importer can then process event mode
with `fmi3EvaluateDiscreteStates` / `fmi3UpdateDiscreteStates` and
continue in step mode.

When `earlyReturnAllowed=false`, `fmi3DoStep` always returns normally,
indicating necessary event handling with `eventHandlingNeeded=true`,
and predicting events beforehand with `nextEventTimeDefined=true`.
