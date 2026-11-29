Clocked Partition Test FMU using FMI 3.0 Variable Types
=======================================================

This example FMU demonstrates a focused FMI 3.0 co-simulation model
with only `Float64` variables and periodic `Clock` variables.

Compared to `SimpleVariableTest`, this FMU additionally defines two
periodic clock-based partitions. Each partition has one `Float64`
input and one `Float64` output:

- `Partition1Clock` with `Partition1Input` and `Partition1Output`
- `Partition2Clock` with `Partition2Input` and `Partition2Output`

In event mode, active partition outputs are evaluated by
`fmi3EvaluateDiscreteStates` and by `fmi3UpdateDiscreteStates` before
the clocks are deactivated. Calling `fmi3EvaluateDiscreteStates` first
is optional.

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
- `Partition2Input`, `Partition2Output`

`Float64CalculatedParameter` is computed as:

- `Float64Parameter * Float64Constant`

`Float64Output` is computed as:

- `Float64Parameter * Float64Input`

Partition outputs are computed as:

- `Partition1Output = 2 * Partition1Input`
- `Partition2Output = 3 * Partition2Input`
