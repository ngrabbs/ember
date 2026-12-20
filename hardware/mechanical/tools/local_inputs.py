"""Verify the five optional inputs outside this checkout. Never fetch or stage vendor files."""
from pathlib import Path
import hashlib
import json
import os

ROOT = Path(__file__).resolve().parents[1]


def verify_local():
    value = os.environ.get("EMBER_PRIVATE_CAD")
    if not value:
        raise SystemExit("Full assembly requires EMBER_PRIVATE_CAD. See REDISTRIBUTION.md. Public parts use tools/parts.py.")
    source = Path(value).expanduser().resolve(strict=True)
    if source.is_relative_to(ROOT.parents[1]):
        raise SystemExit("Keep local inputs outside this checkout.")
    for name, expected in json.loads((ROOT / "local-inputs.json").read_text()).items():
        path = source / name
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            raise SystemExit(f"Missing or different local input: {name}")
    return source
