# EMBER solar panels

Choose the KiCad 10 project by installed face. Rev E and Rev E.1 are both used in the same ground demonstration assembly.

| Face | EPS input | KiCad project | Series modules | RBF opening | Review |
|---|---|---|---|---|---|
| +Y | J9 | [Rev E](kicad/rev_e/README.md) | PV1, PV2, PV4 | Ø4.50 mm | [Fit and STEP files](design/rev_e/README.md) |
| +X, −X, −Y | J7, J8, J10 respectively | [Rev E.1](kicad/rev_e1/README.md) | PV1–PV4 | None | [Fit and STEP files](design/rev_e1_4s/README.md) |

Keep each project with its own local libraries and models. Both versions use P1 pin 1 for solar positive and pin 2 for return. Each has one series blocking diode and one bypass diode per module. The three-module face may stop contributing at a higher shared bus voltage. The D10 hold on powered parallel operation and charging remains in effect.

The [Rev D recovery](archive/rev_d/README.md) includes its original KiCad project and STEP exports. The existing `manufacturing/` and `releases/` files are historical. Neither current candidate has been released for fabrication.
