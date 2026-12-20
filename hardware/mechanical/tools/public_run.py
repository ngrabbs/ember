"""Build the public stack in a self-closing GUI process. Verify the file on disk."""

import datetime
import os
from pathlib import Path
import subprocess
import time

root = Path(__file__).resolve().parents[1]
out = (
    root
    / "generated"
    / ("public-" + datetime.datetime.now().strftime("%Y%m%d-%H%M%S-%f"))
)
out.mkdir(parents=True)
print(out, flush=True)
worker = out / "public.FCMacro"
worker.write_text(f"""import sys,traceback
from pathlib import Path
from PySide import QtCore
sys.path.insert(0,{str(root / "tools")!r})
out=Path({str(out)!r})
initial=set(App.listDocuments())
try:
    import public_view
    public_view.render(out)
    (out/'finished').write_text('ok')
except Exception:
    (out/'failure.log').write_text(traceback.format_exc())
    (out/'finished').write_text('failed')
finally:
    for key in set(App.listDocuments())-initial:
        App.closeDocument(key)
    if not initial:
        QtCore.QTimer.singleShot(300,lambda:None if App.listDocuments() else Gui.getMainWindow().close())
""")
subprocess.run(
    [
        "open",
        "-n",
        "-g",
        "-a",
        os.getenv("EMBER_FREECAD_APP", "FreeCAD"),
        "--args",
        str(worker),
    ],
    check=True,
)
for _ in range(480):
    if (out / "finished").exists() and (out / "finished").stat().st_size:
        break
    time.sleep(1)
else:
    raise TimeoutError(out)
if (out / "finished").read_text() != "ok":
    raise RuntimeError((out / "failure.log").read_text())
fc = Path(
    os.getenv("EMBER_FC_RESOURCES", "/Applications/FreeCAD.app/Contents/Resources")
)
with (out / "verified.log").open("w") as log:
    subprocess.run(
        [
            fc / "bin/python",
            "-B",
            root / "tools/public_stack.py",
            out / "EMBER-1U-Public.FCStd",
        ],
        env={**os.environ, "PYTHONPATH": str(fc / "lib")},
        stdout=log,
        stderr=subprocess.STDOUT,
        check=True,
    )
print("Verified", out / "EMBER-1U-Public.FCStd")
