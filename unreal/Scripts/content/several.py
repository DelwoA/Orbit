"""Runs several of these scripts with one start of the editor, which alone takes a minute or more.

Scripts/python.sh several.py land:materials,level parts:materials,kit,street
"""
import runpy
import sys
from pathlib import Path

for job in sys.argv[1:]:
    name, _, words = job.partition(":")
    script = str(Path(__file__).parent / f"{name}.py")
    sys.argv = [script, *(w for w in words.split(",") if w)]
    runpy.run_path(script, run_name="__main__")
