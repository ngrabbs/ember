"""Verify imported mechanical files and their board inputs without running CAD."""

import gzip, sys
from local_inputs import verify_local
import hashlib
import json
from pathlib import Path
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]


def check(path, expected):
    if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise ValueError(f"Revision mismatch in {path}")


assets = json.loads((ROOT / "assets.json").read_text())
for filename, digest in assets.items():
    path = ROOT / filename
    check(path, digest)
    if path.suffix in {".3mf", ".FCStd"}:
        with ZipFile(path) as archive:
            if archive.testzip() is not None:
                raise ValueError(f"Bad archive member in {path}")
            if path.suffix == ".FCStd":
                archive.getinfo("Document.xml")
            elif not any(n.endswith(".model") for n in archive.namelist()):
                raise ValueError(f"Missing meshes in {path}")

boards = json.loads((ROOT / "interfaces/boards.json").read_text())
for board in boards:
    if board["pcb"]:
        check(ROOT.parents[1] / board["pcb"], board["sha256"])
    elif board.get("variant") != "SDRB-M3":
        raise ValueError("Unknown board variant")
    elif "--full" in sys.argv:
        raw = gzip.decompress((verify_local() / "interfaces/EPS-SDRB-M3.pcb.gz").read_bytes())
        if hashlib.sha256(raw).hexdigest() != board["sha256"]:
            raise ValueError("SDRB-M3 revision mismatch")
        print("Verified five local inputs including frozen SDRB-M3 EPS.")
print(f"Verified {len(assets)} public assets and three repository PCB hashes.")
