# EMBER 4S panel • Rev E.1 PCB

Open [pv_panel.kicad_pro](pv_panel.kicad_pro) in KiCad 10. This project is self-contained. Use it on +X (J7), −X (J8) and −Y (J10). Keep the [three-module Rev E panel](../rev_e/README.md) with RBF access on +Y. The [original Rev D recovery](../../archive/rev_d/README.md) is archived. Its manufacturing files and archived releases do not apply to E.1.

[Fit and wire paths](../../design/rev_e1_4s/README.md) · [Front](../../design/rev_e1_4s/top.png) · [Rear](../../design/rev_e1_4s/bottom.png) · [BOM](../../design/rev_e1_4s/BOM.csv) · [Diode orientation](../../design/rev_e1_4s/polarity.csv)

The four-module schematic retains its Rev E title block for the E.1 layout. PV1 through PV4 are in series. CR1 is the sole series blocker. CR2 through CR5 bypass PV1 through PV4 respectively. All five use ROHM RBR1MM60ATR. D1 and its two drills are absent. The library retains historical footprint identifiers and the unused axial footprint. P1.1 remains VCC (solar positive), P1.2 GND. Preserve the D10 hold on parallel operation and charging.

The revised layout retains the mounting holes and separates the modules by 0.80 mm. P1 and CR1 move together to clear the radio. All 15 track segments are 1.5 mm wide on B.Cu with no vias. The compact VCC pour connects CR1.1 to P1.1. Ground is contiguous on each face. No RBF hole or aperture keepout is present.

**Electrical verification.** KiCad 10.0.0 reported zero ERC findings, zero violations, opens or schematic parity errors on both the saved board and an in-memory refill. Five inherited ignored DRC categories remain. All 20 component pins match across six POWER nets in the schematic and IPC-2581 exports.

**Visual review.** Checked the single ANSI B schematic at page and detail scales, the filled copper, mask, paste, legends, front and rear renders and reopened assembly views. Verify polarity and mechanical tolerances on the bench. This is a ground demonstration candidate with no fabrication or live-pack approval.
