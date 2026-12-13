# SPDX-License-Identifier: MPL-2.0
# Copyright (c) 2026 retromodding90 and the Open-rFactor contributors
"""Writes game/physrp_names.h, the names of the re-simulation's own copy of the player's physics (multiplayer:
game/physrp.c, game/physrp_mb.c, game/netreplay.c; docs/MULTIPLAYER.md, "Cheating: the re-simulation"), and
game/physrp_keys.h, the player file's keys and the port's choices that physics reads.

    python -I tools/gen_physrp.py            write them
    python -I tools/gen_physrp.py --check    exit 1 when they are not what the sources give

The server runs a client's steps again in a second copy of the physics' files (physics.c and the physics_*.c files it
is split into, PHYSICS below) and of the multibody's (mbody.c, mbody_vector.c, mbody_unrolled.c), compiled once more
with every name they give the rest of the program renamed (rp_ before it): the copy's car, multibody, tables and
settings are its own, and nothing it does reaches the game's. The names are every function and variable defined at the
start of a line without static in those files (the harness's too: a name the build does not define costs nothing); a
name missed would be defined twice and the link would fail. --check also finds each of PHYSICS included by physrp.c.
The second header lists the keys of the player file and the port's choices the physics reads (the re-simulation's copy
reads the client's values of them, netreplay.c), so that a key added to the physics is carried without anyone thinking
of it.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import helpers  # noqa: E402

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# The physics' files the copy compiles (physrp.c includes each of them, physics_harness.c being the harness's only),
# then the multibody's (physrp_mb.c).
PHYSICS = ("game/physics.c",
           "game/physics_files.c",
           "game/physics_assembly.c",
           "game/physics_load.c",
           "game/physics_tyres.c",
           "game/physics_head.c",
           "game/physics_drivetrain.c",
           "game/physics_engine_life.c",
           "game/physics_collision.c",
           "game/physics_aero.c",
           "game/physics_line_aids.c",
           "game/physics_ffb.c",
           "game/physics_prof.c",
           "game/physics_mb_setup.c",
           "game/physics_multibody.c",
           "game/physics_damage.c",
           "game/physics_service.c",
           "game/physics_ai.c",
           "game/physics_state.c",
           "game/physics_ai_control.c",
           "game/physics_ai_caps.c",
           "game/physics_ai_full.c",
           "game/physics_resim.c")
SOURCES = PHYSICS + ("game/mbody.c", "game/mbody_vector.c", "game/mbody_unrolled.c")
OUT = "game/physrp_names.h"
OUT_KEYS = "game/physrp_keys.h"


def sources_text():
    return "the physics' and the multibody's files (its SOURCES)"


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def game_lines(text):
    """The lines the game's build compiles: those under #ifdef PHYS_HARNESS (and the #else of #ifndef PHYS_HARNESS) are
    the harness's alone and left out; every other condition is kept whole (both of its branches)."""
    out, stack = [], []
    for line in text.split("\n"):
        d = re.match(r"^\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)", line)
        if d:
            kind, rest = d.group(1), d.group(2)
            if kind in ("ifdef", "ifndef", "if"):
                if "PHYS_HARNESS" not in rest or re.search(r"[|&]", rest):
                    stack.append(None)
                elif kind == "ifndef" or re.search(r"!\s*defined", rest):
                    stack.append(False)  # the game's branch first
                else:
                    stack.append(True)  # the harness's branch first
            elif kind in ("else", "elif") and stack and stack[-1] is not None:
                stack[-1] = not stack[-1]
            elif kind == "endif" and stack:
                stack.pop()
            continue
        if not any(x is True for x in stack):
            out.append(line)
    return "\n".join(out)


def defined_names(text):
    """Functions and variables defined at a line's start, not static (a line opening with a type)."""
    out = []
    for line in game_lines(strip_comments(text)).split("\n"):
        if not line or line[0] in " \t#}{/" or line.startswith(("static", "typedef", "extern", "struct", "enum", "union")):
            continue
        m = re.match(r"^[A-Za-z_][\w \*]*?\(\s*\*\s*([A-Za-z_]\w*)\s*\)\s*\(", line)
        if m and line.rstrip().endswith(";"):
            # function pointers: void (*name)(...), (*other)(...);
            out += re.findall(r"\(\s*\*\s*([A-Za-z_]\w*)\s*\)\s*\(", line)
            continue
        m = re.match(r"^[A-Za-z_][\w \*]*?\b([A-Za-z_]\w*)\s*\(", line)
        if m and not line.rstrip().endswith(";"):
            out.append(m.group(1))
            continue
        m = re.match(r"^[A-Za-z_][\w \*]*?\b([A-Za-z_]\w*)\s*(\[[^\]]*\])*\s*([=,][^;]*)?;", line)
        if m and "(" not in line.split("=")[0]:
            out += declarator_names(line)
            continue
        m = re.match(r"^[A-Za-z_][\w \*]*?\b([A-Za-z_]\w*)\s*(\[[^\]]*\])*\s*=\s*\{?$", line.rstrip())
        if m and "(" not in line.split("=")[0]:
            out.append(m.group(1))  # an initializer on the next lines: const char *const names[] = {
    return out


def declarator_names(line):
    """Every name a variable definition's line defines: int a = 1, b;"""
    parts, depth, start = [], 0, 0
    for i, ch in enumerate(line):
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        elif ch == "," and depth == 0:
            parts.append(line[start:i])
            start = i + 1
    parts.append(line[start:line.rindex(";")])
    names = []
    for part in parts:
        m = re.search(r"([A-Za-z_]\w*)\s*(\[[^\]]*\]\s*)*$", part.split("=")[0].rstrip())
        if m:
            names.append(m.group(1))
    return names


def setting_keys(text):
    """The player file's keys the physics reads: settings_value("Key", ...) and the aids' table."""
    keys = re.findall(r'settings_value\(\s*"([^"]+)"', text)
    # a table of keys read one by one (the aids': settings_value(keys[a], ...) after it)
    for m in re.finditer(r"\bkeys\[\w+\]\s*=\s*\{(.*?)\};", text, flags=re.S):
        if re.search(r"settings_value\(\s*keys\[", text[m.end():m.end() + 2000]):
            keys += re.findall(r'"([^"]+)"', m.group(1))
    return sorted(set(keys))


def port_choices(text):
    return sorted(set(re.findall(r"\bport_(?:on|value)\(\s*(PORT_[A-Z0-9_]+)\s*\)", text)))


def build():
    names, keys, ports = [], set(), set()
    for rel in SOURCES:
        with open(os.path.join(HERE, rel), encoding="utf-8") as f:
            text = f.read()
        names += defined_names(text)
        keys.update(setting_keys(text))
        ports.update(port_choices(text))
    names = sorted(set(names))
    head = ["/* SPDX-License-Identifier: MPL-2.0 */", "/* " + helpers.ENGINE_COPYRIGHT + " */"]
    lines = head + [
        "/* Written by tools/gen_physrp.py from " + sources_text() + ":",
        "   do not edit. The re-simulation's copy of the player's physics (physrp.c, physrp_mb.c) gives its names with rp_",
        "   before them. */",
        "#pragma once",
        "",
    ]
    lines += ["#define %s rp_%s" % (n, n) for n in names]
    lines += [""]
    klines = head + [
        "/* Written by tools/gen_physrp.py from " + sources_text() + ":",
        "   do not edit. The player file's keys and the port's choices the physics reads, which the re-simulation's copy",
        "   takes from the client's window (netreplay.c). */",
        "#pragma once",
        "",
        "#define PHYSRP_KEY_COUNT %d" % len(keys),
        "#define PHYSRP_KEYS \\",
    ]
    # each list's last line without the backslash: the macro ends there
    klines += ['    "%s",%s' % (k, " \\" if i + 1 < len(keys) else "") for i, k in enumerate(sorted(keys))]
    klines += ["", "#define PHYSRP_PORT_COUNT %d" % len(ports), "#define PHYSRP_PORTS \\"]
    klines += ["    %s,%s" % (p, " \\" if i + 1 < len(ports) else "") for i, p in enumerate(sorted(ports))]
    klines += [""]
    return {OUT: "\r\n".join(lines), OUT_KEYS: "\r\n".join(klines)}


def main():
    outs = build()
    if "--check" in sys.argv[1:]:
        bad = 0
        for rel, text in outs.items():
            try:
                with open(os.path.join(HERE, rel), "rb") as f:
                    have = f.read().decode("utf-8")
            except OSError:
                have = ""
            if have != text:
                print("%s is not what %s give: run python -I tools/gen_physrp.py" % (rel, sources_text()))
                bad = 1
        with open(os.path.join(HERE, "game", "physrp.c"), encoding="utf-8") as f:
            copy = f.read()
        for rel in PHYSICS:
            if '#include "%s"' % rel.split("/")[-1] not in copy:
                print("game/physrp.c does not include %s: the re-simulation's copy would miss it" % rel)
                bad = 1
        if not bad:
            print("%s up to date (%d names), %s up to date" % (OUT, outs[OUT].count("#define "), OUT_KEYS))
        return bad
    for rel, text in outs.items():
        with open(os.path.join(HERE, rel), "wb") as f:
            f.write(text.encode("utf-8"))
        print("%s written" % rel)
    return 0


if __name__ == "__main__":
    sys.exit(main())
