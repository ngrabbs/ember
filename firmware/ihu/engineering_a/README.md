# Engineering A IHU · D04 ground bring-up

Use **one `ihu-engineering-a.bin` on both nodes** and a different assignment
record on each. Physical A (U6) normally starts in SAFE as primary. Physical
B (U2) monitors CAN A. Removing A, losing traffic or resetting B never
promotes B. See the [assembly table](../../../hardware/ihu/kicad/README.md)
and [D04](../../../docs/interfaces/electrical.md#d04-dual-ihu-command-authority).

This build is for an isolated, attended bench. The only outbound application
frames are operator-requested discovery probes. Health services, authenticated
sessions, EPS switching, STOP, RF permissions and the D12 scheduler remain
separate work. Keep operational commands inhibited. The legacy application,
charger I²C driver, uplink and RF queues are excluded. CMake rejects UHF
startup, boot demo, RX-only startup and flight options.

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
  A zero boot ID means no verified allocation. Other text only requests status except
  for the exact lines `probe eps` and `probe radio`. The primary can send
  one `0x700` probe per two seconds to node 1 or 2 with a one-second reply
  window and no retries. Use an active simulator for acknowledgements.
  Framing, noise, overrun and receive ring losses increment `uart_losses`
  and invalidate the line through a clean delimiter. Send a fresh command.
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
