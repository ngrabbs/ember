# EPS Rev B 3D assembly

> **Historical fit study.** These views and dimensions predate SDRB-M3. Do not use this study to select clamp hardware or locate J4 or the RBF switches. See the [frozen board](README.md#mechanical-changes).

[Component side](review/Top3D.png) · [Battery connector side](review/Bottom3D.png) · [KiCad project](../kicad/eps_rev_b.kicad_pro)

![Component side with stack sockets on the left and solar inputs along the upper edge](review/Top3D.png)

![Underside showing the keyed XT30, stack tails and panel connector pins](review/Bottom3D.png)

## Opening the assembly

Use a full EMBER checkout with the KiCad 10 3D model libraries installed. Open the PCB and press **Alt+3**. The board uses 253 standard KiCad model associations and 13 repository-relative ones. If standard packages are missing, check `KICAD10_3DMODEL_DIR` under Preferences → Configure Paths.

To export the fitted assembly from the [project directory](../kicad/), run

```sh
kicad-cli pcb export step --no-dnp -o EMBER-RevB.step eps_rev_b.kicad_pcb
```

The STEP export was matched by reference to 255 SMT parts plus H1, H2, J4 and J7–J10. R13, R53, R56 and R58 have models for optional population and remain DNP. J3 is a bare Tag-Connect land pattern. Eleven test points and eight mounting holes also stay bare.

## Mechanical review

R24 moved 2.0625 mm along +X to (190.3125, 75.3000) mm and rotated 180°. Both switch placements are unchanged. The fitted STEP export measured 1.000 mm to SW1, 1.048 mm to SW2 and 0.902 mm to D2. The 0.095 mm gap in the previous placement was to the free lever tip. Check the cam, pin and full lever sweep separately.

[Previous placement](review/R24-before.png) · [Current placement](review/R24.png)

- **H1 and H2** meet at the spacer edges. Their computed common volume is zero. Check the two physical headers side by side. The [shared Samtec model](../../comms/kicad/lib/3dmodels/ESQ-126-39-G-D.step) places the sockets above the PCB with tails below.

- **H4 and H6** use a [separate fit overlay and assembly procedure](Holder-clearance.md). Verify the actual parts, mating plugs, harnesses, enclosure and adjacent boards during dry fit.

The board export excludes the holder hardware. R24 now taps the existing front-side filtered supply. The local battery inhibit trace and the D2 label moved clear of the new pads. One unused via was removed. Refilled DRC and schematic parity showed zero violations, opens and differences.

## Model sources and limits

Standard library shapes represent package families. L1 and L4 retain the [existing maximum envelope](../libraries/Ember_EPS_Power.3dshapes/APS0660_MAX_ENVELOPE.step). L2 and L3 use simplified maximum bodies with approximate underside contacts. The L2 contact length uses the 6.7 mm land length as a visual proxy. The six STEP files in [models](../kicad/models/) are original simplified solids for visual and mechanical review. Contact details and internal features are approximate. Use the drawings for manufacturing dimensions.

| Positions | Geometry | Drawing |
| --- | --- | --- |
| L2 | [7.85 × 8.05 × 7 mm](../libraries/Ember_EPS_Power.3dshapes/AAPS0770M6R8F_MAX.step) in footprint axes, 0.635 mm to C25 | [Coilank AAPS0770M6R8F, p. 2](https://datasheet.lcsc.com/datasheet/pdf/ad3bb4d73cc9031516f774fb32c9d5b2.pdf?productCode=C49261514#page=2) |
| L3 | [10.5 × 11.8 × 6 mm](../libraries/Ember_EPS_Power.3dshapes/THTFA1006D4R7MT_MAX.step) in footprint axes, 0.875 mm to R29 | [Top-Flight THTFA1006D4R7MT, p. 2](https://datasheet.lcsc.com/datasheet/pdf/2099f4469002344bdacbcce09dc75bfe.pdf?productCode=C55138261#page=2) |
| J4 | Bottom-mounted keyed shell, 5 mm pitch, 10.7 mm body and 2 mm tails | [AMASS XT30UPB-M](https://www.unikeyic.com/media/datasheet/49/4f/242c/49/40b10a20d75324c9c172294ed5756506.pdf) |
| SW1, SW2 | 3.5 × 3.3 × 1 mm housing and free lever following the footprint fabrication outline | [Alps Alpine SPVS320200, drawing 4](https://tech.alpsalpine.com/assets/catalog/product-catalog-sw-01.ja.pdf#page=5) |
| U4 | 5 × 3 × 1 mm | [TI RYQ0021A](https://www.ti.com/lit/ds/symlink/tps552872.pdf) |
| U6 | 4 × 5 × 0.75 mm | [ADI UFD-28](https://mds.analog.com/api/public/content/05081712_C_UFD28.pdf) |
| U7 | 4 × 4 × 1 mm | [TI RSM0032A](https://www.ti.com/lit/ds/slusc67b/slusc67b.pdf#page=51) |
| Y1 | 3.2 × 2.5 × 1 mm | [3N16000G33YC oscillator](https://uploadcdn.oneyac.com/attachments/files/sjk_pdf/3225%20OSC/3N16000G33YC.pdf#page=3) |
