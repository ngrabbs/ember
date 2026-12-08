# IHU on LC3103 STM A

The `lc3103` target runs the shared IHU application on the STM32G0B1.
It uses FreeRTOS 11.2.0, USART5, FDCAN1 and I2C1. The default IHU target
remains the [RP2040 CAN Feather](../README.md).

## Wiring

| LC3103 STM A | Function | Connection |
| --- | --- | --- |
| J9 pin 5, PD3 | USART5 TX | UART adapter RX, or Nucleo ST-Link CN3 RX |
| J9 pin 4, PD2 | USART5 RX | UART adapter TX, or Nucleo ST-Link CN3 TX |
| J8 pin 5, PA10 | I2C1 SDA | Legacy EPS LTC4162 SDA |
| J9 pin 8, PB8 | I2C1 SCL | Legacy EPS LTC4162 SCL |
| PA11 / PA12 | FDCAN1 RX / TX | Onboard CAN A transceiver at 500 kbit/s |

Use 3.3 V UART levels and a common ground. The console runs at 115200 8N1.
SWD and the UART use separate signal pairs. The LTC4162 needs working
bus pull-ups and a connection to the charger-side SMBus nets.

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

Regular GROUND_TEST is the default. For the [UHF startup profile](../README.md#profiles-at-a-glance),
configure a separate build directory with `-DIHU_UHF_STARTUP=ON`. This
profile requests a real CW startup beacon and enables the normal 120 s
listen / 60 s FULL telemetry schedule when it reaches LINK_ACTIVE. Use
`version`, `status`, `rtos` and `eps json` on the UART in either profile.

## What runs while waiting

The STM32 CAN peripheral stays in receive mode. The CAN worker checks its
FIFO and pending transmissions on a 1 ms task cadence. A received frame
goes into the receive queue and wakes the application. The application also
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

The STM A bring-up used the v0.34.0 app from `5b8f2d877840` and the LC3103
platform port.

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

The repository target rebuilt both flash binaries byte-for-byte with
the original bench build identity and pinned dependencies. SHA-256
of regular GROUND_TEST was
`9b129c432386bb5e6dcebda6136f1ad9fdef33287b687d85cb0edad4a41caa56`.
SHA-256 of GROUND_TEST / UHF was
`5dac96e0b401862586fb2e8bc010f1dd0201c939ef0e82fafcfe052da81acaaf`.
