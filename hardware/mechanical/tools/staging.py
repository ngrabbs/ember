from pathlib import Path
import os




def stage(dst, private):
    root = private / "interfaces/radio"
    src = Path(
        os.environ.get(
            "EMBER_MODELS",
            "/Applications/KiCad/KiCad.app/Contents/SharedSupport/3dmodels",
        )
    )
    if not src.is_dir():
        raise FileNotFoundError(src)
    dst.mkdir(exist_ok=True)
    for folder in src.glob("*.3dshapes"):
        if folder.name in ["Oscillator.3dshapes", "RF_Mini-Circuits.3dshapes"]:
            (dst / folder.name).mkdir(exist_ok=True)
            for p in folder.glob("*"):
                if p.name in [
                    "Mini-Circuits_CD542.step",
                    "Oscillator_SMD_SiT_PQFN-4Pin_7.0x5.0mm.step",
                ]:
                    continue
                if not (dst / folder.name / p.name).exists():
                    (dst / folder.name / p.name).symlink_to(p)
        elif not (dst / folder.name).exists():
            (dst / folder.name).symlink_to(folder)
    for srcname, name in [
        ("ADE-1-CD542", "RF_Mini-Circuits.3dshapes/Mini-Circuits_CD542.step"),
        (
            "ca256ff55a94470bbaadfefa2ee28430",
            "Oscillator.3dshapes/Oscillator_SMD_SiT_PQFN-4Pin_7.0x5.0mm.step",
        ),
    ]:
        target = dst / name
        target.parent.mkdir(exist_ok=True)
        target.symlink_to(root / (srcname + ".step"))
    os.environ["KICAD10_3DMODEL_DIR"] = str(dst)
