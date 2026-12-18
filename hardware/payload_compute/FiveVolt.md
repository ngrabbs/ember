# PAYLOAD compute 5 V supply review

**Decision.** Keep the restored nine-capacitor bank for the prototype. Check a fast load rise near battery cutoff before releasing the design. The DC calculations support the 2.64 A brief peak as a test case. They do not establish the voltage during that peak. Its starting current, rise time, duration and repetition rate remain unknown.

## What changed

C54 uses its original schematic and footprint identifiers. It rejoins C46–C50, C52, C55 and C56 across 5V0_MODULE and GND. Existing signal tracks and the feedback pickup at (128.55, 108.00) mm stayed fixed. The 5 V via moved 0.13 mm and the ground via moved 0.49 mm. The top copper connects C54 directly to each via, with center distances of 1.17 and 1.45 mm. The ground via reaches both ground planes. The existing feedback via at (114.62, 104.67) mm still uses a dedicated back trace across the input partition.

KiCad 10.0.0 found zero ERC errors or warnings, DRC violations, opens and schematic parity mismatches in the PR checkout and the working copy. DRC included all track errors before and after refill. All 909 prior pin assignments match. Only two C54 terminals were added. All 48 high-speed transitions have a ground via within 0.646 mm. The adjacent ground fills cover the CSI and PCIe traces outside 0.55 mm transition disks. The [assembly check](Models.md) includes C54.

## Operating assumptions

- [EPS Rev B](../eps/rev_b/README.md) switches the two-cell battery onto H2.45 and H2.46. H2.29–32 are returns. U8 supplies the 3.3 V loads separately. The [project screening range](design/power_budget.md) of 6.0–8.4 V is applied **at U18** for sensitivity analysis. The actual minimum there must include the battery, switch, connector, wiring and board drops.
- Use 4.75–5.25 V at J3 pins 251–260 as the [provisional module window](design/power_budget.md). J3.217 is NC on this carrier. Confirm the fitted module and its requirements before sign-off. Ground testing assumes sequential camera acquisition and Wi-Fi transfer. The fan and module both load 5V0_MODULE.
- Use the prior 2.128 A change (7 W × 1.2 / 4.75 V plus 0.36 A fan allowance) as a design case and 0 to 2.64 A as a separate stress test. A 2.64 A peak from a nonzero base can be a much smaller change. Do not add another fan allocation to an aggregate peak without identifying the loads in the measurement.

## Regulator and distribution

The [TI TPS543620 data sheet](https://www.ti.com/lit/ds/symlink/tps543620.pdf) gives the electrical limits on pp. 5–6, straps in Tables 7-1 and 7-4, and component sizing in section 8.2.1.2. R33 is 24.3 kΩ for 500 kHz nominal (450–550 kHz). R34 is 412 kΩ for low current limit, 4 pF ramp and 4 ms nominal soft start. C45 is 100 nF, R35 is 0 Ω and C44 is 2.2 µF. Leave C51 DNP pending loop testing.

| Check | Result and limits |
| --- | --- |
| Feedback | R40 over R41 + R36–R39 gives 0.5 × (1 + 9100/1024.4) = 4.9416 V. At 497.5–502.5 mV reference with the sheet's ±0.15% precision and ±1% trim resistor allowances, the divider and reference alone give 4.9028–4.9807 V. Retaining the earlier ±100 nA FB current and ±5 mV noise allowances widens the static screen to 4.8969–4.9866 V. |
| Drop budget | The lower corner leaves 146.9 mV above 4.75 V. After the previous 60 mV transient allowance, 86.9 mV remains for all other losses and uncertainty, equivalent to 32.9 mΩ at 2.64 A if entirely resistive. |
| 5 V plane | A four-neighbor sheet-resistance solve on the saved In2 fill held the ten bank and six J3 via rings at two potentials. Grid pitches 0.25, 0.16 and 0.125 mm gave 1.103, 1.078 and 1.076 squares. The finest grid predicts 2.72 mV at 2.64 A for 18 µm copper at 20 °C, or 4.04 mV for 15 µm at 80 °C. Both are assumptions. This excludes returns, surface copper, via barrels and connector contacts. |
| Current | [L2](https://www.coilcraft.com/en-us/products/power/shielded-inductors/molded-inductor/xal/xal7070/xal7070-472/) is 4.7 µH ±20%, 14.3 mΩ maximum DCR at 25 °C. At 8.4 V, 450 kHz and 3.76 µH, ripple is 1.21 A peak to peak. At 2.64 A the estimated peak is 3.24 A, or 3.57 A with 10% allowance, below the 4.2 A minimum high-side trip. The 3.65 A minimum low-side limit senses valley current. Recheck hot inductance and saturation under DC bias. |
| Dropout | TI Eq. 5 gives approximately 5.51 V at U18 for the upper divider setpoint, 2.64 A, 550 kHz, 140 ns off time, 25/13.9 mΩ typical switch resistance and 14.3 mΩ DCR. This is a room-temperature screen. Measure hot dropout. |

## Capacitors and fast load changes

The [Murata GRM32ER71A476KE15](https://pim.murata.com/en-us/pim/details/?partNum=GRM32ER71A476KE15%23) bank is 423 µF nominal. The archived October 2026 electrical characteristics plot 4 shows about 42% loss near 5 V at 120 Hz and 0.5 V RMS, or roughly 245 µF typical for nine. That curve cannot guarantee effective capacitance under small ripple, temperature, tolerance and aging. The archived Option B calculation gives 423 µF × 0.90 tolerance × 0.85 temperature × 0.55 bias × 0.95 aging = 169.08 µF. Treat those as design allowances. At that allocation the nominal switching-to-LC frequency ratio is 88.6, consistent with the 4 pF region of TI Figure 8-3. Verify stability and jitter at the actual extremes.

The [TDK C3225X7R1H106K250AC](https://product.tdk.com/en/search/capacitor/ceramic/mlcc/info?part_no=C3225X7R1H106K250AC) input pair C39/C42 gives about 17.9 µF typical by interpolating the TDK DC-bias export between 9.5185 µF at 6.3 V and 8.5090 µF at 10 V per part. Check a 10 µF minimum and about 1.30 A RMS input ripple for the 2.64 A case. C40/C41 provide 100 nF on each VIN side.

| Instantaneous change | TI Eq. 10 minimum at 450 kHz, 50 mV | Eq. 11 minimum for load removal | Estimated rise droop at 6.0 / 7.2 / 8.4 V |
| --- | ---: | ---: | ---: |
| 2.128 A | 150.5 µF | 52.1 µF | 71 / 33 / 22 mV |
| 2.640 A | 186.7 µF | 80.2 µF | 110 / 51 / 34 mV |

Eq. 10 assumes bandwidth near one tenth of switching frequency. The last column separately estimates missing charge while the inductor ramps up, using L × ΔI² / [2 C (VIN − VOUT)] at 5.64 µH, 169.08 µF and nominal output. It assumes immediate continuous high-side drive, fixed output voltage and no losses. These two screens overlap and should not be summed. A 92.3% duty sensitivity case at 6 V raises the 2.64 A estimate to about 195 mV. That exceeds the low-corner voltage budget even before contact loss. Neither estimate is a measured waveform. Capture actual current slew before choosing additional capacitance, a smaller inductor or a higher operating cutoff.

## Startup and bench acceptance

The [EPS switch circuit](../eps/rev_b/design-history.md) uses a [TPS26630](https://www.ti.com/lit/ds/symlink/tps2663.pdf) with 41.2 kΩ / 10 kΩ UVLO and C110 = 100 nF. Nominal thresholds are 6.144 V rising and 5.745 V falling before resistor error and leakage. The eFuse alone spans 6.02–6.27 V rising with the nominal divider. A fresh 6.0 V start can therefore be blocked while an already-running board reaches 6.0 V. Eq. 2 gives about 2.08 ms/V during the ramp. The EPS current-limit test range does not guarantee delivered current.

U18 enables internally around 4 V as the EPS output rises. Average bank charging current over 4 ms is about 0.21 A at the allocation or 0.52 A at nameplate. Other loads, bias variation and soft-start tolerances are additional. U18 PGOOD can release below 4.75 V. U18 PGOOD and U14 RESET now share the [R42/R43 network and U4A](ThreeVolt.md#shared-reset-and-power-good). The combined signal does not guarantee voltage at J3.

1. Start with the module removed and a programmable load at the socket. Monitor BATT_PERMITTED, TP11, U18 VIN, the capacitor bank and J3 against local ground. Capture cold start, warm restart and a downward input sweep separately. Use the actual EPS path for integration tests.
2. Check the combined power-good and POWER_EN timing against J3 voltage and the fitted module guide. Require stable in-range power before enable. Check shutdown and backfeed before connecting the module.
3. At 8.4 and 7.2 V and the lowest supported running voltage, measure the baseline, rise time, peak width and repetition rate. Apply representative rising and falling steps and the bounded stress cases separately. Record ripple, minimum, overshoot and recovery at the bank and J3. Keep J3 within the verified module window during operation. Investigate excursions beyond the 60 mV working allowance even if J3 remains in range.
4. Repeat with the real fan starting and Jetson booting, then camera and transfer workloads. Check input sag, current sharing, thermal rise, loop margin and unintended resets. If low-battery droop fails, evaluate a higher minimum operating voltage or a controlled load ramp first, then resize energy storage or L2 with a fresh stability and inrush check.
