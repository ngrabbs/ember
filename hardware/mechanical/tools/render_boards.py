"""Read-only KiCad presentation exports. One manifest shared by render and color stages."""

import hashlib, json, os, subprocess, sys, struct
from pathlib import Path
import gzip, staging

ROOT = Path(__file__).resolve().parents[1]
CLI = os.environ.get(
    "KICAD_CLI", "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli"
)
BOARDS = json.loads((ROOT / "interfaces/boards.json").read_text())


def stage_eps(tmp, private):
    path = tmp / "eps/kicad/eps_rev_b.kicad_pcb"
    path.parent.mkdir(parents=True)
    path.write_bytes(
        gzip.decompress((private / "interfaces/EPS-SDRB-M3.pcb.gz").read_bytes())
    )
    path.with_suffix(".kicad_pro").write_bytes(
        gzip.decompress((private / "interfaces/EPS-SDRB-M3.pro.gz").read_bytes())
    )
    for rel in ["eps/kicad/models", "eps/libraries", "comms"]:
        (tmp / rel).symlink_to(ROOT.parent / rel, target_is_directory=True)
    return path


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def export(out, tmp, private):
    boards = []
    staging.stage(tmp / "models", private)
    for row in BOARDS:
        obj, name, angle, rel = [row[k] for k in ("obj", "name", "angle", "pcb")]
        path = ROOT.parents[1] / rel if rel else stage_eps(tmp, private)
        if sha(path) != row["sha256"]:
            raise ValueError(name + " board revision changed")
        digest = sha(path)
        print("Exporting", name, flush=True)
        step = tmp / (name + ".step")
        with (out / (name + ".log")).open("w") as log:
            for args in [
                ["export", "step", "--no-dnp", "-f", "-o", str(step)],
                [
                    "render",
                    "--width",
                    "1800",
                    "--height",
                    "1550",
                    "--quality",
                    "high",
                    "--background",
                    "opaque",
                    "--floor",
                    "--rotate",
                    "25,0,25",
                    "--zoom",
                    "0.80",
                    "-o",
                    str(out / (name + ".png")),
                ],
            ]:
                subprocess.run(
                    [CLI, "pcb", *args, str(path)],
                    stdout=log,
                    stderr=subprocess.STDOUT,
                    check=True,
                )
        png = (out / (name + ".png")).read_bytes()
        assert (
            png[:8] == b"\x89PNG\r\n\x1a\n"
            and min(struct.unpack(">II", png[16:24])) >= 1450
        )
        assert digest == sha(path) and step.stat().st_size > 0
        missing = [
            line.strip()
            for line in (out / (name + ".log")).read_text(errors="replace").splitlines()
            if "Could not add 3D model" in line
        ]
        if missing:
            raise ValueError(missing)
        boards.append(
            dict(
                obj=obj,
                name=name,
                angle=angle,
                pcb=str(path),
                sha256=digest,
                missing=missing,
            )
        )
    (out / "boards.json").write_text(json.dumps(boards, indent=2))
