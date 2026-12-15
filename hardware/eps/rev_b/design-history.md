# EPS Rev B engineering history

> **Historical record.** Follow the [current review guide](README.md) and root schematic for the CAN A board. The notes below preserve requirements and earlier approaches. Page numbers, designators, pre-routing statements, J5/J6 and some component choices predate the routed version. Bench checks describe proposed tests.

Each sheet carries an operating summary. The detailed source callouts below preserve the component limits, interface requirements and open verification work consolidated during the CAN A cleanup. Historical callouts are retained for traceability. Qualification is still open.

In this copy, `VIN_CHG` feeds the charger PowerPath, which provides `SYS_PWR_PERMITTED` to the essential and recovery converters. The earlier external-SYS and missing-charger/BMS statements describe prior checkpoints.

This copy uses CAN A for EPS commands. The legacy UART and rail-ADC sheets are archived outside the active hierarchy. Charger and BMS SMBus telemetry remain available.

## RBF source cutoffs

The [RBF source inhibits sheet](rbf_inhibits.kicad_sch) replaces the J5 and J6 external source loops in the schematic. Inserting the pin opens both normally closed contacts. SW1 disables the back-to-back battery MOSFETs between `PROTECTED_PACK` and `BATT_PERMITTED`. Its control bias comes from `BATT_RAW` so it remains independent of the BMS discharge path. SW2 brings the solar eFuse into shutdown between `SOLAR_COMBINED` and `SOLAR_PERMITTED`. The original solar surge stopper remains downstream. The contacts carry approximately 0.09 mA at a 3.3 V open-circuit bias. The BMS and source-side bias remain energized when their respective sources are present.

J4 and the J7–J10 panel inputs retain their pin assignments and placement. The PCB is synchronized with the verified SW1 and SW2 footprints at the X+ edge. See the [RBF switch footprint](libraries/RBF_Alps.pretty/SPVS320200.kicad_mod) for the land mapping. Bench checks cover switching in both battery current directions, solar start-up and input transients, pack recovery, and rail discharge. Separate dispenser inhibits remain open.

## Controller

Page 2 · [controller.kicad_sch](controller.kicad_sch)

> Reset and command
> Boot from essential +3V3. Keep PB15 low through reset until an explicit payload command.
> Use the 16 MHz HSE in bypass mode. Place C110/C111 near Y100.
> Configure UCPD dead-battery settings before using the assigned GPIOs.
> PA0–PA7, PB0/PB1 and PD1 are unassigned on this variant.
> Charger SMBus uses PB6/PB7 with PA8 alert. Isolated BMS uses PA9/PA10.
> PD3 releases the isolated supply to enable. PD0 reads its fault indication.
> Connect-under-reset is independent of firmware. See the SWD Service sheet.

<details>
<summary>Earlier requirements and review notes, including the retired protection stage</summary>

> Essential +3V3 comes from buck on actual charger PowerPath SYS.
> 2S BMS / isolated telemetry supply / buffered UART linked; RBF and full electrical qualification remain open.

> U100: STM32G0B1KET6N, N suffix. Pin 20 is VDDIO2, tied to VDD.
> PA11/PA12 allocation retained; USB/LSE unused. Verify UCPD reset configuration.

> PROTECTION INTERFACES — LINKED GLOBALS
> PA6 REC5_RESET ->47k R623 ->Q609; existing100k base pull-down.
> PA7 REC5_FAULT; PC15 SRC_FAULT:active-low, single47k pullups on protector sheets.
> Reset2ms; >=10s cooldown plus real rail qualification and settling.
> Reset never bypasses hardware protection.

> CHARGER: PowerPath SYS supplied by VIN_CHG or BATT_PERMITTED.
> BMS PROTECTED_PACK stays separate across the missing RBF.

> PB6/PB7/PA8 -> charger SCL/SDA/alert; R108/R109/R110 =4.7k.

> 100 kbit/s development bus; measured timing/C and full-temp acceptance open.

> Physical SWD service on dedicated sheet: six-contact Tag-Connect.
> EPS_SWDIO / SWCLK / NRST pass through supply-qualified TMUX.
> No probe target power; connect-under-reset is independent of firmware.

> 16 MHz HSE bypass; no passive crystal.
> Place C110/C111 locally at Y100 in layout; source-series option open.

> PA9(.19)/PA10(.21) -> BMS SCL/SDA; R111/R112=3.9k.

> BMS bus: ISO1540 side2 uses 3V3_BMS_ISO.
> Isolated supply development candidate; startup/PVT open.
> PD3 reset releases default-on supply control.
> PA2/PA3 USART2 AF1 use buffered no-power-pin UART.
> Rail ADCs linked; three other MCU pins remain unfinished.

> PD3.29 = EPS_BMS_PRI_EN, open drain; release enables.
> PD0.26 = EPS_BMS_PRI_FAULT_N diagnostic input.
> Disable UCPD dead-battery behavior before GPIO use.
> BTP_INT remains tied to raw VSS; no direct BTP GPIO.

> S11 OPEN: metadata is saved; required visible field styling unsupported.
> S08: reused TCAN/ECS custom symbols remain under original construction review.

> PA0/PA1/PA4/PA5: rail telemetry. PB15: local EPS_PAYLOAD_PWR_CMD.
> External request via existing CAN is PROPOSED; protocol/recovery acknowledgement held.
> Firmware/reset/default must hold PB15 LOW until an explicit command.
> No lease / fresh-arm / external camera trigger / EPS-ready handshake.
> H1.50 retired in IHU R10. PD2/PB8 remain spare.

</details>

## CAN interfaces

Page 3 · [can_interfaces.kicad_sch](can_interfaces.kicad_sch)

> CAN A uses H1.1 (L) and H1.3 (H). H1.2/.4 have no EPS circuit attachment.
> R13 (120 Ω) is DNP for the demo. Fit only at an otherwise unterminated physical end of CAN A after checking the resistor ratings. External TVS selection is open.
> TXD/STB pullups and the RXD 47 kΩ pullup stay on the MCU side.
> U1100 feeds CAN A VCC/VIO. Protection, timing, ESD and placement still need verification.

<details>
<summary>Earlier dual-CAN requirements and review notes</summary>

> CAN physical stack endpoints are on Physical stack connectors sheet.
> H1.1 CAN_A_L; H1.2 CAN_B_L; H1.3 CAN_A_H; H1.4 CAN_B_H.
> R106/R107: fit only at a physical bus endpoint; assembly choice held.

> R106/R107 DNP: fit 120 ohm only at actual bus ends.
> Power/package selection pending sustained differential-fault budget.
> Historical note superseded for this build. R13 now has native schematic and PCB DNP flags.

> No external TVS selected; transient coordination remains open.
> No A/B bus or termination midpoint connection.

> Development branch power: separate TPS2553 + 1 ohm rails feed VCC / VIO and local caps.
> TXD / STB old pullups stay on shared +3V3 before 1k series parts; RXD has MCU-side 47k pullup.
> STB HIGH = branch OFF (no CAN wake); LOW = normal. See CAN Branch Power sheet.
> Shared +3V3, GND, MCU and clock remain common failure paths; fault / PVT acceptance OPEN.

> Existing TCAN custom symbols and manufacturer patterns reused.
> Pin maps verified; assembly, ESD, timing and physical placement not qualified.
> S08 construction review / S11 field-display limitations remain open.

</details>

## Essential 3.3 V

Page 4 · [essential_3v3.kicad_sch](essential_3v3.kicad_sch)

> SYS_PWR_PERMITTED comes from the charger PowerPath.
> EN follows VIN so the rail starts without the MCU.
> 5–35 V development range, with a 4.5 V sensitivity case.
> 2 A is a steady sizing target. Qualify IHU/CAN startup and load steps.
> Require ≥2.2 µF effective at the input and ≥96 µF effective at the output.
> Open checks include weak-source chatter, actual loop/thermal behavior
> and autonomous overvoltage containment for a failed-high-side switch.

<details>
<summary>Detailed requirements and prior review notes</summary>

> EXTERNAL FIXTURE: SYS_PWR_PERMITTED and GND represent a bounded permitted source.
> Input/return PWR_FLAGs do not implement source isolation, RBF, charger or battery protection.

> 5..35 V development envelope; 4.5 V sensitivity. EN = VIN; starts without MCU.
> 2 A is steady sizing only. Actual MCU/IHU/CAN ramp/load-step budget and transient acceptance remain open.

> 2026-10-24: EXTERNAL-SYS FIXTURE NOTE IS OBSOLETE: SYS now comes through real charger PowerPath.

> #FLG0400 models that passive output. GND fixture remains; actual BMS/RBF and startup/source bounds remain open.

> OUTPUT: 8 x 22uF / 25V X7R, 176uF nominal.
> Require >=12uF effective each through bias/temp/aging; >=96uF total conditional.
> This floor is NOT proof of CAN 3.0V minimum during heavy load steps.

> No input bulk added; upstream capacitance/source-impedance budget remains open.
> Input ceramics require >=2.2uF aggregate effective through35V.
> Output PWR_FLAG marks actual buck output after L400; no additional rail source.

> STATIC SETPOINT:31.6k/10.2k,0.1%,25ppm/K. Nominal3.278V.
> Screened static range3.2328..3.3244V. CFF omitted per TI Table8-2.
> Selected LC, hot inductance, thermal path and actual loop/load still require qualification.

> UVLO / WEAK SOURCE OPEN: operating VINmin4.3V; UVLO rise max4.25V, fall3.8Vtyp.
> No external UV supervisor or anti-chatter design; weak solar can collapse/restart.
> No MCU action is required to start essential power.

> OPEN AUTONOMOUS 3V3 OV CONTAINMENT: failed-short high-side can expose MCU/CAN
> and25V output bank to~35V. Upstream solar OV protection does not contain this fault.
> This stage does not establish complete EPS essential-power acceptance.

> POLICY OPEN: S03 native severity and S11 field-display APIs unavailable.
> Existing custom U400 reused; S08 original review-marker coverage unresolved. No PCB synchronization.

</details>

## Recovery 5 V converter

Page 5 · [recovery_5v.kicad_sch](recovery_5v.kicad_sch)

> SYS_PWR_PERMITTED comes from the charger PowerPath. U500 starts autonomously.
> The regulated output after R503 feeds stack +5V directly on H2.25/26.
> Keep the 420 µF nominal RAW bank before R503 and retain the converter feedback and PG circuits.
> Stack +5V relies on converter protection. PAYLOAD_POWER has a separate controlled eFuse.
> 4.5–35 V and 2 A remain development targets. Verify startup and actual stack load transients.

<details>
<summary>Earlier requirements and review notes, including the retired protection stage</summary>

> TPS552872RYQR: autonomous EN/UVLO, internal bias via floating EXTVCC; MODE low (PFM).
> 4.5..35 V development envelope; 2 A steady target only. Source/thermal/dynamic qualification remains open.

> SHARED INPUT FIXTURE: SYS_PWR_PERMITTED is supplied externally at this checkpoint.
> No duplicate input/GND/+3V3 source flags; essential buck provides the existing fixtures.
> Local input capacitors:98.1uF nominal here +4.5uF buck =102.6uF combined.
> Shared source capacitance, current and simultaneous startup remain unqualified.

> OUTPUT BOUNDARY:5V0_RECOVERY_RAW bank stays BEFORE R503 shunt.
> R503.2/R504.1/U500.13 use5V0_RECOVERY_REG into attached rail barrier.
> Protected shared+5V exists only downstream of that barrier.
> FB remains upstream of disconnect; PG pullup uses essential+3V3.

> 50V BANK:8x10uF ceramic +5x68uF hybrid =420uF nominal, plus100nF.
> 618.4uF endurance+tolerance sensitivity;650uF development allocation.
> Cold/bias/ESR/aging bounds, combined startup and coupled loop remain open.
> Heavy loads require local staged slew/qualification; no receiving-board circuit is implied.

> DEVELOPMENT: attached5V barrier does not qualify the complete supply or autonomous3V3 OV containment.
> SYS remains an external permitted fixture; physical RBF/charger/BMS absent. No PCB synchronization.

> 2026-10-24: PRIOR EXTERNAL-SYS / ABSENT-CHARGER NOTES ARE OBSOLETE. SYS now comes through charger PowerPath.

> 2026-10-24: BMS pre-RBF block linked; prior BMS-absence claim obsolete. RBF remains absent; battery source is still a fixture.

</details>

## Solar source protection

Page 6 · [source_protection.kicad_sch](source_protection.kicad_sch)

> SOLAR_PERMITTED is an externally interlocked source.
> VIN_CHG feeds the charger PowerPath. Keep it separate from SYS.
> SRC_FAULT is active low. Startup is autonomous.
> L600 requires ≥2.5 µH through fault current. C608 is the 10 nF timer.
> Development fixture limits are ≤1 A, ≤1 µF raw and ≤1 µH harness.
> 60 V is an abnormal test case. Require ≥2 µF effective snubber capacitance through 60 V.
> Open checks include source energy, hot SOA, magnetics and physical RBF.

<details>
<summary>Detailed requirements and prior review notes</summary>

> DEVELOPMENT ONLY. SOLAR_PERMITTED is an external interlocked-solar fixture; physical RBF is not drawn.

> L600 limits input-short slew:require >=2.5uH through fault current.
> C608=10nF timer. Bias/OV/snubber follow SRC_FILTERED.
> Hot SOA, actual source energy and magnetic qualification remain open.

> SRC_FAULT:active-low global to MCU PC15; single47k R608 pullup to essential+3V3.
> SHDN and ENOUT intentionally NC; no MCU startup dependency.

> VIN_CHG is protected solar output for FUTURE charger PowerPath.
> It is NOT joined to converter SYS_PWR_PERMITTED in this schematic.
> Source output bank98uF nominal; downstream/source energy remains unqualified.

> 2026-10-24: PRIOR FUTURE-CHARGER / SEPARATE-SYS NOTE IS OBSOLETE: VIN_CHG now feeds Q300/R300 PowerPath.

> PV fixture <=1A; raw reservoir <=1uF;
> harness<=1uH;60V abnormal test only.
> SMBJ60A is not a blanket80V clamp.
> Snubber>=2uF effective through60V;
> actual source energy/hot leakage open.

> SYS is connected only through real PowerPath devices; source-loop/startup and BMS/RBF acceptance remain open.

> S03 native severity /S11 field presentation APIs remain open. Existing Panasonic review candidate reused.
> No hot-SOA, arbitrary-source, physical-fit or complete EPS power qualification.

</details>

## Retired recovery rail protection

The former clamp and disconnect circuit is detached from the CAN A project hierarchy. Its sheet and notes are retained as a design record. Stack `+5V` now comes directly from the existing TPS552872 converter. The regulator itself provides the active protection for this rail. [Archived schematic](rail_protection.kicad_sch)

> Keep converter feedback and RAW bank upstream of the disconnect.
> REC5_FAULT is active low. PA6 resets through R623/Q609.
> Require 5 ms load admission, 20 ms settling and local rail qualification.
> Use a 2 ms reset and at least 10 s cooldown. Restore ≤0.5 A startup load.
> Protected bank requires ≥112 µF bulk and ≥48 µF low-ESR ceramic. External load capacitance ≤100 µF.
> Open checks include low-VCC clamp accuracy, hot SOA and consumer voltage-time limits.

<details>
<summary>Earlier requirements and review notes, including the retired protection stage</summary>

> DEVELOPMENT: low-VCC FB accuracy, hot SOA and actual loads remain unqualified.

> Three FETs per function reduce loss; equal linear-fault sharing is not assumed.

> REC5_FAULT:active-low global to MCU PA7; single47k R619 pullup to essential+3V3.
> SHDN/ENOUT intentionally NC. Reset PA6 acts through47k R623 and Q609.

> Protected bank:2x100uF hybrid+8x22uF ceramic nominal.
> Require>=112uF bulk /<=0.4ohm cold and>=48uF low-ESR ceramic;external<=100uF.
> Actual cap/magnetic/pulse/source bounds and consumer voltage-time limits remain open.

> 5V0_RECOVERY_REG is actual converter output; converter FB and RAW bank stay UPSTREAM.
> R625=330ohm bleed; C632=100nF timer; C626=10nF gate slew; R617/R618=3.57k/1.11k.
> Require5ms heavy-load admission plus20ms settling and local rail qualification.
> 2ms UV reset never bypasses cooldown:>=10s development wait; restore<=0.5A startup state.

> INTEGRATION IS NOT QUALIFICATION. Low-VCC clamp accuracy and hot linear SOA remain conditional.
> Autonomous3V3 OV containment is absent. S03/S11 API limitations and reused-part review gates remain open.

</details>

## Charger PowerPath

Page 8 · [charger.kicad_sch](charger.kicad_sch)

> 2S charger and PowerPath. Charge setting is approximately 0.97 A.
> Input current regulation needs separate source interruption. Keep Kelvin sensing after RBF.
> Keep raw BMS VSS separate from system GND. Use the independent Semitec 103AT-2 pack thermistor.
> Open checks include the 35 V charger-to-pack fault, weak-solar MPPT, shared startup,
> minimum effective capacitance/inductance, hot SOA and temperature sensing.

<details>
<summary>Detailed requirements and prior review notes</summary>

> DEVELOPMENT CHARGER: 2S straps; ~0.97 A charge setting; input servo is NOT a source-current breaker

> OPEN: 35 V charger failed-short path to pack is NOT autonomously contained.

> BATT_PERMITTED = future protected + interlocked 2S source fixture; all Kelvin sensing stays after RBF.

> No raw BMS VSS joins system GND. Pack thermistor is separate Semitec103AT-2; no dummy/bypass.

> Input MPPT/weak-solar loop, shared startup, minimum effective C/L, hot SOA and sensor limits remain open.

> SYS flag now models real passive PowerPath output; BOOST flag = internal diode + SW bootstrap energy.

> No autonomous 3V3 OV or final BMS/RBF hardware is implied. Custom-field S11 presentation remains API-limited.

</details>

## 2S pack protection

Page 8 · [bms_protection.kicad_sch](bms_protection.kicad_sch)

> Demo assembly leaves R53, R56 and R58 unpopulated. U7 pins 22, 21 and 20 are unused LED outputs. Keep the display disabled during commissioning.

> Keep R200 as the sole raw-to-system ground join. Use differential probes and keep USB/debug ground off the raw side.
> J200 is sense-only. Use two independent 103AT-2 NTCs. Configure TS1/TS2 for cell temperature.
> Keep PROTECTED_PACK separate from BATT_PERMITTED across the external RBF/permission boundary.
> Require ≥2.2 µF effective at PBI. Qualify both isolated bus rails ≥3 V for 1 ms before polling at 100 kbit/s.
> Commissioning, DSG clamp/SOA and the 35 V charger-to-pack fault remain open.

<details>
<summary>Detailed requirements and prior review notes</summary>

> PROTECTED_PACK is BEFORE future physical RBF.
> BATT_PERMITTED remains separate; NO jumper.
> 35V charger-to-pack fault is NOT contained.
> BQ configuration/pack thresholds uncommissioned.

> Retained raw-cell domain; source is external cells/simulator.
> R200 is the ONLY intended metal join to system GND.
> No USB/debug ground across shunt; use differential probes.
> Main-current connector/fuse and pack construction remain TBD.

> 300R precharge: <=28.9mA at8.526V illustrative bound.
> 8.526V is a sizing case, not an accepted pack OV limit.
> No bypass around DSG or future RBF. Hot/pulse/SOA open.

> Q203: low-Vth ground-gate development choice.
> Reverse hotplug / cold gate / hot SOA remain open.

> ISOLATED BUS POWER CANDIDATE
> 3V3_BMS_ISO now supplies
> ISO1540 side2 and pullups.
> RAW/system returns remain
> separate across the shunt.
> Prior shared-positive supply
> has been removed. Gauging,
> startup, calibration and
> fault/PVT acceptance OPEN.

> DSG short VGS can exceed20V; clamp / survival NOT accepted.

> PBI needs >=2.2uF EFFECTIVE; C203 is conditional on bias/temp.
> BAT reservoir hold-up / diode hot leakage remain open.
> CG = Q203 reverse-charger clamp gate; ground bias1k.

> 100kbit/s: side1 <=40pF, side2 <=200pF.
> Both sides >=3V +1ms before polling.
> Reserve 13.8mA IC +3.431mA pullups.
> Static margins only; no rail-step proof.
> Isolated supply is a development candidate.

> TI SLUSCS4C Fig9-13: common-drain CHG/DSG arrangement.
> 2S: VC4/3/2 short AFTER top100R; VC1 reads midpoint.
> SRP raw side / SRN system side; C202 is differential filtering.
> No secondary fuse or PTC selected; permanent-failure policy TBD.
> TS3/4, PRES/DISP/PTC/PTCEN and display disabled in configuration.

> R200=2mOhm1%50ppm/K1WP70; Kelvin termination/pulse/cold open.
> 10M pulls retain TI driver-test load; hot leakage/turn-off open.
> FUSE/BTP tie VSS perTI; output ERC retained, no type weakening.
> Flag diamonds model actual raw sources/passive/internal paths.

> J200 SENSE ONLY:1RAW- 2MID 3RAW+ 4TS1 5RAW- 6TS2 7RAW-.
> Two independent103AT-2 NTCs; quiet raw returns, no MCU bypass.
> TS1/TS2 cell mode; TS2 default FET mode must change; commissioning TBD.

> S03/S11 API limits remain. Ratings saved in metadata/BOM; review marker retained. Not fabrication/flight qualification.

</details>

## Archived UART debug

[Former UART sheet](uart_debug.kicad_sch). The direct Tag-Connect provides programming and debug access on this copy. The notes below describe the former buffered UART.

> J800.1 ground, J800.2 EPS TX and J800.3 EPS RX. Use an independently powered 3.3 V TTL adapter.
> Use 115200 baud. Qualify idle-high and ignore absent-port BREAK/error indications.
> Measure input slew ≤10 ns/V. Budget ≤50 pF cable/pad load and ≤10 µA adapter input leakage.
> Open checks include connector ESD/abuse, harness fit, brownout and backfeed.

<details>
<summary>Detailed requirements and prior review notes</summary>

> MCU PA2(.9) TX -> U800A -> J800.2; J800.3 -> U800B -> PA3(.10) RX.
> J800.1 is GND. NO supply pin; independently powered TTL adapter only. No RS-232 levels.

> ADAPTER / HARNESS CONDITIONS
> 3.3V TTL UART; VOH>=2.4V, VOL<=0.4V under load.
> Adapter input leakage<=10uA; connector/cable load<=50pF.
> U800 input transition <=10ns/V must be measured.
> 115200 baud does not establish edge-rate or error-rate acceptance.

> POWER-OFF SCREEN IS CONDITIONAL
> Ioff<=2uA is specified at VCC=0 only.
> 68k output bleeds: ~0.136V at2uA.
> R806 rail bleed: ~0.273V at4uA assumed total.
> These are leakage-budget screens, NOT brownout proof.
> Undefined0..1.65V / combined interfaces / RBF still open.
> Reserve1.2mA static plus dynamic current.

> TX input pull-up is board-local only.
> RX input pulls DOWN to avoid a direct external-to-rail resistor path.
> Absent adapter reads BREAK; firmware must qualify idle-high / ignore absent-port errors.

> U800C: VCC physical5 / GND physical2.
> Stock power-unit field anchors cross pin strokes; field-position API unavailable.
> C800 local bypass; R806 is the deliberate permitted-rail bleed.

> DEVELOPMENT ONLY: connector ESD/abuse, physical harness fit, input slew and brownout/backpower acceptance remain open.
> S03 severity / S11 visible field styling / inherited pagination API limits retained. No real PCB synchronization.

</details>

## Isolated BMS supply

[Sheet 11](bms_isolated_power.kicad_sch) · [Open bench checks](README.md#what-to-review)

U9 limits the branch from essential +3V3. R66 feeds U10 pin 9. U10 generates 3V3_BMS_ISO directly for the pack side of U8. U11 and the intermediate isolated 5 V rail are retired. Keep the raw and system returns separate except through R44, formerly R200. The BMS itself has battery-derived supplies.

With PD3 released, R62 requests startup without firmware. The STM32 shares U9's source. At zero +3V3 telemetry is unavailable. Check inrush, EN loading, latch behavior and any partial-power feeds before promoting this trial. The current schematic and trial review supersede the historical references below.

## CAN branch power

Page 12 · [can_branch_power.kicad_sch](can_branch_power.kicad_sch)

> U1100 feeds CAN A VCC/VIO and its local reservoir.
> STB high or floating at reset powers the branch off. STB low enables it.
> Wait 20 ms provisionally before CAN use. Wake requires a powered transceiver.
> Use the FAULT test point for bench diagnosis.
> Source, short, discharge and temperature checks remain open.

<details>
<summary>Earlier dual-CAN requirements and review notes</summary>

> Shared essential +3V3; each TPS2553 latch-off branch feeds only its own TCAN VCC / VIO and local reservoir.

> Control and recovery

> Development limits — not system fault acceptance

> EPS_CAN_x_STB HIGH (reset/default): inverter LOW, branch OFF.
> STB LOW: branch enabled; wait provisionally 20 ms before bus use.
> Disabled channel cannot wake on CAN. FAULT is a bench testpoint only.
> 1k TXD / RXD / STB series parts and MCU-side pulls are on CAN interfaces.
> Output flags describe actual TPS energy through passive 1 ohm filters.

> Conditional nominal models do not qualify arbitrary input / TPS-OUT shorts,
> PVT / thermal / fast response / healthy-channel survival or full discharge.
> RXD static high margin is about 68 mV under the stated load assumptions.
> Inverter threshold guard uses adjacent supply rows, not a 3.3 V guarantee.
> No production PCB synchronization or flight qualification.

> New precision resistors: TNPW0603, 0.1%, 25 ppm/K, 0.110 W general P70.
> Post-switch 1 ohm: CRCW12061R00FKEAHP, 1%, 100 ppm/K, 0.75 W P70.
> 100 nF: GRM188R72A104KA35D, X7R, 10%, 100 V, 0603.

> S11 instance sourcing fields are saved; exact orientation-aware display / font
> and TPS library field anchors remain API presentation limitations.
> TI inverter uses accepted generic hand-solder lands; reserve >=4.76 x4.05 mm
> for package flash + clearance. Mechanical / assembly acceptance remains open.

</details>

## SWD service

Page 13 · [swd_service.kicad_sch](swd_service.kicad_sch)

J3 retains the TC2030 no-leg pad pattern and TC2030-CTX-NL cable map. The bench design uses direct SWD wiring.

| J3 pad | Connection |
| --- | --- |
| 1 | Essential `+3V3`, target-voltage sense |
| 2 | `EPS_SWDIO` to U100 PA13, pin 24 |
| 3 | `EPS_NRST` to U100 PF2/NRST, pin 6 |
| 4 | `EPS_SWCLK` to U100 PA14, pin 25 |
| 5 | System `GND` |
| 6 | SWO unused |

Use a 3.3 V probe and power the EPS from its own supply. Connect the probe with the EPS powered. Unplug it before powering down or testing hardware inhibits. Start at 100 kHz and verify programming and connect-under-reset on the bench.

R1203–R1205 retain the target biases, and C112 retains reset filtering. C1200/C1201 and R1207 remain across the shared `+3V3` rail. The existing physical requirements still apply to J3, including paste-free contact pads, three alignment holes, at least 0.508 mm clearance to other signals, and cable and underside access checks. The front-layer keepout disallows tracks between the contact disks and retains the via and pour exclusion. Route the SWD traces outward from the contact rows. [Tag-Connect footprint drawing](https://www.tag-connect.com/wp-content/uploads/bsk-pdf-manager/2019/12/TC2030-IDC-NL-Datasheet-Rev-B.pdf#page=1)

<details>
<summary>Earlier supply-qualified SWD design</summary>

> 3.3V probe; NO TARGET POWER. Initial100kHz.
> Loaded VOH >=2.4V / VOL <=0.4V; signal <=3.6V.
> VTref <=1mA; digital leakage <=10uA; cable/pads <=50pF.
> Assert NRST >=10ms AFTER supply qualification; verify actual probe.

> 0603
> 0.110W P70
> 0.1%

> 0603  0.110W P70  0.1%

> Target pulls stay on MCU side of330ohm paths.
> C112100n reset bypass remains on controller page.

> J100: TC2030-CTX-NL external cable; PCB contacts/holes only.
> 1 VTref /2 SWDIO /3 NRST /4 SWCLK /5 GND /6 unused SWO.
> No fitted header. Native assembly-BOM exclusion API unsupported.

> X7R
> 10%
> 100V
> 0603

> Flag models actual passive-switched +3V3.
> No external power source. ERC bidirectional/
> power-output type joins are documented.

> OPEN: rapid collapse/brownout, all-path injection/leakage,
> ESD/ground offset, probe/cable timing/turnaround and PVT.
> Ioff +/-2uA is specified at VDD=0, not a floating brownout rail.
> TPS assertion20us /hysteresis29mV are TYP only.

> U1201: separate supply-good; no MCU/firmware/NRST enable dependency.
> K33 falling2.857–2.974V; release120–350ms; low-VDD load /collapse limits OPEN.

> DEVELOPMENT ONLY. Stock lands differ from TI examples: reserve TMUX7.70x5.90mm /TPS3.86x4.04mm full flash +clearance.
> Tag: NO PASTE; central no-routing area; >=0.508mm other-signal clearance; verify cable/underside access. 16mm stack gap is not cable fit proof.
> S11 OPEN: saved fields verified; exact field anchors/font/visibility API unsupported. Adjacent parameter callouts are the available presentation path.

</details>

## Archived rail ADC telemetry

[Former ADC sheet](rail_telemetry.kicad_sch). The four rail ADC inputs are absent from the active design. The notes below describe the former monitor.

> Use the loaded divider gains. The 10 nF C0G filters are ahead of the analog switch.
> PA0/PA1/PA4/PA5 in analog mode, no pulls. Start at 10 Hz and calibrate after power-up.
> Use 160.5 ADC cycles at ≤35 MHz. Rearm after >100 µs idle and discard the first sample after a change.
> Wait ≥2 ms after switch qualification or a large rail step. Keep the rail qualifier independent.
> Telemetry is for observation. Qualify ADC timing, leakage, reference accuracy and brownout behavior.

<details>
<summary>Detailed requirements and prior review notes</summary>

> Telemetry is NOT autonomous protection. 10nF C0G filters are BEFORE the switch.
> The47k ADC bleeds load each divider; use calculated loaded gains.

> PA0/PA1/PA4/PA5: analog mode, no pulls. Start10Hz scan.
> 160.5-cycle sampling, fADC <=35MHz; calibrate after power-up.
> Honor ADC regulator/reference startup; rearm after >100us idle.
> Discard first conversion after channel changes; wait >=2ms
> following switch qualification or large rail transition.

> OPEN: actual settling/crosstalk, reference/VREFINT accuracy,
> all-path injection/leakage and rapid/slow brownout/PVT.
> Ioff +/-2uA atVDD=0 is not a floating/brownout bound.
> TPS assertion20us /hysteresis29mV are TYP only.
> Dedicated qualifier; no shared SWD control or MCU permission.

> DEVELOPMENT: SYS/BATT <=60V, protected5V <=6V, essential3V3 <=3.6V are imposed ceilings, NOT arbitrary-fault survival.
> S11 native passive fields are visible; stock mapped lands reused; TMUX7.70x5.90mm/TPS3.86x4.04mm reservation.
> No ADC value authorizes power. RBF,3V3 OV, charger-to-pack fault, coupled startup / hot SOA and commissioning remain OPEN.

</details>

## Stack interfaces

Page 15 · [stack_interfaces.kicad_sch](stack_interfaces.kicad_sch)

> EMBER stack interface
> CAN A uses H1.1 (L) and H1.3 (H). H1.2/.4 have no EPS circuit attachment.
> Shared +5V uses H2.25/.26, +3V3 uses H2.27/.28, and switched PAYLOAD_POWER uses H2.45/.46.
> Unattached pins pass through. IHU R10 H1.41/.43, H1.49 and retired H1.50 have no EPS attachment.
> Retain the coordinate-preserving F.Cu footprint mapping. A native flip mirrors pad order.
> Open checks include connector face/mating, tolerances and the H2.31 analog/return allocation.

<details>
<summary>Detailed requirements and prior review notes</summary>

> CURRENT EMBER STACK — PROVISIONAL PLACEMENT
> CAN: LibreCube H1.1 A_L, .2 B_L, .3 A_H, .4 B_H.
> Power: retained fabricated EMBER H2 assignments; no blanket LibreCube power migration.
> Other pins pass through physically; NC flags mean no EPS circuit attachment.
> H1.50 retired in IHU R10; EPS has no local attachment.
> H2.31 analog/return allocation and header mating tolerances remain REVIEW HOLDS.

> MECHANICAL HOLD: reused COMMS footprint is coordinate-preserving on F.Cu.
> Historical EPS used B.Cu with another local pad handedness. A native flip mirrors pin order.
> 104 physical pad coordinates match preserved boards; connector face/mating is NOT accepted.
> IHU R10 H1.41/.43 I2C and H1.49 alert currently have no EPS attachment; agreement held.

</details>

## Commanded payload supply

Page 16 · [payload_power_simple.kicad_sch](payload_power_simple.kicad_sch)

> Switched payload power
> CAN A request → EPS PB15 → TPS26630 → PAYLOAD_POWER on H2.45/46.
> Keep PB15 low through reset. MODE open selects latch-off.
> Cycle command low to clear the latch. PGTH is grounded.
> PGOOD, FLT and IMON are unwired. Measure PAYLOAD_POWER at TP11.
> The 4.185–4.815 A limit is a datasheet test-point range.
> Qualify actual inrush, cold start, brownout, discharge, hot SOA,
> reverse energy and harness transients. Essential power is on a separate rail.

<details>
<summary>Detailed requirements and prior review notes</summary>

> TPS26630 switch + reverse-blocking FET. No lease, fresh-arm latch, flag handshake or camera trigger.
> EPS MCU PB15 drives only this local switch. IHU R10 retires PAYLOAD_EN on H1.50; no EPS attachment.

> MODE open: device overcurrent latch-off; cycle command LOW to recover.
> PGTH grounded: disable fast transient restart; PGOOD/FLT/IMON unused.
> C1405 omitted with the removed asynchronous logic; SHDN remains resistively default-low.

> DEVELOPMENT VALUES — NOT GUARANTEED LOAD RATINGS
> R1400 = 4.02k: device table 4.185–4.815 A at specified test point.
> UV/OV thresholds, C(dVdT), hot SOA and downstream inrush require budget review.
> Reference/diode clamp is retained from prior verified power-stage draft.

> OPEN ELECTRICAL HOLDS
> Turnoff residual energy/discharge, allowed reverse energy and harness transients.
> Cold startup/brownout/precharged output and firmware defaults require validation.
> No hardware fault memory across power loss is claimed.
> Essential +3V3 / IHU / CAN are outside this switched branch.

> Input power flag describes the passive Q1400 supply path for ERC;
> it does not certify the external pack-permission link or startup behavior.

</details>

## Power and isolation boundaries

Page 17 · [power_connectors.kicad_sch](power_connectors.kicad_sch)

> Power and isolation boundaries
> J4 takes raw 2S2P pack power. J2 carries cell taps and thermistor sense.
> J4 uses the keyed vertical XT30. Pad 2 (+) is BATT_RAW and pad 1 (−) is GND_BMS_RAW in the schematic and PCB. Verify the assembled pack harness polarity before power-up.
> J5 links the protected pack side and the permitted battery bus through the external inhibit.
> Provide physical RBF/deployment isolation outside the EPS. Keep that link free of MCU bypasses.
> J7–J10 are the X+, X−, Y+, Y− JST PH inputs. Each panel has its own blocking diode.
> J6.2 sends combined panel positive through the external solar inhibit. J6.1 returns SOLAR_PERMITTED.
> H3–H6 match the Altium battery-holder pattern: four grounded 3.00 mm plated holes, 5.00 mm pads, 55.00 × 43.00 mm center spacing.
> Open checks include fuse/contact interrupt and I²t, harness impedance, residual discharge,
> pack BMS settings, hot MOSFET SOA and connector polarity, fit and retention.

### Top-side assembly placement review

The X+ edge is on the right in the front placement review. J4 and its pack legend moved to that edge on the underside. J4 pad 1 is at (191.00, 72.25) mm and pad 2 is at (186.00, 72.25) mm. The four solar connectors and holder holes remain fixed. The new position passes the same PCB clearance checks as the previous placement. Confirm the mated XT30 and harness bend in the actual stack.

J5 and J6 currently expose separate current-carrying loops. The proposed replacement is one guided side-entry RBF pin operating two independent contacts on the top side. Each contact opens its source's hardware enable when the pin is inserted. The power devices and enable bias must turn off when the control loop opens and must start from their upstream sources. Dispenser switches remain separate. The proposed guide crosses the existing D604 area in a flat top view. Confirm the guide height and travel against the chassis, nearby parts, and dispenser access before selecting or placing the switches.

- J100 is on the front with its original six pin nets and embedded keepout. C512 shifted 0.25 mm to clear its courtyard. Check cable-head access with the stack assembled and underside access if using a retaining clip.
- J4–J6 are on the back along the upper edge. Their through-hole pads remain present on both copper layers.
- J4 is the vertical AMASS XT30UPB-M battery entry. Its KiCad courtyard is 11.20 × 6.20 mm. Pad 2 is the positive contact on the square end of the keyed shell. Pad 1 is the negative contact on the beveled end. Check the mating plug, cable bend and pack clearance. [AMASS drawing](https://atta.szlcsc.com/upload/public/pdf/source/20260713/B8C3F211F022CF9CC8597A144B6F22D9.pdf#page=2)
- J5 is the right-angle Molex Micro-Fit 3.0 43045-0200. Pin 1 is PROTECTED_PACK out to the battery inhibit. Pin 2 returns BATT_PERMITTED. Check the selected terminals and wire against total battery current and the inhibit contact requirements. [Molex part data](https://www.molex.com/en-us/products/part-detail/430450200)
- J6 is the vertical JST XH B2B-XH-A(LF)(SN). Pin 2 sends combined solar positive to the external inhibit. Pin 1 returns SOLAR_PERMITTED. Its mating housing is distinct from the JST PH panel connectors. [JST part data](https://www.tme.eu/en/details/b2b-xh-a/raster-signal-connectors-2-50mm/jst/b2b-xh-a-lf-sn/)
- The 34 existing track segments, outline, battery mount pattern, and four solar inputs were preserved. This is a placement review. Mechanical access with the mated connectors and routing remain open. The front and back silkscreen have been cleaned up. Connector functions, J4 polarity, pin 1 indicators, and the SWD marking are visible. Crowded reference designators are available on fabrication layers.

<details>
<summary>Detailed requirements and prior review notes</summary>

> POWER / ISOLATION BOUNDARIES — PROVISIONAL EXTERNAL INTERFACES
> J1500: raw 2S2P LG MJ1 pack power. J200 remains cell/thermistor sensing only.
> J1501: external series permission link between protected pack and charger/payload inputs.
> This connector does not constitute a qualified RBF, deploy switch, fuse or energy clamp.
> J1502: externally permitted solar source; independent source isolation must be reviewed.
> No ideal short or MCU override is drawn across J1501.

> RELEASE HOLDS: contact/fuse interrupt and I²t; wiring resistance/inductance; residual discharge;
> pack BMS settings and hot MOSFET SOA; connector polarity/retention/keepouts and mating harness.
> Existing charger, BMS, recovery and essential rail circuits remain integrated as development candidates.
> These holds block electrical release, not review of provisional component placement.

</details>
