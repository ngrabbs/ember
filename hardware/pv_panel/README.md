# PV Panel Hardware

## Four-module panel for +X, −X and −Y

[Rev E.1 KiCad project](kicad/rev_e1_4s/README.md) · [Fit study and STEP files](design/rev_e1_4s/README.md)

This candidate keeps the panel mounting pattern, opens 0.80 mm gaps between modules and moves P1 away from the radio. The −Y leads need an offset bend at the EPS edge. The original [Rev D project](kicad/README.md) and earlier manufacturing bundles remain historical references. The four-module board has no +Y access opening.

## Layout

- `design/`: panel architecture notes and assumptions
- `kicad/`: KiCad source files and libraries
- `manufacturing/`: Gerbers, drill files, and placement outputs
- `releases/`: versioned manufacturing release bundles

## Source of Truth

- Authoring source files are maintained in `kicad/`.
- Manufacturing outputs are maintained in `manufacturing/`.
- Versioned release bundles are maintained in `releases/`.
