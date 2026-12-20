#!/bin/sh
set -eu
resources="${EMBER_FC_RESOURCES:-/Applications/FreeCAD.app/Contents/Resources}"
exec env PYTHONPATH="$resources/lib" "$resources/bin/python" -B "$(dirname "$0")/tools/parts.py"
