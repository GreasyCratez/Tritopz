"""params.py - the parameter list for the skin, read from the plugin's own dump (build/params.json, written by the SDK build)."""
import json
import os

PATH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "params.json")
with open(PATH, encoding="utf-8") as f:
    PARAMS = json.load(f)["params"]
NAMES = [p["name"] for p in PARAMS]
CHOICES = {p["name"]: p["choices"] for p in PARAMS if p["kind"] == "choice"}
BOOLS = [p["name"] for p in PARAMS if p["kind"] == "bool"]
DEFAULTS = {p["name"]: p["default"] for p in PARAMS}
TEXTS = {p["name"]: p["display"] for p in PARAMS}

# Q-Link columns, top to bottom: PEDAL, MORE (BENT's are in bent_spec)
COLUMNS = [["Mix", "Rate", "Delay", "Tone"], ["Left", "Center", "Right", "Swirl"], ["Detune", "Offset", "Det Mix", "Level"]]
MORE = [["Mix Env", "Rate Env", "Sync", "Swirl Type"], ["Voicing", "Low Keep", "Grit", "Width"], ["Retrigger", "Kill Dry", "Tails", "On"]]
