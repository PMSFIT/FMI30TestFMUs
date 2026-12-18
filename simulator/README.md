FMI 3.0 Test FMU Simulator
==========================

`fmi3sim` is a small command line co-simulation master that runs a single
FMI 3.0 Co-Simulation FMU, such as the test FMUs of this repository, and
optionally records its outputs and clock activations to a CSV file.

It supports

* basic co-simulation,
* event mode co-simulation, with and without early return,
* periodic input clocks, with constant, fixed or tunable intervals, which are
  activated by the simulator,
* countdown input clocks, which are activated by the simulator when the
  countdown reported by the FMU expires,
* triggered input clocks, which are activated from an input file, and
* output clocks, whose activations are recorded.

It is built as part of the normal build unless the `WITH_SIMULATOR` option is
switched off, and it has no dependencies beyond a C compiler: the FMU archive,
the model description and the FMI 3.0 interface are all handled by the sources
in this directory.

Usage
-----

```bash
$ fmi3sim [options] <fmu>
```

| Option | Meaning |
| ------ | ------- |
| `-o, --output FILE` | record the outputs and clock activations of the FMU to `FILE` as CSV |
| `-i, --input FILE` | read input values and triggered input clock activations from the CSV file `FILE` |
| `-m, --mode MODE` | co-simulation mode, `basic` or `event`; by default `event` if the FMU has an event mode |
| `-e, --early-return` | allow the FMU to return early from `fmi3DoStep` |
| `-E, --evaluate` | call `fmi3EvaluateDiscreteStates` in event mode before `fmi3UpdateDiscreteStates` |
| `-b, --start TIME` | start time in seconds |
| `-t, --stop TIME` | stop time in seconds |
| `-s, --step TIME` | communication step size in seconds |
| `-I, --interval TIME` | output sampling interval in seconds (default the step size) |
| `-d, --directory DIR` | unpack into `DIR` instead of a temporary directory |
| `-k, --keep` | keep the unpacked files instead of removing them |
| `-l, --log` | enable debug logging inside the FMU |
| `-v, --verbose` | trace the master algorithm |
| `-h, --help` | show the built-in help |

Start time, stop time and step size default to the `DefaultExperiment` of the
model description.  Without one, the simulation runs from 0 s for 1 s with a
step size of 1 ms.

Examples:

```bash
$ fmi3sim -t 0.3 -o result.csv build/ClockedPartitionTest/ClockedPartitionTest.fmu
$ fmi3sim -e -s 0.05 -o result.csv build/EventCoSimTest/EventCoSimTest.fmu
$ fmi3sim -e -i triggers.csv -o result.csv build/TriggeredPartitionTest/TriggeredPartitionTest.fmu
```

Input file
----------

The first column of the input file holds the time, whatever its header.  The
other columns are named after input variables of the FMU; for arrays the
elements are addressed as `<variable>[<index>]`, with the index counting from 0
over the flattened array.  Rows must be ordered by time.  Values are applied
with sample-and-hold semantics from the time of their row on.

The file follows the usual CSV conventions of RFC 4180, with values
represented as follows:

| Type | Representation | Example |
| ---- | -------------- | ------- |
| numeric | decimal number | `-1.5e3` |
| `Boolean` | `0`/`1` or `false`/`true` | `true` |
| `String` | double quoted string, with embedded quotes doubled; may contain commas and line breaks | `"say ""hi"", then"` |
| `Binary` | hexadecimal octets without quotes, as in `xs:hexBinary`; `""` for an empty binary | `0102AB` |

An empty cell keeps the previous value for all types, while `""` sets an
empty `String` or `Binary`.  Lines starting with `#` are ignored.

For example:

```csv
time,StringInput,BinaryInput,Float64Input
0,"x, ""quoted""",0102ab,1
0.02,,"",2
```

A column named after a triggered input clock activates that clock at the
times of the rows holding `1`, while `0` leaves the clock inactive:

```csv
time,Partition1Input,Partition1Clock
0,1,0
0.04,3,1
0.06,4,0
0.13,5,1
```

Clocked inputs are only set while their clock is active.  Columns that do not
match an input of the FMU, and columns of periodic, countdown or output
clocks, are reported and ignored.

If the FMU can handle a variable communication step size, the communication
steps are shortened so that every row of the input file is applied at its
time.  Otherwise rows between communication points, including clock triggers,
take effect at the next communication point.

Recorded results
----------------

The CSV file starts with the simulation time, followed by one column per
output of the FMU, with array outputs contributing one column per element
named `<variable>[<index>]`.  Values use the representations of the input
file, with `String` values always double quoted and `Binary` values written
as upper case hexadecimal octets, or `""` if empty.  The last columns hold one column per
input and output clock, named after the clock, containing `1` at the times the
clock is active and `0` otherwise.

A row is recorded at every output sample, and additionally whenever event
mode was entered, so an event can produce a row between two samples or a
second row with the same time as a sample.  Values of clocked outputs are the
values the FMU produced at the last activation of their clock.

Master algorithm
----------------

After initialization, the master repeats the following at every communication
point:

1. apply the rows of the input file that are due and set the unclocked inputs,
2. in event mode co-simulation, enter event mode if a periodic clock is due,
   the countdown of a countdown clock expires, a clock is triggered by the
   input file, the FMU requested event handling or a time event it announced
   through `nextEventTime` is reached.  In event mode the master activates the
   input clocks with `fmi3SetClock`, sets the active clocked inputs, queries
   the output clocks with `fmi3GetClock`, optionally calls
   `fmi3EvaluateDiscreteStates`, reads the active clocked outputs, iterates
   `fmi3UpdateDiscreteStates` until the discrete states settle and queries
   the countdowns of the countdown clocks, before returning to step mode,
3. read the outputs and record the sample, and
4. advance the FMU with `fmi3DoStep` to the next communication point.

Periodic clocks are activated at their `shift` and then at every `interval`.
Clocks with a fixed or tunable interval, or without a default interval, are
queried with `fmi3GetIntervalDecimal` and `fmi3GetShiftDecimal` in
initialization mode; tunable intervals are queried again after every event
mode.

Countdown clocks are queried with `fmi3GetIntervalDecimal` in initialization
mode, for a countdown from the start time, and at the end of every event mode.
The qualifier `fmi3IntervalChanged` (re)starts the countdown, which expires
`interval` seconds after the current time, while
`fmi3IntervalUnchanged` and `fmi3IntervalNotYetKnown` leave a running
countdown as it is.  A countdown clock is activated once when its countdown
expires; a countdown of zero activates it within the same event mode, before
the master returns to step mode.  A positive countdown expires in a later
event mode, after a step that ends exactly at its expiry; the clock is never
activated before that, not even at a communication point within the time
tolerance derived from the step size.

If the FMU can handle a variable communication step size, a step ends early
at the next periodic or countdown clock activation, input file row, output
sample, time event or the stop time.  With early return allowed, the FMU may end a step
before the requested communication point.  The master then continues from the
returned `lastSuccessfulTime`, which must lie within the step.

Limitations
-----------

* Only FMI 3.0 Co-Simulation FMUs are supported; there is no FMI 2.0 import.
* Parameters cannot be changed; the FMU uses the start values of its model
  description.
* Periodic or countdown clock activations or input file triggers that do not
  fall on a communication point of an FMU with a fixed step size are delayed
  to the next communication point.
* FMU archives have to be plain ZIP archives without ZIP64 records.

Source layout
-------------

| File | Contents |
| ---- | -------- |
| `main.c` | command line handling |
| `master.c` | the co-simulation master, clock handling, input file and result recording |
| `fmu.c` | unpacking the FMU, reading the model description, binding the binary |
| `xml.c` | minimal XML reader for the model description |
| `zip.c` | minimal ZIP reader including a DEFLATE decompressor |
| `util.c` | portable string, path, directory and file helpers |
