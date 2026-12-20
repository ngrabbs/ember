"""One dedicated macOS FreeCAD worker. Close only documents opened by this worker."""

from pathlib import Path
import subprocess, time, os


def run(source, out, steps, private):
    macro = steps / "apply.FCMacro"
    tools = Path(__file__).resolve().parent
    macro.write_text(f"""import sys,traceback
from pathlib import Path
from PySide import QtCore
sys.path.insert(0,{str(tools)!r})
out=Path({str(out)!r})
steps=Path({str(steps)!r})
initial=set(App.listDocuments())
try:
    import build,presentation
    if {source is None}:
        build.build(out,steps,Path({str(private)!r}))
    presentation.refresh(out,Path({str(source or out / "EMBER-1U.FCStd")!r}),steps)
except Exception:
    (out/'failure.log').write_text(traceback.format_exc())
    (out/'finished').write_text('failed')
finally:
    for name in set(App.listDocuments())-initial:
        App.closeDocument(name)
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
            str(macro),
        ],
        check=True,
    )
    for _ in range(900):
        done = out / "finished"
        if done.exists() and done.stat().st_size:
            if done.read_text() != "ok":
                raise RuntimeError("Inspect logs in " + str(out))
            return
        time.sleep(1)
    raise TimeoutError(out)
