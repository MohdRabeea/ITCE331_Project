# Rebuilds arduino/Step1_Motion/Step1_Motion.ino from src/main.cpp and the lib/ modules.
# Usage, from firmware/:  python tools/make_ino.py
# Commit first: the sketch header records the commit it was generated from.
import re, pathlib, subprocess
fw = pathlib.Path(__file__).resolve().parent.parent
out = fw / "arduino/Step1_Motion/Step1_Motion.ino"
commit = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=fw,
                        capture_output=True, text=True).stdout.strip()
# Header comment: reuse the one in the existing sketch, with the source commit updated.
old = (fw/"arduino/Step1_Motion/Step1_Motion.ino").read_text()
head = old[:old.index("#include <Arduino.h>")]
head = re.sub(r"Generated from commit \w+", f"Generated from commit {commit}", head)
parts = [("Motors", ["lib/Motors/Motors.h", "lib/Motors/Motors.cpp"]),
         ("LineSensor", ["lib/LineSensor/LineSensor.cpp"]),
         ("Events", ["lib/Events/Events.h", "lib/Events/Events.cpp"]),
         ("Motion", ["lib/Motion/Motion.cpp"]),
         ("main.cpp (setup / loop)", ["src/main.cpp"])]
sysinc, body = [], []
for name, files in parts:
    body.append(f"\n// #####################################################################\n// {name}\n// #####################################################################\n")
    for f in files:
        lines = []
        for l in (fw / f).read_text().splitlines():
            if l.strip() == "#pragma once" or re.match(r'\s*#include\s*"', l) or re.match(r"\s*#include\s*<Arduino\.h>", l):
                continue
            if re.match(r"\s*#include\s*<", l):   # other system headers go to the top
                if l not in sysinc: sysinc.append(l)
                continue
            lines.append(l)
        txt = "\n".join(lines)
        if f == "src/main.cpp":
            txt = re.sub(r"// Shared modules \(firmware/lib/\):\n(//   .*\n)+", "", txt)
        body.append(txt.lstrip("\n").rstrip() + "\n")
out.write_text(head + "#include <Arduino.h>\n" + "".join(l + "\n" for l in sysinc) + "".join(body))
