#!/usr/bin/env python3
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Phase 7.1: walks the AT-SPI tree of The Timepiece (its non-pie surfaces) and
# checks roles, names and values. Prints "ok ..." or "FAIL ..." and exits 1 on
# a failure.
#   atspi-surface.py --app NAME --expect ROLE:NAME[:DESCRIPTION-REGEX] ...
# Role names are AT-SPI's ("push button", "panel"...). NAME is exact.
import argparse
import re
import sys
import time

import gi
gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib

parser = argparse.ArgumentParser()
parser.add_argument("--app", required=True)
parser.add_argument("--expect", action="append", default=[])
parser.add_argument("--wait", type=float, default=10)
args = parser.parse_args()


def nodes(node, depth=0):
    yield node
    try:
        n = node.get_child_count()
    except GLib.Error:
        return
    for i in range(min(n, 200)):
        try:
            child = node.get_child_at_index(i)
        except GLib.Error:
            continue
        if child is not None and depth < 30:
            yield from nodes(child, depth + 1)


def tree():
    desktop = Atspi.get_desktop(0)
    out = []
    for i in range(desktop.get_child_count()):
        app = desktop.get_child_at_index(i)
        if app is not None and args.app.lower() in (app.get_name() or "").lower():
            for n in nodes(app):
                try:
                    out.append((n.get_role_name(), n.get_name() or "", n.get_description() or ""))
                except GLib.Error:
                    pass
    return out


failures = 0
deadline = time.time() + args.wait
found = []
while time.time() < deadline:
    found = tree()
    if all(any(r == e.split(":")[0] and n == e.split(":")[1] for r, n, d in found) for e in args.expect):
        break
    time.sleep(0.5)
print("tree: %d nodes" % len(found))
for r, n, d in found:
    if n:
        print("  %s | %s | %s" % (r, n, d))
for e in args.expect:
    parts = e.split(":", 2)
    hit = [(r, n, d) for r, n, d in found if r == parts[0] and n == parts[1]]
    ok = bool(hit) and (len(parts) < 3 or any(re.search(parts[2], d) for r, n, d in hit))
    print(("ok   " if ok else "FAIL ") + e)
    failures += not ok
sys.exit(1 if failures else 0)
