# Project status and development roadmap

Updated: 2026-11-28.

Status definitions:

- **Open:** No listed milestones have been completed and verified.
- **Partially complete:** Some work is complete and verified; listed work remains.
- **Complete:** All listed work is complete and the required checks have passed.

Completed work is marked `[x]`; remaining work is marked `[ ]`.

## 1. Stopping, reset and program lifetime

**Status:** Partially complete.

Completed:

- [x] Added a common asynchronous stopping lifecycle for Stop, reset, control-mode
  changes and shutdown in [Simulation](../src/simulation/Simulation.cpp).
- [x] Deferred reset and VM memory cleanup until the worker has finished.
- [x] Added atomic stop flags, preserved early stop requests, reset the simulation
  clock between runs and transferred execution errors to the main thread through
  [ProgramRunner](../src/simulation/ProgramRunner.h).
- [x] On Linux, moved Python execution to the same executable's `--python-worker`
  mode, before window creation, with local IPC for the existing flight API. Reused
  `ProgramRunner`, the command queue and telemetry snapshots without changing
  `Simulation`'s lifecycle.
- [x] On Linux, allowed one second of wall time for cooperative stopping, followed
  by forced termination and worker collection, including interpreter finalization.
  Added a five-second startup timeout and controlled launch/crash diagnostics.
- [x] Verified Linux process isolation, threaded API calls, large source transfers,
  immediate/cooperative/forced stopping, startup timeout, crash recovery and reruns
  in automated tests. Lifecycle and communication tests passed with AddressSanitizer
  and UndefinedBehaviorSanitizer. Verified pause, Stop/reset, mode changes, error
  reporting, reruns and closing during Python sleep in the GUI.

On Linux, cooperative stopping still uses `shouldStop`; the deadline also covers
scripts stuck in `time.sleep()` and Python-created threads. The supervisor uses a
monotonic clock and collects the worker before reset. Worker process-group cleanup
also terminates descendants that remain in that group. Source transfers are limited
to 4 MiB and worker diagnostics to 1023 bytes. This is execution isolation, not an OS
security sandbox; deliberately detached descendants are outside group cleanup.

Other platforms retain embedded Python: stopping sets a flag and can still wait
indefinitely for execution or interpreter finalization.

Remaining:

- [ ] Extend and verify process isolation and bounded cancellation on other supported
  platforms before marking this item complete.

## 2. Shared simulation state and thread synchronization

**Status:** Complete. Automated regression checks and manual GUI verification passed.

Completed:

- [x] Kept rocket and physics updates in the main loop.
- [x] Replaced direct worker mutations with a bounded, synchronized command queue.
- [x] Provided consistent telemetry snapshots instead of live object pointers.
- [x] Kept command history, errors and UI events on the main thread; published simulation
  time with telemetry and retained the atomic Python stop flag.
- [x] Invalidated queued and late commands on Stop, mode changes and shutdown;
  published the initial telemetry after reset and assigned each run a fresh identifier.
- [x] Verified steering, pause, Stop/reset, mode changes and closing in the GUI with
  Python and VM programs after the communication change.

## 3. Physics and trajectory prediction

**Status:** Partially complete. [PhysicsSolver](../src/physics/PhysicsSolver.cpp) uses constant
radial gravity and fuel consumption without a time factor. Prediction currently models
gravity-only coasting.

Completed:

- [x] Unified the Earth radius at 6371 km across rendering, launch-site placement, flight
  altitude and trajectory prediction. Verified the rocket on the platform at startup and
  after Stop/reset in the GUI, with a reported launch altitude of 0.05 km.
- [x] Recalculated altitude after every physics step. Ground contact places the rocket
  on the surface and clears its velocity before displacement and drag are updated.
  Time on the ground is consumed normally and the rocket can lift off again.
- [x] Initialized the engine as off on construction and reset, with consistent thrust
  magnitude, direction-vector magnitude and rocket telemetry.
- [x] Initialized the displacement baseline and cleared displacement when resetting or
  establishing orientation; added first-step and reset regression checks.
- [x] Preserved thrust direction independently of magnitude, including rotation at
  exactly zero thrust and restart without reset. Rendering uses the retained direction.
- [x] Bounded prediction to the remaining time before 8000 seconds, returning an empty
  prediction at or beyond the limit. Prediction and reset clear coordinate buffers;
  removed the unused prediction-speed buffer and initialized rendering geometry once
  so flight history can be displayed without predicted points.
- [x] Corrected [telemetry collection](../src/simulation/TelemetryCollector.cpp) to reset
  its sample baseline and calculate the signed rate of change of speed using actual
  millisecond timestamps, with a baseline sample at initialization and reset.
- [x] Kept all plot histories aligned within 2048 samples and bounded flight history to
  2048 points through progressive downsampling, retaining the first and latest points.
  The flight-path renderer includes the latest retained point.

Remaining:

- [ ] Define consistent units for forces and mass, and specify the gravitational parameter.
- [ ] Implement inverse-square gravity and time-dependent fuel consumption.
- [ ] Define physical limits for finite thrust and rotation commands, preserve the dry
  mass when fuel is exhausted and handle non-finite solver results. Finite input alone
  does not prevent negative mass or infinite velocity at extreme thrust values.
- [ ] Use the same gravity model in simulation and prediction and define
  whether prediction represents coasting or powered flight.
- [ ] Review integration accuracy and atmospheric drag.

## 4. VM memory access and Python API validation

**Status:** Partially complete. Memory accessors and Python API validation are implemented;
instruction-wide operand-access verification remains.

Completed:

- [x] Added overflow-safe range checks to byte, word and double-word memory accessors,
  preserving valid accesses ending at the memory boundary.
- [x] Replaced unsafe typed reads in memory accessors and instruction operands with
  byte copies, preserving the existing VM data layout.
- [x] Rejected invalid integer and floating-point register indices with descriptive
  exceptions instead of terminating the application; verified worker error delivery
  and subsequent execution in regression tests.
- [x] Added synchronized, range-checked block transfers, made VM memory storage private
  and removed the unchecked `Memory::memcopy` helper.
- [x] Bounded both translation passes to the code buffer, counted `db` data when
  resolving labels and reset translator state between programs and after errors.
- [x] Validated source instructions, operand counts, labels, register conversions and
  numeric ranges; translation errors include the source line.
- [x] Bounded instruction fetching to the loaded image, rejecting empty programs,
  unknown opcodes, incomplete operands and invalid decoded register indices.
  Ordinary instructions advance explicitly, preserving direct, conditional and
  indirect self-jumps and stop requests.
- [x] Rejected zero divisors in integer division, modulo and floating-point division,
  including negative zero, and bounded bit shifts to the register width. Arithmetic
  errors identify the instruction and its address without changing the destination.
- [x] Validated Python API argument counts, rotation list/tuple lengths and numeric
  conversions, preserving conversion exceptions and rejecting non-finite values.
  Rotation conversion retains its elements even if user code mutates the input list.
- [x] Rejected non-finite flight commands from either language before enqueueing,
  validating whole rotations before inserting any of their component commands.
- [x] Preserved Python exception types in program diagnostics and verified controlled
  VM/Python errors followed by successful valid programs in tests and the GUI.
- [x] Updated the bundled Python example to use `orbital_thrust_magnitude_change`.
- [x] Corrected `vnot` to read its single register operand within the decoded buffer,
  preserving the instruction format. Regression checks verify bitwise results and
  that other registers remain unchanged.

Remaining:

- [ ] Audit operand reads in every VM instruction and add execution coverage for each
  opcode, including malformed operands. Decoder validation alone does not ensure that
  instruction implementations stay within their operand buffers.

The loaded image includes instructions and `db` data; data access retains the full
VM address space. Validation checks complete instructions at the current address;
precomputed instruction-start validation and code/data separation are not implemented.

## 5. Regression and physics tests

**Status:** Partially complete.

Use console regression tests for behavior that can run without a window. Check
the affected GUI interactions when changes touch input bindings, UI behavior,
window integration or OpenGL rendering. For example, test prediction data from
the console and check how the path is displayed in the GUI when its rendering changes.

Completed:

- [x] Added deterministic [simulation clock tests](../tests/SimulationClockTests.cpp)
  for scaling, pause, resume and reset with explicit timestamps and no display.
- [x] Added [console lifecycle tests](../tests/SimulationLifecycleTests.cpp) for
  start, Stop/reset, control-mode changes, worker failures, shutdown and reruns.
- [x] Added reference checks for altitude at the surface and at 100 km, finite drag at
  zero altitude, and prediction stopping at the flight surface.
- [x] Verified ground contact in single and batched steps, altitude agreement with
  position, and liftoff after time spent on the surface.
- [x] Added [regression tests](../tests/ProgramRunnerTests.cpp) for immediate and repeated
  stopping, worker cleanup, execution errors, VM memory preservation and Python reruns.
- [x] Added [communication tests](../tests/EventProcessorTests.cpp) for deferred and ordered
  commands, queue overflow, stop/reset invalidation, concurrent access and Python/VM
  telemetry compatibility.
- [x] Added memory and register boundary cases, overflowing addresses, worker error
  recovery and physics initialization/reset checks; the test suite passed with
  AddressSanitizer and UndefinedBehaviorSanitizer (leak detection excluded).
- [x] Verified memory/register error messages, subsequent valid VM execution, coasting,
  powered flight and restoration of the initial engine state after reset in the GUI.
- [x] Added block-copy concurrency and boundary checks, translator capacity/reuse cases,
  malformed instruction streams, loaded-image limits and cancellable self-jumps.
  Confirmed byte-for-byte translation compatibility for bundled assembly examples.
- [x] Verified source and runtime diagnostics, stopping self-jump loops, subsequent
  valid VM execution and repeated start/reset in the GUI.
- [x] Verified steering, pause, Stop/reset, mode changes and shutdown in the GUI with
  Python and VM programs.
- [x] Added regression checks for zero-thrust restart and rotation, prediction limits,
  repeated prediction and reset, telemetry sampling and reset, aligned plot windows
  and bounded flight history spanning the whole flight. Physics and telemetry tests
  passed with AddressSanitizer, UndefinedBehaviorSanitizer and leak detection enabled.
- [x] Verified zero-thrust rotation and restart, finite flight telemetry, signed speed-rate
  plots, pause and repeated prediction-mode changes in the GUI.
- [x] Added arithmetic boundaries, Python argument/conversion failures, mutation during
  rotation conversion, command rejection and valid reruns after errors. The full suite
  passed with AddressSanitizer and UndefinedBehaviorSanitizer (leak detection excluded).
- [x] Verified arithmetic and Python API error messages followed by successful VM and
  Python flight programs in the GUI.
- [x] Added `vnot` execution checks for the first and last registers and instruction
  checks for every register. VM regression tests passed with AddressSanitizer and
  UndefinedBehaviorSanitizer (leak detection excluded). Verified GUI execution with
  `vnot` on the first and last registers, reset and successful reruns.

Remaining:

- [ ] Add physical reference cases and checks for orbital energy, angular momentum,
  time-step sensitivity and prediction agreement.
- [ ] Complete per-opcode VM execution and operand-boundary coverage for item 4.

## 6. Reproducible builds and automated checks

**Status:** Open. [CMake](../CMakeLists.txt) fetches several dependencies from
`master` and uses deprecated GLM setup. Formatting and validation are still run manually.

Remaining:

- [ ] Pin dependencies to reviewed tags or commits and modernize their CMake setup.
- [ ] Verify a clean build and complete the build instructions for required system
  libraries and supported X11/Wayland options. C++20 requirements, the X11 fallback
  option and regression-test commands are documented in [README.md](../README.md).
- [ ] Add reusable format and format-check commands using clang-format 19.
- [ ] Add CI for compilation, tests and formatting, with sanitizer checks where practical.

## 7. Architecture and separation of responsibilities

**Status:** Partially complete. Timing and flight-program lifecycle transitions are
testable without a window. Physics and telemetry coordination remains in the window loop.

The qualitative architecture assessment is approximately 6/10 for the current project
scope. Separate physics, rendering, GUI and VM modules, together with the command queue,
telemetry snapshots and `ProgramRunner`, provide useful boundaries.

The greatest complexity is concentrated in [Simulation](../src/simulation/Simulation.cpp)
and its coordination with `ProgramRunner`, `EventProcessor` and the Python/VM interpreters.
It combines mode transitions, timing, program execution, world ownership, rendering and
GUI interactions. Correctness depends on operation ordering, especially during errors,
Stop, reset and shutdown. Creating the simulation also creates an OpenGL window/context,
which makes full lifecycle tests depend on the GUI.

[EventProcessor](../src/infrastructure/EventProcessor.h) is a global singleton combining
UI events, flight commands, telemetry, history and errors. This broad role makes
dependencies and state ownership harder to follow. The remaining platform work for
bounded Python cancellation is tracked in item 1.

Completed:

- [x] Extracted the [simulation clock](../src/simulation/SimulationClock.h) from the
  window loop so the live simulation and console tests use the same elapsed-time
  logic. The window loop supplies monotonic timestamps.
- [x] Extracted [flight-program lifecycle transitions](../src/simulation/SimulationLifecycle.cpp)
  from the window loop, reusing `ProgramRunner`. Console tests verify that Stop
  rejects old commands, reset and shutdown wait for worker collection, shutdown
  takes precedence over a pending reset and a program can rerun after a failure.

Remaining:

- [ ] Continue extracting a simulation core that can coordinate physics and telemetry
  without a window or OpenGL context, using console scenarios from item 5 to guide
  each extraction.
- [ ] Narrow the communication interfaces and pass dependencies explicitly, separating
  UI events/errors from worker command and telemetry exchange with clear state ownership.

## Completed tooling and documentation work

- [x] Added a standalone [.clang-format](../.clang-format) and removed the Google style submodule.
- [x] Applied the shared style and LF line endings to project C++ sources and tests,
  preserving include order required by OpenGL.
- [x] Added [.editorconfig](../.editorconfig).
- [x] Recorded development conventions in [AGENTS.md](../AGENTS.md).
- [x] Structured [CHANGELOG.md](../CHANGELOG.md) by version and change type.

## Next task

Define the units and gravitational parameter for item 3, then implement a shared
inverse-square gravity model for flight and prediction and verify it against the
orbital reference cases from item 5. The remaining platform work in item 1 and
build automation in item 6 can proceed separately.
