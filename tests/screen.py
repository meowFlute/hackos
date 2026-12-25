"""Drive a program through the keyboard and read the text on its screen."""
import os
import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HACKCC = Path(os.environ.get("HACKCC") or ROOT.parent / "hackcc")
HACKEMU = Path(os.environ.get("HACKEMU") or ROOT.parent / "hackemu")
NAMES = {"\n": 128, "\b": 129, "<left>": 130, "<up>": 131, "<right>": 132, "<down>": 133,
         "<home>": 134, "<end>": 135, "<esc>": 140, "<f2>": 142, "<f10>": 150, "<eof>": 4}


def build(work):
    subprocess.run(["gcc", "-O2", "-std=c11", "-D_POSIX_C_SOURCE=200809L", "-I", HACKEMU / "emulator",
                    ROOT / "tests" / "type.c", HACKEMU / "emulator" / "hack.c", "-o", work / "type"], check=True)


def font():
    glyphs = {}
    source = (HACKCC / "toolchain" / "runtime" / "hack_console.c").read_text()
    for i, row in enumerate(re.findall(r"^\t\{(0x\w+U, 0x\w+U, 0x\w+U, 0x\w+U)\}", source, re.M)):
        words = [int(w.rstrip("U"), 16) for w in row.split(", ")]
        glyphs[tuple(b for w in words for b in (w & 255, w >> 8))] = chr(32 + i)
    return glyphs


def decode(raw, glyphs):
    """32 lines of text; '~' stands for what is not a character."""
    lines = []
    for row in range(32):
        text = ""
        for column in range(64):
            at = [(row * 8 + y) * 64 + column // 2 * 2 + (1 - column % 2) for y in range(8)]
            text += glyphs.get(tuple(raw[a] for a in at), "~")
        lines.append(text.rstrip())
    return lines


def codes(text):
    return [NAMES.get(k, ord(k[0])) for k in re.findall(r"<\w+>|.", text, re.S)]


def session(work, program, steps, idle=2000000, raw=False):
    """Type each step: text, or (text, cycles to run). Returns the screens."""
    lines = []
    for step in steps:
        text, cycles = step if isinstance(step, tuple) else (step, 0)
        lines.append(" ".join(map(str, [cycles] + codes(text))))
    result = subprocess.run([work / "type", program, str(idle)], input=("\n".join(lines) + "\n").encode(),
                            capture_output=True)
    glyphs, size = font(), 16384
    screens = [result.stdout[i:i + size] for i in range(0, len(result.stdout), size)]
    if result.returncode:
        last = "\n".join(decode(screens[-1], glyphs)) if screens else ""
        raise AssertionError(f"{result.stderr.decode()}\n{last}")
    return screens if raw else [decode(s, glyphs) for s in screens]


if __name__ == "__main__":              # screen.py PROGRAM LINE...
    import sys
    import tempfile
    with tempfile.TemporaryDirectory() as scratch:
        build(Path(scratch))
        steps = [("", 5000000)] + [line.encode().decode("unicode_escape") for line in sys.argv[2:]]
        shown = session(Path(scratch), sys.argv[1], steps)
        print("\n".join(shown[-1]).rstrip())
