# Firmware and fixture configuration record

Copy outside Git for each [test report](report.md). Keep UID pairs and raw
SWD readbacks in the controlled D04 register. Reference their evidence IDs
here. Preserve the original manifest when changing any configuration.

| Run information | Recorded value |
|---|---|
| Run ID, UTC start/end, site, operator, observer | |
| Scope, ICD revision, Git SHA, clean/dirty status and exceptions | |
| Host OS, Python, C compiler, Arm GNU, Pico SDK, CMake, Ninja, kernel, Unicorn | |
| Assignment register reference, assembly and revision, primary, paired verification | |
| Test IDs, command lines, workload, seeds or injection times | |
| Prior approvals, open holds, equipment IDs, calibration and abort plan | |

| Endpoint | Required configuration to identify | As run, hash and evidence link |
|---|---|---|
| IHU A and B | Engineering A board revision and serials, shared application SHA-256, option flags, distinct assignment readbacks, boot IDs, reset causes, JP1–JP4 | |
| BQ-02 isolated source | LC3103 B1 STM A ID and UID evidence, STM B isolation, R49 and jumper checks, backup, ELF/bin hashes, revision, source boot page approval and series, slot and reset flags, restart guard and replay checks, idle_fault, terminal logs, timing and DAR readback, shot ID and nonce, first/TX/final registers, J8.7 TXD, ACK and reply ordering captures, termination and removal before primary run | |
| BQ-02 CAN peer | Dedicated Feather ID, original image, oscillator, firmware version and UF2 SHA-256, A revision, each boot, mode changes, CNF readback, fault and counter deltas, Term link, USB isolation, cold/watchdog/processor-only GP16/GP18 and ACK traces, first fault registers, prior fixture evidence | |
| EPS | Model or approved native read-only build, SHA-256, Rev B assembly, R13, PB9, TP9, PB15, TP11, sensor calibration, R44 return diagram, source mode, limits and RBF state | |
| Radio | Y24 as fitted, Pico, receive-only UF2 hash, D04 primary/revision, CNF bytes, R5/JP1, JP2, J9 termination and measurement floor | |
| Payload | Model or Fit 6 serial, release commit and PCB hash vs [D13](../electrical.md#configuration-and-holds-at-this-review), grounded mounts, J2, R40 and R53 fitment, export hash, kernel, native CAN and echo settings, module ID, verified power profile, cooling, storage, workload, D07 flags and timeout | |
| Interconnect | Topology, measured end and total resistances, adapter continuity, cable/stub lengths, ground references, analyzer ACK and termination settings | |
| BQ-06 isolation | Separate fixture drawing and approval, H2.45 and H2.46 breaks, H2.29–32 results per leg, return paths, TP11 backfeed trace | |
| Instrumentation | Timebase, trigger, offset and uncertainty, drift observations, bandwidth, capture filters, losses and sample rates | |
| Power and environment | Fixture isolation, approved voltage and current limits, rails and returns, temperatures, duration and duty cycle | |

For an offline run retain `configuration.json`, `sha256.json`, test logs,
synthetic capture, `trace.json` and `soak.json`. Mark synthetic identities
explicitly. For physical work add instrument exports, firmware binaries
and hash list, configuration readbacks, software logs and approved photos.
Identify all unavailable fields and the effect on qualification.
