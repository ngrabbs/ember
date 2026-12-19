# EMBER +Y panel · Rev E

Open [pv_panel.kicad_pro](pv_panel.kicad_pro) in KiCad 10 with the adjacent footprint libraries and models. Use this three-module board on +Y for RBF access. In this assembly P1 connects to EPS J9. Use [Rev E.1](../rev_e1/README.md) on +X, −X and −Y.

[Fit and STEP files](../../design/rev_e/README.md) · [BOM](../../design/rev_e/BOM.csv) · [Diode orientation](../../design/rev_e/polarity.csv)

PV1, PV2 and PV4 form a series string. CR2, CR3 and CR5 bypass those modules respectively. CR1 is the only output blocker. Fit four ROHM RBR1MM60ATR diodes. With P1 at the top in the rear view, the pin 1 cathode marks face right on CR1 and CR2 and left on CR3 and CR5. P1.1 is VCC, solar positive. P1.2 is GND.

The libraries retain the historical Rev D footprint names. The board omits PV3, its two terminal holes, CR4 and D1. The Ø4.50 mm non-plated opening MH1 has a copper keepout on both sides. Keep the hole and RBF travel clear of wiring and adhesive.

**Electrical checks.** KiCad 10.0.0 reported zero ERC findings, DRC violations, unconnected items or schematic parity issues with both saved and refilled copper. The inherited DRC settings remain in place. All 16 component pins agree across five nets in the schematic and IPC-2581 exports. The original Default net class remains in use.

**Visual checks.** The single ANSI B sheet was reviewed at page and circuit scale. The front render shows the RBF marking and opening below PV2. The rear shows the four diode locations and P1. This project is for ground demonstration review. Verify hardware fit, polarity and mixed-string operation before use.
