#!/usr/bin/env python3
"""The house loudness checks (level_check, wet_check), one process per program, several at a time, on a copy of the library.
    python tools/levels.py [--level] [--wet]      results: build/level.txt, build/wet.txt"""
import json
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))
EXEMPT = ()
B = os.path.join(PROJ, "build")


def main():
    want = [a[2:] for a in sys.argv[1:]] or ["level", "wet"]
    dll = shutil.copy(os.path.join(B, "native", "tritopz.dll"), os.path.join(B, "levels.dll"))
    names = [p if isinstance(p, str) else p["name"] for p in json.load(open(os.path.join(B, "params.json"), encoding="utf-8"))["programs"]]
    bad = 0
    for kind in want:
        exe = os.path.join(SDK, "briefs", kind + "_check.exe")
        if kind == "level":
            text = subprocess.run([exe, dll], capture_output=True, text=True).stdout
        else:
            def one(n):
                return subprocess.run([exe, dll, "--only", n, "--exempt", ",".join(EXEMPT), "--seconds", "4"], capture_output=True, text=True).stdout
            with ThreadPoolExecutor(2) as ex:
                parts = list(ex.map(one, names))
            rows = [l for t in parts for l in t.splitlines() if " rows:" not in l and any(w in l for w in ("PASS", "WARN", "FAIL", "EXEMPT"))]
            text = "\n".join(dict.fromkeys(rows)) + "\n"
        with open(os.path.join(B, kind + ".txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(text)
        bad += sum("FAIL" in l and " 0 FAIL" not in l for l in text.splitlines()) + (not text.strip())
    sys.exit("%d failures" % bad if bad else 0)


if __name__ == "__main__":
    main()
