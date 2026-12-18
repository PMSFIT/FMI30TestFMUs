Triggered Partition Test FMU using FMI 3.0 Variable Types
=========================================================

This example FMU demonstrates a focused FMI 3.0 co-simulation model
with only `Float64` variables and triggered `Clock` variables.

Compared to `SimpleVariableTest`, this FMU additionally defines two
clock-based partitions. The first partition has one `Float64`
input and one `Float64` output, the other just provides a triggered
output clock:

- `Partition1Clock` is an input clock that triggers partition1.
- `Partition2Clock` is an output clock that is triggered by the FMU
  at a constant offset after `Partition1Clock` is triggered. When
  early returning is allowed, the FMU may return early to indicate
  activation of `Partition2Clock` at the scheduled time, otherwise
  event mode is requested at the end of the current communication
  step.

The partition outputs are updated in event mode based on the triggered
clock activations. `fmi3UpdateDiscreteStates` evaluates the active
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
- `Partition1Input`, `Partition1Output`

`Float64CalculatedParameter` is computed as:

- `Float64Parameter * Float64Constant`

`Float64Output` is computed as:

- `Float64Parameter * Float64Input`

Partition outputs are computed as:

- `Partition1Output = 2 * Partition1Input`
