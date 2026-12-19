# LC3103 STM A standalone bench

> **Single-node bench only.** Use one LC3103 STM A on an isolated test bus.
> Keep this image off both nodes of the dual-IHU Engineering A board.
> Normal CAN operation starts at boot, so even an idle board can acknowledge
> traffic. The optional UHF startup profile requests an RF transmission.

The `lc3103` target runs the shared IHU application on the STM32G0B1.
It uses FreeRTOS 11.2.0, USART5, FDCAN1 and I2C1. The default IHU target
remains the [RP2040 CAN Feather](../README.md).

## Scope of this port

The December 8 tests exercised the legacy bench interfaces. The following
[electrical ICD](../../../docs/interfaces/electrical.md) requirements remain
separate Engineering A work.

| Interface | Behavior on this bench | Engineering A requirement |
| --- | --- | --- |
| [D04 · IHU authority](../../../docs/interfaces/electrical.md#d04-dual-ihu-command-authority) | The UID contributes to a boot token. The operator checks the board before programming. | Start silent, validate the assigned role against the full UID and keep the monitor in bus monitoring mode without ACK or TX. |
| [D08 · EPS](../../../docs/interfaces/electrical.md#d08-eps-health-and-commands) | Local I²C reads the LTC4162 and can change its ADC settings. | EPS Rev B owns the charger and battery monitor. Begin with read-only CAN A health on `0x6A0/0x6A1`. |
| [D09 · Radio](../../../docs/interfaces/electrical.md#d09-radio-implementation-and-rf-startup) | The UHF option requests a CW beacon even with `IHU_BOOT_RX_ONLY`. | Start muted, then permit receive only after checks. TX remains inhibited. |
| [D12 · Control traffic](../../../docs/interfaces/electrical.md#d12-can-traffic-and-communications-capacity) | CAN uses a shared 64-frame receive queue. | Reserve 16 control slots and isolate payload STOP on `0x690/0x691`. |

## Wiring

| LC3103 STM A | Function | Connection |
| --- | --- | --- |
| J9 pin 5, PD3 | USART5 TX | UART adapter RX, or Nucleo ST-Link CN3 RX |
| J9 pin 4, PD2 | USART5 RX | UART adapter TX, or Nucleo ST-Link CN3 TX |
| J8 pin 5, PA10 | I2C1 SDA | Legacy EPS LTC4162 SDA |
| J9 pin 8, PB8 | I2C1 SCL | Legacy EPS LTC4162 SCL |
| PA11 / PA12 | FDCAN1 RX / TX | Onboard CAN A transceiver at 500 kbit/s |

Use 3.3 V UART levels and a common ground. The console runs at 115200 8N1.
SWD and the UART use separate signal pairs. The legacy charger fixture
needs bus pull-ups and access to the charger-side SMBus nets. Do not run
these I²C leads to EPS Rev B.

## Build and run

Build from the EMBER root with CMake, Python 3, Ninja and an Arm GNU embedded
toolchain that provides newlib-nano. The configuration fetches the pinned
FreeRTOS, CMSIS and STM32 HAL sources on first use. For offline builds, set
`FETCHCONTENT_SOURCE_DIR_EMBER_FREERTOS`, `FETCHCONTENT_SOURCE_DIR_IHU_CMSIS_CORE`,
`FETCHCONTENT_SOURCE_DIR_IHU_CMSIS_G0` and `FETCHCONTENT_SOURCE_DIR_IHU_HAL_G0`
to the matching revisions and pass each setting with `-D`.

```sh
cmake -S firmware/ihu -B build/ihu-lc3103 -G Ninja \
  -DIHU_TARGET=lc3103 \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/firmware/ihu/stm32/arm-none-eabi.cmake" \
  $(python3 firmware/transceiver/source_identity.py --cmake-args)
cmake --build build/ihu-lc3103 --target ihu-lc3103
```

The build produces `ihu-lc3103.elf` and `ihu-lc3103.bin`. Use the
STM32G0 OpenOCD target over SWD. Check the UID against the intended STM A
before programming, then program, verify and restart the ELF.

Use a fresh build directory for regular `GROUND_TEST`. Leave
`IHU_UHF_STARTUP=OFF` (the default). Use `version`, `status` and `rtos` on
the UART. Use `eps json` with the legacy charger fixture.

The [historical UHF build](../README.md#profiles-at-a-glance) used
`-DIHU_UHF_STARTUP=ON` in a separate directory. It requests a real CW
beacon before entering either RX_ONLY or LINK_ACTIVE. LINK_ACTIVE also
enables the 120 s listen / 60 s FULL telemetry schedule. Rebuilding this
profile grants no transmit permission. Running it with a radio requires
separate RF authorization.

## What runs while waiting

FDCAN1 starts in normal mode and can both acknowledge and transmit CAN A
frames. The CAN worker checks its FIFO and pending transmissions every
1 ms. It queues received frames and wakes the application. The application also
wakes for 2 ms scheduler notifications to service deadlines and the UHF
state machine. In LINK_ACTIVE it sends a CAN keepalive to the transceiver
about every 200 ms and requests an EPS poll every 5 s. The sensor worker
waits on its queue between requests.

When all tasks are blocked, FreeRTOS runs its ordinary idle task. The
1 kHz tick remains enabled, with no tickless idle or STM32 STOP mode. The
supervisor checks task progress and feeds the watchdog every 100 ms when healthy.

The STM32 build reserves 36 normal console reply slots, compared with 48
on the Feather. The boot token uses the MCU UID and a generation retained
in SRAM across warm resets. Fully removing power can repeat the token.

## December 8 bench results

The December 8, 2026 standalone test used the v0.34.0 app from
`5b8f2d8778403373ff48de4d5b57051d103bf6d3` with the LC3103 platform
port (`dirty=1`). These results apply to that fixture and firmware only.

| Check | Result |
| --- | --- |
| STM A programming and UART | Verified the ELF against the connected G0B1. The M75q ST-Link VCP carried the original line-oriented console commands. |
| Local EPS | `eps json` returned all 19 PEC-checked LTC4162 registers at `0x68`, with ADC data valid. Input was 11.612 V and charger output was 10.943 V. |
| Physical CAN A | HELLO and the 32- and 240-byte fragmented echo replies matched at 500 kbit/s using a CAN-only peer in the transceiver Pico's RAM. The Pico then returned to its installed radio image. |
| UHF startup | STM A entered NOMINAL / LINK_ACTIVE at 29.630 s with the installed v0.41.0 radio. It stayed active after the first FULL burst, with 11 successful UHF transmissions and zero drops at the final check. |
| Yamcs PING | Transaction 79, epoch 164124664, completed OK in 2.469 s from STM A boot 4015856101. The archived response arrived via UHF at 1200 baud. |
| Yamcs EPS | A `POWER_STATUS` packet on the same UHF link and boot had valid EPS readout, ADC and conversion fields. It reported 11.607 V input, 10.936 V output and 21.7 °C charger die temperature. |

The first Yamcs PING (transaction 78) received an RF reply from the new
IHU boot. Yamcs recorded its outcome as unknown while updating the boot
identity it was tracking. The retry completed on that same boot.

### Reproducing the archived images

Both flash binaries matched the bench images with the pinned dependencies,
the original build identity above and the Cortex-M0+ target libraries from
Arm GNU Toolchain 14.3.Rel1 for Linux x86-64. The macOS Arm64 package of
the same release produced different binaries. For new builds, use the
actual checkout identity from the build instructions above and expect
the embedded revision to change the hash.

| Archived profile | SHA-256 of `ihu-lc3103.bin` | Unallocated SRAM after linking |
| --- | --- | --- |
| Regular GROUND_TEST | `9b129c432386bb5e6dcebda6136f1ad9fdef33287b687d85cb0edad4a41caa56` | 4,232 bytes |
| GROUND_TEST / UHF | `5dac96e0b401862586fb2e8bc010f1dd0201c939ef0e82fafcfe052da81acaaf` | 2,896 bytes |

These figures use the [128 KiB linker region](stm32g0b1.ld) and include
the heap and stack reservations in the allocated total. Check runtime
task stack margins separately with `rtos`.
