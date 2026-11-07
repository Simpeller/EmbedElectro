#!/usr/bin/env python3
"""Compile source-derived UNO Q logic against fake GPIO; NO real actuation.

This is intentionally NOT a full UNO Q/STM32 simulation. It extracts function
bodies from the pinned reference sketch so behavior cannot drift into a hand-
rewritten pseudocode model. The harness prints observed unsafe behavior rather
than considering it valid to port to the SW-EAC board.
"""
from pathlib import Path
import hashlib
import re
import subprocess

ROOT = Path(__file__).resolve().parent
SOURCE = ROOT / "sketch_reference.ino"
EXPECTED_SHA256 = "6b5544e1d8f4afa29fd3bbfbdd75c037348512894afc0d77c18621bb78bb29e3"
FUNCTIONS = (
    "startCommissioningCheck", "updateCommissioningCheck", "startSequence",
    "updateSequence", "startCleaningSequence", "stopCleaningSequence",
    "restartCleaningSequence", "updateCleaningSequence", "handleEmergency",
)


def balanced_body(text: str, start: int) -> str:
    """Selected functions contain no brace characters in string literals."""
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[start:i + 1]
    raise ValueError("unterminated reference function")


def extract(text: str, name: str) -> str:
    matches = list(re.finditer(r"\bvoid\s+" + re.escape(name) + r"\s*\([^;{}]*\)\s*\{", text))
    if len(matches) != 1:
        raise ValueError(f"expected one definition of {name}, got {len(matches)}")
    m = matches[0]
    return text[m.start():m.end() - 1] + balanced_body(text, m.end() - 1)


def boot_branch(text: str) -> str:
    loop = text.index("void loop() {")
    start = text.index("if (bootSelfStartPending && bootSelfTestComplete &&", loop)
    brace = text.index("{", start)
    return text[start:brace] + balanced_body(text, brace)


def main() -> None:
    text = SOURCE.read_text()
    digest = hashlib.sha256(SOURCE.read_bytes()).hexdigest()
    if digest != EXPECTED_SHA256:
        raise SystemExit(f"reference sketch changed: got {digest}, expected {EXPECTED_SHA256}")
    out = ROOT / "shim" / "source_functions.inc"
    out.write_text("// Extracted unmodified from pinned sketch SHA-256 " + digest + "\n" +
                   "\n\n".join(extract(text, name) for name in FUNCTIONS) +
                   "\n\nvoid execute_original_boot_branch() {\n" + boot_branch(text) + "\n}\n")
    exe = ROOT / "shim" / "reference_sim"
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    str(ROOT / "reference_sim.cpp"), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
    print("SOURCE_SHA256=" + digest)


if __name__ == "__main__":
    main()
