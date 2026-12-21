# Engineering A integration test plan

**Ground development · hardware qualification open.** This plan exercises
[the electrical ICD](../electrical.md) through D04, D07, D08, D09 and D12.
The design baseline includes the [Engineering A pair](../../../hardware/ihu/kicad/README.md),
[EPS Rev B](../../../hardware/eps/rev_b/README.md), [purchased Y24](../../../hardware/comms/releases/Y24-order-record.md)
and [Fit 6 carrier](../../../hardware/payload_compute/review/ground-prototype/README.md).
EPS fabrication and carrier ordering remain on hold. Keep CAN B inactive,
physical EPS switching and RF transmission inhibited, and automatic cuts disabled.

[Requirements](matrix.md) · [Fault cases](faults.md) · [Bench procedure](bench.md) ·
[Trace analysis](trace.md) · [Configuration record](manifest.md) · [Test report](report.md)

## Reproduce the software checks

From a clean checkout on macOS or Linux, use Python 3.10+, Git and a C11
compiler. Choose a new evidence directory outside Git for each invocation.
The quick run includes INT-01–13, analyzer regressions, a synthetic STOP
trace and a 60-second simulated polling interval. The full run adds the
existing IHU and ground suites, read-only EPS trace,
[BQ-02 Feather register simulation](../../../firmware/eps/bench_peer/README.md),
[LC3103 source and Feather discovery regression](../../../firmware/ihu/lc3103_probe/README.md#build-and-verify-offline),
Y24 and decoder tests,
C transport and address/undefined-behavior sanitizers. It requires the
pinned FreeRTOS V11.2.0 kernel and compiler sanitizer support.

```sh
python3 -m firmware.ihu.tests.qualification ../ea-quick

# After configuring the Engineering A build with the pinned kernel
export EMBER_FREERTOS_KERNEL_PATH="$PWD/build/ihu-engineering-a/_deps/ember_freertos-src"
python3 -m firmware.ihu.tests.qualification ../ea-full --full --seconds 86400
```

Check the exit code, test logs, `trace.json`, `soak.json` and
`configuration.json`. Only a completed run produces `sha256.json`. Retain
failed runs and repeat in a new directory. The runner never opens a CAN or
serial device. An offline pass leaves every BQ stage open.

For release review, also build and run the [linked STM32 register checks](../../../firmware/ihu/engineering_a/README.md#build-and-check)
using the default build and the separately compiled [D07 supervised profile](../../../firmware/payload/engineering_a.md#optional-supervised-linux-test)
with a mock callback only. Record the selected final-reply budget. Verify
the driver admits EPS health and refuses A2 in both. Do not flash or issue
a live shutdown as part of this plan.

## Test configuration

```mermaid
flowchart LR
    A[IHU primary] <--> Bus[Virtual CAN A]
    Bus --> M[IHU monitor]
    Bus <--> E[Read-only EPS peer]
    Bus <--> R[Y24 protocol owner]
    Bus <--> J[Jetson responder]
    Bus --> Log[SOF trace and counters]
```

The [bus fixture](../../../firmware/ihu/tests/qualification/bus.py) boots
both assignments with the production D04 decoder and synthetic journals.
One C scheduler owns the bus. The other node observes frames through the
monitor policy. For INT-12 the retired MCU updates its journal in isolation
and stays disconnected. Only the fault injector replays retired traffic.
The default library excludes the EPS power implementation.
Selected tests compile a separate host library for the [guarded simulation](../../../firmware/ihu/engineering_a/eps_power.md).
Out-of-band fixture clearance and the 500 ms delay have no electrical meaning.
The Y24 C session handler receives synthetic register values. The Python
Jetson responder has no live callback. INT-05 uses the production writer
and directory sync on temporary files with a local synthetic capture job.

One eligible frame wins each simulated millisecond by lowest standard ID.
Completion is delivered on the next tick. The primary and radio lose
single-shot attempts. The modeled EPS and Linux queues defer unsent frames.
Faults can drop delivery after local success, so sender and receiver evidence
can disagree. This model does not reproduce oscillator drift, actual bit
timing, physical acknowledgement, radio emissions or rail behavior.

## Acceptance

- Require passing [INT scenarios](matrix.md), negative trace controls,
  full regressions and both linked image checks. Investigate skipped tests.
- The proposed 24 simulated hours exercise counter wrap. Count exactly
  86,400 completed polls per peer and 6,652,800 steady frames after startup.
  Check no loss, unexpected traffic or missed deadline. The runner skips
  transaction-free gaps to the next 250 ms boundary only during the steady
  exercise. INT-13 compares this mode with millisecond stepping. Peer
  counters include startup except for `polls`. The process peak RSS before
  and after the run measures host memory only. Timing and memory on real
  targets require independent measurements.
- Record each BQ result separately. The proposed eight-hour attended run
  needs owner agreement and measured power and thermal limits. It never
  expands the allowed payload duty cycle. D13 governs scope and sign-off.
