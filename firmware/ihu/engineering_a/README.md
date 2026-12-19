# Engineering A IHU · D04, D07, D08, D09 and D12 ground bring-up

Use **one `ihu-engineering-a.bin` on both nodes** and a different assignment
record on each. Physical A (U6) normally starts in SAFE as primary. Physical
B (U2) monitors CAN A. Removing A, losing traffic or resetting B never
promotes B. See the [assembly table](../../../hardware/ihu/kicad/README.md)
and [D04](../../../docs/interfaces/electrical.md#d04-dual-ihu-command-authority).

This build is for an isolated, attended bench. The primary can discover
selected peers, poll health and issue an explicit payload STOP. Use the
[EPS Rev B bench profile](eps_health.md) and the dedicated
[Y24 receive-only image](../../transceiver/engineering_a.md).
[Jetson STOP](../../payload/engineering_a.md) defaults to simulation.
The [guarded EPS command exercise](eps_power.md) runs only on the host.
Camera commands, physical EPS switching, automatic cuts and RF commands
stay disabled on the STM32. The legacy application,
charger I²C driver, uplink and RF queues are excluded. CMake rejects UHF
startup, boot demo, RX-only startup and flight options.

Use the [integration test plan](../../../docs/interfaces/engineering-a/README.md)
for the shared-bus scenarios, [trace analyzer](../../../docs/interfaces/engineering-a/trace.md)
and [bench gates](../../../docs/interfaces/engineering-a/bench.md).
`first_tx_ms` records observed completion of the first STOP frame. Only a
synchronized start-of-frame capture can measure the D12 wire deadline.

## Build and check

Use a clean checkout with Arm GNU embedded GCC and newlib-nano, Python 3,
CMake and Ninja. The first configure fetches the same pinned dependencies
as the [standalone STM32 build](../stm32/README.md#build-and-run).

```sh
build=build/ihu-engineering-a
cmake -S firmware/ihu -B "$build" -G Ninja \
  -DIHU_TARGET=engineering_a \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/firmware/ihu/stm32/arm-none-eabi.cmake" \
  $(python3 firmware/transceiver/source_identity.py --cmake-args)
cmake --build "$build" --target ihu-engineering-a
shasum -a 256 "$build/ihu-engineering-a.bin"

# Host C compiler required. Set this to the pinned V11.2.0 checkout.
export EMBER_FREERTOS_KERNEL_PATH="$build/_deps/ember_freertos-src"
python3 -m unittest discover -s firmware/ihu/tests -v
# Optional ARM register checks with the Python unicorn package (tested with 2.1.4).
python3 firmware/ihu/tests/engineering_a_arm.py "$build"
```

The host tests exercise the production record decoder and authority logic
using synthetic UIDs. The scheduler tests use simulated peripherals and
skip if the kernel variable is unset. The ARM test executes the linked
board functions, NMI vector, UART interrupt, console parser and ST HAL
with simulated registers. It does not model reset pin levels, flash physics,
arbitration or electrical behavior.

## Provision a pair offline

Keep the assembly register, real UIDs, records, readbacks and evidence outside
the source tree. Use an approved local SWD setup for one isolated MCU at a
time. **SVC-02 probe wiring and supply direction remain open.** Prevent
alternate power through the programmer, UART and other connections. Do not
use a mass erase or the standalone board's flashing recipe.

| STM32G0B1, 512 KiB, bank swap disabled | Use |
| --- | --- |
| `0x08000000–0x0807AFFF` | Application, at most 492 KiB. Preserve both regions below on updates. |
| `0x0807B000–0x0807BFFF` | Dedicated 4 KiB assignment area. Write and read back exactly 40 bytes at the start. |
| `0x0807C000–0x0807FFFF` | 16 KiB journal with a 40-byte identity header and 2,043 boot slots. Initially erased. |

1. Identify both physical positions independently. Record the three 32-bit
   UID words at increasing addresses as **24 hex digits in UART order**,
   eight digits per word. A raw little-endian byte dump reverses each word.
   An unassigned node reports its UID over USART5 at 115200 8N1 and stays
   silent on CAN. Use the full revision, dirty flag and image hash for both.
2. Choose one private, controlled register directory outside Git for the team
   and a unique nonzero 32-bit assembly number. Set `REGISTER`, `ASSEMBLY`,
   `UID_A` and `UID_B` accordingly. Never issue from a copy of the register.
   Use `new` only for first commissioning. A starts as sole primary.

```sh
tool=firmware/ihu/engineering_a/provision.py
python3 "$tool" new --register "$REGISTER" --assembly "$ASSEMBLY" \
  --uid-a "$UID_A" --uid-b "$UID_B"
```

3. Use the printed revision as `REV`. The records are
   `$REGISTER/$ASSEMBLY/$REV/A.bin` and `B.bin`. Each revision gets one
   exclusive directory. A renewal and transfer from the same revision
   cannot both succeed. Keep history intact. A missing or partial revision
   requires operator investigation before proceeding.
4. Isolate both nodes from the bus. Program the same application and each
   matching record at their respective addresses. Verify the application
   against the build. Obtain independent 40-byte SWD dumps from both MCUs
   as `DUMP_A` and `DUMP_B`. Confirm the observed UIDs and verify both
   dumps together against that same, current revision.

```sh
python3 "$tool" verify --register "$REGISTER" --assembly "$ASSEMBLY" \
  --revision "$REV" --uid-a "$UID_A" --uid-b "$UID_B" \
  --readback-a "$DUMP_A" --readback-b "$DUMP_B"
```

The tool never programs a board. Each big-endian record contains `EIH2`,
position and primary (one byte each, A = 1, B = 2), revision and assembly
(four bytes each), both 12-byte UIDs in A/B order, then CRC-16/CCITT-FALSE
over bytes 0–37. The earlier, unreleased `EIH1` format and its journal
are incompatible. Keep any such prototypes isolated for controlled service.
Do not reuse the same revision or lose the previous commissioning history.

Each MCU checks its UID and local history. A node cannot detect a separately
flashed primary on another device. Physical isolation, one register and
independent readbacks remain essential. Neither a UID, a CRC nor a CAN ID
authenticates a sender.

### Manual replacement

1. Power down and discharge. Open JP3, disconnect alternate feeds and check
   that A's rail is off, its interface is passive and there is no backfeed.
   Stop if the bus is held dominant. Invalidate previous permissions, peer
   sessions, queued actions, shutdown replies, delays and cuts at every endpoint.
2. With A isolated and `REV` set to the current revision, run
   `python3 "$tool" transfer --register "$REGISTER" --assembly "$ASSEMBLY" --revision "$REV" --isolated A`.
   The tool checks the retiring primary and advances the revision. The
   operator must confirm actual isolation. There is no live role command.
3. Keep both nodes off the bus while replacing the records. Retire A's
   primary record first on an isolated fixture. Verify A boots as monitor
   at the new revision so its journal records the change, then disconnect
   it again. Set `REV` to the new revision and repeat paired verification
   with fresh dumps. If A cannot be serviced, quarantine it physically and
   keep paired acceptance open. Never reconnect a stale primary.
4. Keep JP3 open and A isolated. Requalify B alone on JP4 as primary from
   reset. Reconcile endpoint state before any later service qualification.
   Returning to A requires another powered-down transfer with B isolated
   and the latest revision as input. Never reinstall a previous revision.

### Boot journal service

The first five doublewords preserve the commissioning record. They bind the
assembly, physical node and both UIDs for the life of the journal. Each
valid startup adds a 32-bit entry and its complement in one doubleword.
The entry stores revision (20 bits, 1 through `0xffffe`), primary (A = 0,
B = 1) and boot slot (11 bits, 0–2,042). The boot ID on CAN uses the same
revision and slot with physical position in place of primary. IDs are
scoped to the commissioned pair. A repeated revision must keep the same
primary. A conflict, rollback, failed write, incomplete header, gap or
exhausted journal blocks CAN.

The firmware checks both flash banks before writing and after readback.
An ECC flag inhibits CAN. A non-maskable interrupt (NMI) forces TX recessive,
resets FDCAN and requests a system reset. A retained SRAM marker blocks the
next startup before the assignment or journal is read. Capture `fault=nmi`
and the first reset reason. The low two bits of `45414e40` through
`45414e43` indicate double-error flags in banks 1 and 2 respectively.
The marker survives warm resets. It is not guaranteed across power loss.
Keep the affected unit isolated and investigate the fault before clearing
`ea_nmi_latch` on a halted board during local service.

Preserve journals across transfers and ordinary updates. For journal
service isolate both nodes and recover the current trusted register.
Advance the revision without changing roles using
`python3 "$tool" renew --register "$REGISTER" --assembly "$ASSEMBLY" --revision "$REV"`.
Use the newly printed revision for paired verification. Keep the targets
halted from record replacement through verification and controlled journal
erase. Never boot a new revision and then erase its history for reuse.
Invalidate all old sessions and repeat qualification. An erased journal
cannot detect a rollback. If history is uncertain or revision space is
exhausted, keep the assembly out of service.

## CAN A schedule and bench operation

The [D12 schedule](../../../docs/interfaces/electrical.md#d12-can-traffic-and-communications-capacity)
applies to the provisioned primary, including B after an isolated transfer.
Use an isolated simulator that acknowledges Classical CAN. Keep real loads
and RF output inhibited. The board starts with **no peers selected**.

| UART line | Primary behavior |
| --- | --- |
| `status` | Show D04 identity, D07 health and STOP evidence, D08 and D09 health, and D12 counters. The monitor can report locally only. |
| `probe eps`, `probe radio` | Request a single inventory exchange with node 1 or 2. Follow discovery with HELLO. Both require firmware identity before health polling. A successful radio session permits local receive only. |
| `payload ready` | Confirm the supervised payload is powered and ready locally. This does not switch power or send a request. |
| `probe payload` | Request node 4 inventory after readiness, then HELLO, identity and health. |
| `payload stop` | Submit one STOP to a fresh, capable simulated peer. |
| `payload stop live` | Require a separate opted-in build and supervised live peer. See [D07](../../payload/engineering_a.md#optional-supervised-linux-test). |
| `payload recover` | After recording a terminal outcome and revoking readiness, clear the STOP latch. All sessions for node 4 must be re-established. |
| `payload unready` | Revoke readiness and discard the payload session. A still-pending hardware send for that node inhibits CAN until reset. |

Use exact lines at 115200 8N1. A framing, noise, overrun or receive ring
loss increments `uart_losses` and discards the line through a clean
delimiter. Unknown lines only request status. Reset to clear all sessions
and readiness. No CAN traffic, timeout or UART line can change the role.

**Discovery.** One shared pending slot opens 750–799 ms into each second
from controller startup. The 50 ms window and 2 ms quiet interval after
the last received frame are bench choices. Leave at least 2 s between
probes across all nodes. Check that no service transaction, receive backlog
or hardware TX request is pending and that the controller reports
[bus idle](https://www.bosch-semiconductors.com/media/ip_modules/pdf_2/m_can/m_can_an004_v1-0_busoff_recovery_handling.pdf#page=7)
immediately before submission. A skipped slot drops the request. A probe
stuck in hardware past the window latches silent. Check the analyzer for
actual arbitration and start times. A matching node and nonce within 1 s
establish inventory only. Age inventory after 30 s. A reply for the same
boot updates inventory without interrupting a healthy session, STOP or a
camera job. A changed boot invalidates the session and sample and marks
unfinished work unknown.

**Session recovery.** If HELLO or firmware identity fails on any peer,
check the link and repeat the affected probe. The peer may have consumed
its one HELLO even if the IHU missed the acknowledgement. A failed poll
clears that peer’s `fresh` flag. A failed payload poll blocks new payload
commands. Suspend the session after three consecutive
failed polls (a provisional bench setting), or if an otherwise matching
poll reply identifies a different boot and the expected peer fails to
complete that poll. A stray reply cannot install a boot. Healthy peers
keep polling. Re-probe the affected peer, even for the same boot. Require
HELLO, firmware identity and a new valid status report before resuming. On same-boot EPS reconnection with prior
history, the first matched report establishes a counter baseline. Wait
for an advancing controller report and new samples from each sensor
[as described in D08](eps_health.md#exercise-the-integration).
Never replay interrupted work.

| Peer | Request / reply IDs | Phase | Steady polling |
| --- | --- | --- | --- |
| EPS | `6A0 / 6A1` | 0 ms | `A0 / A1` with 4 / 96 body bytes |
| Radio | `710 / 711` | 250 ms | `A8 / A9` with 4 / 32 body bytes |
| Ready payload | `740 / 741` | 500 ms | `94 / 95` with 0 / 28 body bytes |
| Discovery | `700 / 701, 702, 704` | 750 ms | Single DLC 8 frames |
| Payload STOP | `690 / 691` | On submission | `A4 / A5 / A6` with 4 / 8 / 8 body bytes |

IDs and types are hexadecimal. Use the existing v1 CRC and COBS envelope
with up to 128 body bytes. The four-byte requests carry the expected peer
boot in big-endian order. Match route, token, sequence, complete envelope,
type, size, sender boot, primary origin and full request number. A peer
echoing an old boot cannot update a new session. Request numbers never
wrap within a boot. HELLO is a correlation check only. For each peer, use its
next scheduled slot for firmware identity and the following slot for health.
Read the [provisional D08 field map and quality rules](eps_health.md)
before interpreting UART results. See the [D09 radio checks](../../transceiver/engineering_a.md) before probing node 2.
No sample or session authorizes EPS switching or RF transmission.

The CAN owner services independent transactions, with STOP first at each
frame boundary and one routine transaction per peer. Poll at 1 Hz and
skip occupied slots. Wait at least 2 ms after observed TX completion
before submitting the next fragment on that route. A failed single-shot
transmission ends the attempt. Short deadlines run from release through
validation for 250 ms, including queue time. Discard incomplete packets
after 500 ms between fragments or on earlier expiry. Check live TIM2 at
validation and again before submitting to the controller. Use interrupt
timestamps for fragment gaps.

Reserve one pending TX entry each for STOP and EPS. Radio and routine
payload traffic share the third. Give each service frame 50 ms to
complete, independent of the camera result wait. On the STM32, request
cancellation at that limit and pause submission while draining RX. Require
the pending bit to clear with proof of cancellation or transmission. Latch
silent on ambiguous cancellation or if still pending at 52 ms or the
earlier service deadline. These are provisional bench limits.

**STOP and camera work.** See the [D07 procedure and provisional wire
layout](../../payload/engineering_a.md). The primary requires explicit
readiness, a current identity and fresh STOP-capable status. STOP has its
own transaction, filter and queue. It blocks new payload work. Inspect the
retained acceptance and final timestamps even if UART output was delayed.
The first validated final reply is an observation only. The board allowlist
excludes camera requests, EPS writes, RF commands and legacy bench routes.

The [host tests](../tests/engineering_a_traffic.c) also occupy the routine
channel with a synthetic 12 s camera job. STOP can interrupt this simulator
even while its polls are blocked. The camera result stays separate from
replaceable samples until explicitly recorded.

**Overload and evidence.** The interrupt drains FIFO1 into 16 STOP slots
and FIFO0 into 48 other slots. The task drains STOP first. A hardware or
software overflow inhibits CAN, invalidates transactions and marks unfinished
jobs unknown. Record UART output and investigate before a supervised reset.
`high` is the high-water mark of the corresponding shared or control queue.
`boot` is the matched session, `sample` is the latest report request number
and `at_ms` is its local validation time. Zero sample means no report.
A retained sample with `fresh=0` is historical. EPS and radio freshness also expire
at 3 s, independently of inventory age. The flag indicates only transport
status. Check the separate D08 controller, U7 and U6 qualities and ages.
`ok` counts completed exchanges including HELLO. Rejects, skips, drops,
invalid frames, suspected duplicates, errors and timeouts are separate.

The rolling counters use 135 bits per frame at 500 kbit/s. Routine and
total peaks saturate at 186 frames per second and 75 per 100 ms, respectively.
`excess` counts observations above the 185 / 74 review thresholds. Defer
discovery and new camera work first. STOP bypasses utilization gates.
Merge RX timestamps from both queues in time order for accounting while
dispatching STOP first. Count confirmed TX even after a deadline. TX and
protocol errors use the time the task observes the registers, with 1 ms
clock resolution and possible polling delay. Error flags can coalesce.
Verify actual wire load, retransmissions, STOP start of frame, reply
latency, task margins and loss under camera and UART load with a CAN
analyzer before qualifying D12. Record the trace and queue peaks on
the ICD **CAN schedule** worksheet.

## Observe startup and qualify on hardware

- At startup the firmware preloads PA12 and PB1 high. A missing or invalid
  record leaves FDCAN inactive. After checking identity and boot ID it checks
  the clock tree and nominal timing on FDCAN1 (16 MHz, prescaler 2, segments
  13/2, SJW 2, Classical CAN at 500 kbit/s, 87.5% sample point). Only the
  verified primary connects PA12 to FDCAN1. The monitor checks `CCCR.MON`
  before and after startup and keeps PA12 as a recessive GPIO. Neither MCU
  controls transceiver S. FDCAN2 stays inactive and PB1 stays high.
- Capture the startup line or enter `status`. Record UID, position, assigned
  primary, assembly revision, state, fault, reset reason, boot ID and build.
  A zero boot ID means no verified allocation. Check the [bench commands
  and schedule](#can-a-schedule-and-bench-operation) before probing peers.
- Inventory shows a matching discovery reply at the primary or a probe
  matching the expected revision and position at the monitor. A short nonce
  can repeat. Inventory grants no permission. The registry marks observations
  stale after 30 seconds. The monitor ignores older boots and repeated or
  decreasing nonces within one boot. On a bus fault it preserves the last
  observed boot, nonce and timestamp as stale until reset. Unrelated frames
  update only the general receive counters. This is a diagnostic age.
  B's loss alarm threshold remains open. On CAN mode, timing, bus-off or
  receive overrun faults the node latches silent until reset.
- Start with JP3 only. Keep IHU JP1 and JP2 open. Qualify B separately
  off the stack with JP4 only, then fit both feeds only after B passes.
  Compare J8.7 (A TXD) and J4.7 (B TXD) to a bus trace through cold start,
  brownout, watchdog reset, loss of A, console attempts and bus faults.
  Isolate all other ACK sources and use a single-shot sender to verify
  the monitor contributes no ACK, dominant error flags or frames.
- Verify boot IDs through interrupted writes and cold resets, clock accuracy,
  stack margins, the combined 100 mA allocation, passive isolation and
  manual replacement. Record evidence on the ICD **IHU roles** worksheet.
  D04 stays open for bench evidence and later endpoint session checks.
