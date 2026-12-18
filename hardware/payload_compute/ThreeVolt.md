# PAYLOAD compute 3.3 V supply review

**Prototype status.** The saved board widens 3V3_CARRIER on In3 and uses a lower-resistance Wi-Fi switch. The calculated far socket voltage at 1 A Wi-Fi and 2.5 A combined is 3.186 V at the low initial setpoint with hot copper and 15 mΩ for U6. Card limits, actual peaks, common supply droop, ground loss and fault response still need measurement. Keep the regulator setpoint unchanged.

Board SHA-256 `d850a3a86a089feb831af8602f81417221ceee810784b3c496344126450dafa3`. The [calculation script](design/validation/rail33.py) uses extracted transfer coefficients. The [previous board](https://github.com/ngrabbs/ember/tree/01a06bb3a090630e6b8ed1829576deef5c416345/hardware/payload_compute/kicad/payload_compute_20261124) retains the earlier switch and narrower feed.

## Loads and operating modes

[EPS Rev B](../eps/rev_b/design-history.md#commanded-payload-supply) switches battery power to H2.45/46. U8 and the [5 V converter](FiveVolt.md) share that source. The old shared stack 3.3 V budget does not apply.

- U8 and L1 feed 3V3_AON while the switched battery is present. This powers the reset, handshake and control logic and supplies U19 and U20. U20 derives 1V8_CARRIER for U12.
- U3 asserts CARRIER_IO_PERMISSION_AON once the module request and reset release are high. U19 supplies 3V3_CARRIER to U10, U11, CAN U22, J4/J5/J6 pin 15 and Wi-Fi switch U6. U20 enables at the same time. Camera enables have pull-ups.
- U23 passes carrier voltage to U6 EN during permission. R13 pulls EN down otherwise. There is no separate software power gate in the exported circuit. J1 pins 2, 4, 72 and 74 receive 3V3_WIFI.

Retain the planning allowances of 0.30 A per [InnoMaker camera](https://www.inno-maker.com/product/cam-mipi296raw-trigger/), 1 A for the [default dev-kit Wi-Fi family](https://forums.developer.nvidia.com/t/may-i-know-what-is-vendor-for-wi-fi-chipset/332454) and 0.60 A combined for all other 3.3 V loads and reserve, including the LDO input. These are test allocations. The installed card revision, peripheral startup, powered idle, association, transmit and camera maxima are unknown.

| Ground mode | U8 current to test |
| --- | --- |
| Three cameras acquiring | 1.50 A plus powered Wi-Fi idle |
| Wi-Fi transferring | 1.60 A plus all three powered camera idle currents |
| All allocations together | 2.50 A. This leaves 0.50 A below the converter rating before inrush or thermal derating. |

Sequential workloads reduce activity overlap. All peripherals can start together. Keep the no-card case separate.

## Shared reset and power good

[U14 TPS3808G33](https://www.ti.com/lit/ds/symlink/tps3808.pdf) senses AON on pin 5, with MR and VDD tied to AON. CT is open for a specified 12–28 ms delay under the data sheet conditions. The 3.07 V threshold, ±1.5% accuracy and 2.5% maximum hysteresis give a conservative 3.116 V falling and 3.194 V rising ceiling. The initial low CCM corner below leaves **62.5 mV for rearming**. Estimated AON plane loss from the feedback pickup to the sense via is about 3.7 mV in the updated stress solve. Ground offsets, ripple, startup in light-load mode and dynamic loads still matter. Once released, the falling threshold governs reset assertion.

### Implemented circuit

The earlier 10 kΩ R29 drove the open-drain reset directly into two [SN74LVC1G11](https://www.ti.com/lit/ds/symlink/sn74lvc1g11.pdf) inputs. With 7 pF typical input capacitance alone, the 0.8 to 2.0 V rise averaged 37.6 ns/V against a 10 ns/V limit. The revision removes this path and R29. It adds no IC, bypass capacitor or new part number.

- U14.1 and [U18.3 PGOOD](https://www.ti.com/lit/ds/symlink/tps543620.pdf#page=15) are open-drain outputs. Both now pull down MAIN5V_PG_RAW. U14 permits an external pull-up up to 6.5 V, including a voltage above VDD. R42 pulls to 5V0_MODULE and R43 pulls down. There is no resistor joining the 5 V and AON supplies through this node.
- [U4A SN74LVC3G17](https://www.ti.com/lit/ds/symlink/sn74lvc3g17.pdf) already accepts 5.5 V inputs and has a Schmitt input. Its 3.3 V output MAIN_BUCK_PG_AON now means **both outputs released**. A low reading alone no longer identifies which supply is holding reset. Probe both supplies to distinguish them. The existing names are retained to preserve page connections.
- U15.6 and U16.6 now tie directly to their adjacent AON supply pins. U15.1 and U16.1/3 still receive U4A. In all eight combinations of the two release states and SHUTDOWN_OK_AON, U16 drives the RC network only when both supplies qualify. U15 releases U17 clear only when shutdown is also inactive. U4B, C33, R30/R31 and D1 retain their delayed start and fast discharge functions. The Boolean check excludes propagation and brownout timing.

### Electrical checks and remaining tests

R42 now uses R33's 24.3 kΩ 0603 part. R43 remains 100 kΩ. At 5.25 V and −0.1% R42 the maximum pull-up contribution with the node grounded is 216.3 µA. U14 specifies 0.3 V maximum at 0.4 mA from 1.3 to below 1.8 V VDD and 0.4 V at 1 mA above that. U18 lists 0.5 V maximum at 2 mA and 12 V input. Verify its low level at the actual battery voltages. For comparison U4A specifies at least 0.84 V falling threshold at 3.0 V supply.

At 4.75 V, +0.1% R42, −0.1% R43 and 10.5 µA combined leakage allowance (5 µA U18, 0.5 µA U14 and 5 µA U4), the calculated high is 3.615 V. At 5.25 V with opposite resistor errors and 5 µA sourcing from U4 it is 4.323 V. These are sensitivity cases using data sheet test points. U4's maximum rising thresholds at 3.0 and 4.5 V supply are 1.87 and 2.74 V respectively. The nominal Thevenin resistance is 19.55 kΩ. For a 20–100 pF hypothetical shared line the time to 2.74 V from zero at 3.615 V is about 0.56–2.78 µs. Measure the actual 97.75 mm net. Verify low levels during unequal ramps, especially below the specified logic operating range, with one rail absent, on rapid cycling and during shutdown. Capture U4A output and U17 clear and clock together to check for extra edges, missed starts or unwanted restart.

**Earlier shared reset checkpoint.** SHA-256 `9f9e875618040a544ecbd9b4bdddae8f8aa876abd5e29bffd22b00698ce5b605`. Only the three pin assignments above changed among the 909 retained terminals. R29 and its two terminals are gone. The reused via taps the existing bottom-layer raw signal near U14. KiCad 10 reported zero ERC findings, DRC violations, opens and parity differences on the saved board and after refill. All 48 high-speed transitions retain a ground via within 0.646 mm. Both reference planes cover the high-speed traces outside the 0.55 mm transition disks. The four changed schematic renders cover the index, reset circuit, buck page reference and receiver. The remaining 14 rendered pages matched the previous set.

## Regulator and transient margin

[Diodes AP62300WU-7, DS41958](https://www.diodes.com/datasheet/download/AP62300.pdf) is the 3 A TSOT26 part. Its 4.2–18 V operating range includes the 6.0–8.4 V study range applied at U8. EN floating selects automatic start. C22 is 100 nF from BST to SW. Table 1 gives the fitted 31.6 kΩ / 10 kΩ, 3.3 µH and two 22 µF values for 3.3 V. The optional feed-forward capacitor is absent.

| Check | Calculation and limits |
| --- | --- |
| Setpoint | 0.800 × (1 + 31.6/10) = 3.328 V. With 0.784–0.816 V CCM reference and opposing ±0.1% initial R24/R25 errors, 3.2565–3.3997 V. Applying opposing [25 ppm/K](https://www.vishay.com/docs/28758/tnpw_e3.pdf) drift over 100 K as an additional sensitivity gives 3.2442–3.4127 V. Check feedback current, ground offsets, aging and light-load PFM independently. |
| Ripple | At 8.4 V, 2.64 µH and 750 kHz, 1.015 A peak to peak. At 2.5 A average, peak 3.01 A, valley 1.99 A and RMS 2.52 A. The 3.2 A minimum limit senses the valley. Frequency is typical at the 5 V CCM test point. Check actual frequency and hot inductance. |
| Magnetics and heat | [XAL6030-332MEC](https://www.coilcraft.com/en-us/products/power/shielded-inductors/molded-inductor/xal/xal60xx/xal6030-332/) has 20.8 mΩ maximum DCR at 25 °C and 12.2 A typical saturation current at 30% inductance loss. Estimated winding loss is 0.13 W. U8 conduction alone is 0.36–0.39 W at typical 75/45 mΩ. At 85 °C ambient the data sheet's 70 °C/W test board would allow only 0.57 W to 125 °C junction. Switching, hot resistance and actual board cooling need measurement. |
| Input | C20/C21 are [10 µF each](https://product.tdk.com/en/search/capacitor/ceramic/mlcc/info?part_no=C3225X7R1H106K250AC), about 17.9 µF combined at 8.4 V by the same typical bias interpolation as the 5 V pair. Check about 1.25 A RMS near 50% duty, input ringing at U8.3 and ground bounce at U8.1. C21.1 and VIN are 3.45 mm apart center to center. |
| Output | C23/C24 are [C3225X7R1C226K250AC](https://product.tdk.com/en/search/capacitor/ceramic/mlcc/info?part_no=C3225X7R1C226K250AC), 44 µF nominal locally. Confirm effective capacitance for this exact suffix under bias, temperature, aging and tolerance. Total nominal AON capacitance is 49.1 µF. Remote capacitance has additional impedance. |

Diodes Eq. 12 requires effective capacitance greater than L × ΔI² / [ΔV × min(VOUT, VIN − VOUT)] for equal rise and removal allowances. At 6 V, 3.96 µH and a provisional 50 mV deviation, a 0.5 / 0.9 / 1.0 / 1.9 A step needs **7.4 / 24.0 / 29.6 / 107.0 µF** respectively. A simultaneous abrupt 1.9 A change exceeds even nominal AON capacitance. Actual ramp rates, downstream storage and load steps decide whether this happens. Check overshoot, stability and ripple before adding capacitors. A 50 mV disturbance cannot automatically be accommodated at J1.

## Voltage delivered to the loads

Use the [AzureWave AW-CB375NF Rev D](https://www.giadatech.com/vancheerfile/files/2025/3/AW-CB375NF-Datasheet.pdf) for planning. Its Table 6 gives ±0.165 V for a USB platform. **3.135 V is a provisional comparison floor.** Confirm the PCIe power and noise specification for this card. The I/O voltage table and the WLAN reference table on page 21 do not establish supply or current limits.

![Updated carrier voltage drop and comparison of previous and widened feeds](design/validation/rail33.png)

The two 3.3 V domains still share In3 with 0.30 mm clearance. The new contour of 3V3_AON leaves more room for the switched feed from U19. At Y = 90 mm the nominal carrier width before local obstacles increased from 2.2 to 7.6 mm. Both ground layers remain continuous under the high-speed paths outside the transition regions. The modest increase in AON loss below includes the effect of the changed boundary.

| 2.50 A hot copper calculation | Previous | Updated |
| --- | ---: | ---: |
| AON feedback pickup to U19 input vias | 4.1 mV | 4.8 mV |
| U19 at 6 mΩ | 15.0 mV | 15.0 mV |
| Carrier plane to U6 input vias | 57.4 mV | 27.8 mV |
| Carrier plane to camera vias from U19 | 63.0–64.6 mV | 33.5–35.1 mV |
| Via pair to U6 VIN, 1 A | omitted | 0.76 mV |
| U6 output to J1.2/4, 1 A total, equal contact currents | 7.5 mV | 7.6 mV |
| J1.2/4 using typical switch resistance at low initial CCM setpoint | 3.082 V | 3.192 V |

The earlier switch alone would lose about 90 mV at 1 A using its typical resistance. Even with the new carrier plane, that would miss the provisional card floor. U6 now feeds both J1 pin groups directly on F.Cu. The previous back-layer bridge and its four vias are gone. Both input vias remain. U23, R13, C9, C8, U19, the 5 V bank and the U7 fan switch are unchanged.

[U19 TPS22990](https://www.ti.com/lit/ds/symlink/tps22990.pdf) specifies 3.9 mΩ typical and 6 mΩ maximum with 3.3 V bias and input at the 200 mA, 5 V ON test point. The [previous TPS22919](https://www.ti.com/lit/ds/symlink/tps22919.pdf) lists 90 mΩ typical at 3.6 V and 200 mA. [TPS22992SRXNR, Table 6-1 and Section 7.6](https://www.ti.com/lit/ds/symlink/tps22992.pdf#page=7) gives 8.7 mΩ typical, 12 mΩ maximum through 85 °C and 15 mΩ through 125 °C for 3.3 V input and bias. VIN and VBIAS share the same copper. Use the S suffix with short protection and the RXN footprint. PG is unused, QOD connects to VOUT and ON still follows permission. Treat the resistance values as sensitivities at the actual local voltages and loads.

| J1.2/4 with 1 A Wi-Fi plus 1.50 A other allocation | 8.7 mΩ | 12 mΩ | 15 mΩ |
| --- | ---: | ---: | ---: |
| 3.25649 V source, equal pin sharing | 3.192 V | 3.189 V | 3.186 V |
| 3.24416 V with opposing drift, equal sharing | 3.180 V | 3.176 V | 3.173 V |
| Same drift, full 1 A through far pair only | 3.173 V | 3.170 V | 3.167 V |

At 15 mΩ the initial low case leaves **50.6 mV** for all remaining losses at the far pair. With 100 K opposing drift this falls to 38.2 mV with equal sharing and 31.5 mV with the entire current through the far pair. An illustrative 40 mV allowance would exceed those last two margins by 1.8 and 8.5 mV. Ground paths, contact and via barrel resistance, U19 surface copper, regulator dynamics, aging, card wiring and ripple are outside this calculation. Check the actual card before treating the shortfall as closed. At 3.328 V with 18/36 µm copper at 20 °C and typical switch values, the estimate is 3.282 V.

The low initial case gives about 3.202–3.203 V at the camera vias and 3.210 V at the CAN via. [TCAN334G](https://www.ti.com/lit/ds/symlink/tcan334.pdf) has a 3.0–3.6 V range. Measure at each actual device.

**Fault response changes.** The TPS22992S has short and thermal protection. At 3.3 V bias the high short-current limit is 10 A typical at a drop of at least 1.5 V, versus 3 A typical previously. At a deep short the new switch lists 1.5 A typical with a falling threshold of 0.35 V. The actual fault current also depends on the source and stored energy. The 3 A converter may limit or reset the whole carrier first. Do not rely on selective fault isolation. Verify with a current-limited fixture and representative load before fitting the compute module or card. If the supply must survive a Wi-Fi fault uninterrupted, require dedicated branch limiting and recheck voltage loss and discharge.

**Saved checks.** The updated sheet and board contain 154 electrical components, 408 nets and 913 pin assignments. U6 and C66 account for all terminal changes from the shared reset checkpoint. The index and M.2 page changed, with 16 identical rendered sheets. ERC, saved and refilled DRC with all track errors enabled and schematic parity were clean on both copies. All 48 high-speed transitions retain ground stitches within 0.646 mm. Both signal layers retain reference coverage outside 0.55 mm transition disks. No high-speed tracks changed.

### How to repeat the copper comparison

Use a four-neighbor resistor mesh on each filled polygon with same-net via annuli, omitting drill cores. Drive equal currents within each via cluster and average its contact potentials. Sheet resistance in mΩ per square is 17.24 × [1 + 0.00393 × (T − 20)] / thickness in µm. The hot case uses 15 µm inner and 30 µm outer at 80 °C. Both copper cases are assumptions. The inner-layer results use a 0.08 mm grid. The script uses 0.10 mm transfer coefficients for varying loads.

- On AON, inject at the three X = 124.30 mm L1 bank vias. Sense at (116.90, 92.95) and (160.90, 76.20). Draw at the two X = 125.65 mm U19 input vias.
- On carrier, inject at (129.13, 71.39), (129.32, 72.12) and (131.75, 72.05). Draw 1 A at the U6 pair at Y = 135.91, 0.30 A each at the J4/J5/J6 pin 15 vias, and lump the entire 0.60 A reserve at (122.78, 126.965) near CAN to stress the shared feed. This deliberately routes even the AON reserve through U19 for this case. It does not predict CAN current or actual AON loading.
- Use rectangular pad approximations and the actual outer pours and tracks. Drive the U6 input pair equally and sink 1 A at U6.2. Drive U6.6 at 1 A and sink 0.25 A per J1 pin. On a 0.0125 mm grid the input loss is 0.765 mV and the output losses to pins 72/74 and 2/4 are 1.421 and 7.586 mV. The far loss on a 0.025 mm grid is 7.618 mV. Sinking 0.5 A each at pins 2 and 4 only gives 14.294 mV at the finer resolution.

## Startup, shutdown and common input

U8 starts automatically during the EPS ramp. Charging 49.1 µF to 3.328 V over the typical 2.5 ms soft start averages 65 mA before loads. This overlaps U18 startup. U19 has 22 nF on CT, 3.3 V bias and 15.3 µF nominal carrier capacitance before external devices. TI's Table 1 uses 5 V bias and stops at 10 nF. Measure the actual ramp. At 1 ms full-scale the onboard carrier capacitors alone would draw about 51 mA. The AON to carrier nominal capacitance ratio is 3.2:1, below TI's 10:1 suggestion for reducing startup dip. C57 is 1 µF locally. Check upstream sag with peripherals present.

U6 has C9 = 1 µF and C8 = 10 µF plus the card. C66 is a [1 nF, 50 V C0G 0402](https://www.tme.com/us/en-us/details/c0402c102j5gac/mlcc-smd-capacitors/kemet/c0402c102j5gactu/) timing capacitor. TI recommends a CT capacitor rated for at least 30 V. [Section 7.9](https://www.ti.com/lit/ds/symlink/tps22992.pdf#page=9) lists 1.01 ms typical rise with 3.3 V input and bias, 10 Ω, 10 µF and 1 nF CT. The carrier itself ramps while ON rises. Measure actual inrush and sequencing. U23 also connects PCIe control signals as permission rises. Verify reset stays asserted through valid card power and reference clock. On shutdown U23 can disconnect the host reset at the same time U6 loses enable. Check for floating inputs and backfeed. U20 has 2.2 µF input and 2.3 µF nominal total output. Verify at least 0.47 µF effective output for [TPS7A20 stability](https://www.ti.com/lit/ds/symlink/tps7a20.pdf).

U21 drives Q1/R49 and Q2/R50 on permission loss. Ideal time to 10% is 53 µs on each rail using 1.5 Ω × 15.3 µF and 10 Ω × 2.3 µF. R49 initially sees about 7.4 W and 85 µJ for the carrier capacitors alone. Verify pulse rating, switch overlap and external capacitance. U6's typical 25 Ω discharge would take 0.58 ms to 10% with C8 alone with valid bias. At 100 Ω the same estimate is 2.30 ms. Carrier collapse weakens discharge. Check reverse current with the card attached. None of these RC estimates establishes a valid off state.

If the **brief** 5 V / 2.64 A peak coincides with 3.328 V / 2.5 A, at 85% efficiency on both converters the combined input is 4.22 / 3.52 / 3.01 A at 6.0 / 7.2 / 8.4 V at the bucks. The [TPS26630](https://www.ti.com/lit/ds/symlink/tps2663.pdf) 4.02 kΩ limit spans 4.185–4.815 A at its 1 V differential test point. Low-battery overlap could reach limiting. Neither actual overlap nor a trip is established. Check pulse duration, battery sag, connector sharing, EPS latch-off and the [cold-start restriction](FiveVolt.md#startup-and-bench-acceptance).

## Bench acceptance order

1. Start with peripherals removed and instrumented loads. Capture EPS TP11, both buck inputs, C23/C24, U14.5, MAIN5V_PG_RAW and MAIN_BUCK_PG_AON at both receivers during cold start, warm restart, slow brownout and abrupt cutoff. Use low-capacitance probes. Require valid logic levels, compliant edges, one intended start and no false reset. Check PFM as well as CCM.
2. Measure U19 input/output, U6 input/output, both J1 power groups, CAN and far camera supplies against local returns. Record current and voltage together at 8.4 V, 7.2 V and the lowest supported running voltage. Test startup, idle, simultaneous camera operation, association, sustained transfer, bursts and load removal. Repeat hot. Check the actual peripheral windows and capture the missed margin before accepting any change.
3. With the selected card check AzureWave Tables 3–5. Check 0.5–5 ms power rise, recommended 50 ms valid power before PERST# release, at least 100 µs stable clock before release, reset assertion before removal and the specified power-off waveform. Verify reset timing at J1.52 directly.
4. Confirm carrier 3.3 V off within 1.5 ms and 1.8 V within 4 ms of module reset loss per sheet 16, using the module's actual off thresholds. Measure Wi-Fi separately. Repeat with EPS cutoff, CAN connected and AON collapsing. Check resistor pulses, reverse current and successful restart. Capture simultaneous Jetson/fan demand and temperature rise before releasing the design.
