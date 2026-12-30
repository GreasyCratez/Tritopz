#!/usr/bin/env python3
"""Compile and run the tests with the SDK's own compiler.   python tools/run_tests.py"""
import os
import subprocess
import sys

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))
venv = os.path.join(SDK, ".sdk-tools", "zigenv", "Scripts" if os.name == "nt" else "bin", "python" + (".exe" if os.name == "nt" else "3"))


def one(name):
    exe = os.path.join(PROJ, "build", name + ".exe")
    r = subprocess.run([venv, "-m", "ziglang", "c++", "-std=c++17", "-O2", "-DGC_MEMORY_CHECK", "-I" + os.path.join(SDK, "framework"),
                        "-I" + os.path.join(PROJ, "src"), os.path.join(PROJ, "tests", name + ".cpp"), "-o", exe], capture_output=True, text=True)
    if r.returncode:
        print(r.stdout + r.stderr)
        sys.exit("compile failed: " + name)
    return subprocess.run([exe] + sys.argv[1:], cwd=PROJ).returncode


os.makedirs(os.path.join(PROJ, "build", "demos"), exist_ok=True)
sys.exit(one("demo" if "--demo" in sys.argv else "engine_test"))
