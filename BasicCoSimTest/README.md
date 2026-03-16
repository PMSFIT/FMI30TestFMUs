Basic Co-Simulation Test FMU
============================

This example FMU demonstrates a basic FMI 3.0 co-simulation model
without event mode and without early return, using only scalar `Float64`
variables.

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
