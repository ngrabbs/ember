# PAYLOAD compute 3.3 V supply review

**Hold for two changes before ordering.** Keep U8 and L1 as the prototype starting point. First condition the reset signal into U15/U16. Then widen the shared 3.3 V feed and reduce Wi-Fi switch loss, unless the actual card can be qualified on the existing path. The reset issue affects every configuration. The card is for ground testing.

This review covers the [C54 board](https://github.com/ngrabbs/ember/tree/1b93e1ee206091533b547b2ff63de2d5648196a5/hardware/payload_compute/kicad/payload_compute_20261124) and its matching KiCad XML netlist, filled copper and drill exports. Board SHA-256 is `dca6d5805126836cae930b5d365e7152b910d076144d88f07bd8b809a1b7d1f6`. The [calculation script](design/validation/rail33.py) reproduces the sensitivity estimates from the extracted resistance coefficients. The board remains unchanged. All voltage and timing results below are calculations pending bench validation.

## Loads and operating modes

[EPS Rev B](../eps/rev_b/design-history.md#commanded-payload-supply) switches battery power to H2.45/46. U8 and the [5 V converter](FiveVolt.md) share that source. The old shared stack 3.3 V budget does not apply.

- U8 and L1 feed 3V3_AON while the switched battery is present. This powers the reset, handshake and control logic and supplies U19 and U20. U20 derives 1V8_CARRIER for U12.
- U3 asserts CARRIER_IO_PERMISSION_AON once the module request and reset release are high. U19 supplies 3V3_CARRIER to U10, U11, CAN U22, J4/J5/J6 pin 15 and Wi-Fi switch U6. U20 enables at the same time. Camera enables have pull-ups.
- U23 passes carrier voltage to U6 EN during permission. R13 pulls EN down otherwise. The old MCU_WIFI_REQ note on sheet 3 is stale. There is no separate software power gate in the exported circuit. J1 pins 2, 4, 72 and 74 receive 3V3_WIFI.

Retain the planning allowances of 0.30 A per [InnoMaker camera](https://www.inno-maker.com/product/cam-mipi296raw-trigger/), 1 A for the [default dev-kit Wi-Fi family](https://forums.developer.nvidia.com/t/may-i-know-what-is-vendor-for-wi-fi-chipset/332454) and 0.60 A combined for all other 3.3 V loads and reserve, including the LDO input. These are test allocations. The installed card revision, peripheral startup, powered idle, association, transmit and camera maxima are unknown.

| Ground mode | U8 current to test |
| --- | --- |
| Three cameras acquiring | 1.50 A plus powered Wi-Fi idle |
| Wi-Fi transferring | 1.60 A plus all three powered camera idle currents |
| All allocations together | 2.50 A. This leaves 0.50 A below the converter rating before inrush or thermal derating. |

Sequential workloads reduce activity overlap. All peripherals can start together. Keep the no-card case separate.

## Reset release needs conditioning

[U14 TPS3808G33](https://www.ti.com/lit/ds/symlink/tps3808.pdf) senses AON on pin 5, with MR and VDD tied to AON. CT is open for a specified 12–28 ms delay under the data sheet conditions. The 3.07 V threshold, ±1.5% accuracy and 2.5% maximum hysteresis give a conservative 3.116 V falling and 3.194 V rising ceiling. The initial low CCM corner below leaves **62.5 mV for rearming**. Estimated AON plane loss from the feedback pickup to the sense via is about 3.2 mV in the stress solve. Ground offsets, ripple, startup in light-load mode and dynamic loads still matter. Once released, the falling threshold governs reset assertion.

The separate edge-rate problem is more immediate. U14.1 is open drain. R29 (10 kΩ) drives U15.6 and U16.6 over 26.37 mm of routed copper and two vias. Each [SN74LVC1G11](https://www.ti.com/lit/ds/symlink/sn74lvc1g11.pdf) lists 3.5 pF typical and a 10 ns/V maximum transition time per volt at 3.3 V. Using just the two inputs gives a 70 ns time constant. At 3.328 V the 0.8 to 2.0 V rise takes 45 ns, averaging **37.6 ns/V**. Board and supervisor capacitance add to this estimate. The reset delay does not sharpen this edge.

**Preferred fix.** Keep R29 at the supervisor and insert a noninverting, AON-powered [Schmitt buffer](https://www.ti.com/lit/ds/symlink/sn74lvc1g17.pdf) before both inputs. Check low-supply behavior and reset polarity, then recheck the U17 clear and start-clock sequence. Even with only 7 pF, meeting 12 ns across that interval by pull-up alone takes about 2.66 kΩ or less. That needs more sink current at 3.4 V than U14's 1 mA low-output test covers. Avoid relying on a resistor-only change.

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

![Voltage drop on the saved plane and the proposed wider feed](design/validation/rail33.png)

The saved In3 carrier feed narrows to about 2.2 mm around Y = 84–92 mm before via clearances. Under the 2.5 A stress allocation the median drop across the feed rises from about 16 mV at Y = 82 to 48 mV at Y = 94. That section is common to the camera and Wi-Fi loads.

| Positive path, hot copper sensitivity | Saved | Wider feed concept |
| --- | ---: | ---: |
| AON feedback pickup to U19 input vias | 4.1 mV | 4.4 mV |
| U19 at 6 mΩ, 2.5 A | 15.0 mV | 15.0 mV |
| Carrier plane to U6 input vias | 57.4 mV | 34.3 mV |
| Carrier plane to camera vias, separate branches from U19 | 63.0–64.6 mV | 39.9–41.5 mV |
| U6 output to J1.2/4, 1 A total and equal contact currents | 7.5 mV | 7.5 mV |
| Remaining for U6 and all unmodeled drops at J1.2/4, using 3.2565 V | **37.5 mV** | **60.2 mV** |

The saved camera vias would see about 3.173–3.174 V before connector, cable and return loss. U22's supply via would see about 3.181 V against the [TCAN334G](https://www.ti.com/lit/ds/symlink/tcan334.pdf) 3.0–3.6 V range. Verify at the camera ends and CAN pins under load. Confirm camera limits independently.

[U19 TPS22990](https://www.ti.com/lit/ds/symlink/tps22990.pdf) lists 3.9 mΩ typical and 6 mΩ maximum with 3.3 V bias and input at its 200 mA, 5 V ON test point. [U6 TPS22919](https://www.ti.com/lit/ds/symlink/tps22919.pdf) lists 90 mΩ typical and 150 / 200 mΩ maxima at 25 / up to 85 °C for 3.6 V and 200 mA. These are sensitivity inputs. Neither table guarantees the modeled operating point. A 1.5 A switch rating alone cannot establish the card voltage.

| Saved board at low initial CCM corner, hot copper, 1 A Wi-Fi | U6 at 90 mΩ | 150 mΩ | 200 mΩ |
| --- | ---: | ---: | ---: |
| Wi-Fi alone, optimistic lower load | 3.128 V | 3.068 V | 3.018 V |
| Plus 0.60 A reserve, zero camera idle | 3.110 V | 3.050 V | 3.000 V |
| Plus reserve and 0.90 A cameras | 3.083 V | 3.023 V | 2.973 V |

For comparison the full allocation at 3.328 V, 18/36 µm copper at 20 °C and typical switch values gives about **3.182 V**. A room-temperature prototype can appear healthy while the low corner misses the screen. All results omit ground drop, barrels, contacts, unmapped surface paths, transient losses and unequal sharing.

**Design tradeoff.** Widening alone saves about 23 mV. With an illustrative 40 mV reserved for remaining losses, the wider feed permits about 20 mΩ for U6 at 1 A, falling to about 8 mΩ with the extra 100 K divider sensitivity. Recompute this target with the actual card specification, load and temperature. Retain short protection, controlled startup, off isolation and discharge when selecting a lower-loss path. Verify reverse current. Alternatively, demonstrate a sufficiently low card peak. For example, even assuming zero camera idle and 90 mΩ, keeping the 0.60 A reserve and 40 mV allowance limits the saved path to about 0.49 A in this model. Do not raise AON without checking every powered device at the high corner.

### How to repeat the copper comparison

Use a four-neighbor resistor mesh on each filled polygon with same-net via annuli, omitting drill cores. Drive equal currents within each via cluster and average its contact potentials. Sheet resistance in mΩ per square is 17.24 × [1 + 0.00393 × (T − 20)] / thickness in µm. The hot case uses 15 µm inner and 30 µm outer at 80 °C. Both copper cases are assumptions. The saved U19-to-U6 drop was 58.0, 57.2 and 57.4 mV on 0.125, 0.10 and 0.08 mm grids. The table uses 0.08 mm. The script uses 0.10 mm transfer coefficients for varying loads.

- On AON, inject at the three X = 124.30 mm L1 bank vias. Sense at (116.90, 92.95) and (160.90, 76.20). Draw at the two X = 125.65 mm U19 input vias.
- On carrier, inject at (129.13, 71.39), (129.32, 72.12) and (131.75, 72.05). Draw 1 A at the U6 pair at Y = 135.91, 0.30 A each at the J4/J5/J6 pin 15 vias, and lump the entire 0.60 A reserve at (122.78, 126.965) near CAN to stress the shared feed. This deliberately routes even the AON reserve through U19 for this case. It does not predict CAN current or actual AON loading.
- Solve Wi-Fi outer fills with tracks and rectangular pad approximations at 0.025 mm. Inject at U6.6. Send half through the back bridge between the via pairs at Y = 138.36 and 139.55 to J1.72/74 and half along the front to J1.2/4. Near and far drops are about 1.3 and 7.5 mV.
- For the concept only, extend the carrier fill through (125.25,80), (127,78.25), (128.7,78.25), (128.7,82), (130.4,83.7), (130.4,95.5), (125.25,95.5) in mm. Trim AON back 0.31 mm from this polygon and clear foreign via lands by 0.325 mm in the added copper. All AON and carrier via centers stayed in their respective connected regions. Actual KiCad refill, minimum features, AON distribution, reference coverage, return current, thermal behavior, DRC and parity need fresh checks before adoption.

## Startup, shutdown and common input

U8 starts automatically during the EPS ramp. Charging 49.1 µF to 3.328 V over the typical 2.5 ms soft start averages 65 mA before loads. This overlaps U18 startup. U19 has 22 nF on CT, 3.3 V bias and 15.3 µF nominal carrier capacitance before external devices. TI's Table 1 uses 5 V bias and stops at 10 nF. Measure the actual ramp. At 1 ms full-scale the onboard carrier capacitors alone would draw about 51 mA. The AON to carrier nominal capacitance ratio is 3.2:1, below TI's 10:1 suggestion for reducing startup dip. C57 is 1 µF locally. Check upstream sag with peripherals present.

U6 has C9 = 1 µF and C8 = 10 µF plus the card. Its typical 1.1 ms rise uses 3.6 V and 0.1 µF. U23 also connects PCIe control signals as permission rises. Verify reset stays asserted through valid card power and reference clock. On shutdown U23 can disconnect the host reset at the same time U6 loses enable. Check for floating inputs and backfeed. U20 has 2.2 µF input and 2.3 µF nominal total output. Verify at least 0.47 µF effective output for [TPS7A20 stability](https://www.ti.com/lit/ds/symlink/tps7a20.pdf).

U21 drives Q1/R49 and Q2/R50 on permission loss. Ideal time to 10% is 53 µs on each rail using 1.5 Ω × 15.3 µF and 10 Ω × 2.3 µF. R49 initially sees about 7.4 W and 85 µJ for the carrier capacitors alone. Verify pulse rating, switch overlap and external capacitance. U6's typical 24 Ω discharge would take 0.55 ms to 10% with C8 alone if its input stayed valid. Carrier collapse weakens discharge. None of these RC estimates establishes a valid off state.

If the **brief** 5 V / 2.64 A peak coincides with 3.328 V / 2.5 A, at 85% efficiency on both converters the combined input is 4.22 / 3.52 / 3.01 A at 6.0 / 7.2 / 8.4 V at the bucks. The [TPS26630](https://www.ti.com/lit/ds/symlink/tps2663.pdf) 4.02 kΩ limit spans 4.185–4.815 A at its 1 V differential test point. Low-battery overlap could reach limiting. Neither actual overlap nor a trip is established. Check pulse duration, battery sag, connector sharing, EPS latch-off and the [cold-start restriction](FiveVolt.md#startup-and-bench-acceptance).

## Bench acceptance order

1. Start with peripherals removed and instrumented loads. Capture EPS TP11, both buck inputs, C23/C24, U14.5 and AON_POR_N at both receivers during cold start, warm restart, slow brownout and abrupt cutoff. Use low-capacitance probes. Require valid logic levels, compliant edges, one intended start and no false reset. Check PFM as well as CCM.
2. Measure U19 input/output, U6 input/output, both J1 power groups, CAN and far camera supplies against local returns. Record current and voltage together at 8.4 V, 7.2 V and the lowest supported running voltage. Test startup, idle, simultaneous camera operation, association, sustained transfer, bursts and load removal. Repeat hot. Check the actual peripheral windows and capture the missed margin before accepting any change.
3. With the selected card check AzureWave Tables 3–5. Check 0.5–5 ms power rise, recommended 50 ms valid power before PERST# release, at least 100 µs stable clock before release, reset assertion before removal and the specified power-off waveform. Verify reset timing at J1.52 directly.
4. Confirm carrier 3.3 V off within 1.5 ms and 1.8 V within 4 ms of module reset loss per sheet 16, using the module's actual off thresholds. Measure Wi-Fi separately. Repeat with EPS cutoff, CAN connected and AON collapsing. Check resistor pulses, reverse current and successful restart. Capture simultaneous Jetson/fan demand and temperature rise before releasing the design.
