# SPDX-License-Identifier: MPL-2.0
# Copyright (c) 2026 retromodding90 and the Open-rFactor contributors
"""Builds the example plugin of the AI's plugin point (tools/aiplugin/example.c, the interface game/ai_plugin_abi.h),
without any file of the game: a library of the machine, a DLL for the PC's rfpc.exe.

    python -I tools/aiplugin/build.py [--out DIR] [--target TRIPLE]

zig cc (python -m ziglang, pip install ziglang==0.16.0) builds it for the host, or for --target (on another system:
x86_64-windows-gnu). The plugin links nothing of the engine: it is the example's own code and the C library's, and
its exports are the six every plugin has and the one that goes with the snapshots (the engine refuses a library that
lacks a required one). The result is <out>/ai_plugin_example.dll, <out> being build/aiplugin by default.

To see it at work, name it in the profile's player file (docs/AI_PLUGIN.md) and run sessions with AI cars:

    External AI Plugin="<the full path of ai_plugin_example.dll>"
    External AI Plugin Log="<a folder: the example writes ai_plugin_example.csv in it>"

The example's lines are then in log.txt (one per car at the end of each session: the snapshots it received), and its
snapshots in the CSV file. They come while the AI cars run on the player's full model (~AI Player Physics,
docs/AI_PLAYER_PHYSICS.md): without that, each car is told and has none. The race is the same as without the plugin: the "sim" lines of the two
logs are identical (tools/simlog_diff.py).
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))


def main(argv):
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    p.add_argument("--out", default=os.path.join(REPO, "build", "aiplugin"))
    p.add_argument("--target", default="", help="zig target (default: the host; x86_64-windows-gnu for the PC's)")
    a = p.parse_args(argv[1:])
    os.makedirs(a.out, exist_ok=True)
    dll = os.path.join(a.out, "ai_plugin_example.dll")
    cmd = [sys.executable, "-m", "ziglang", "cc"] + (["-target", a.target] if a.target else []) + \
        ["-std=gnu11", "-Wall", "-O1", "-shared", "-I" + os.path.join(REPO, "game"), os.path.join(HERE, "example.c"),
         "-o", dll]
    print(" ".join(cmd))
    return subprocess.call(cmd)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
