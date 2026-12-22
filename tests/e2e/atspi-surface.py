#!/usr/bin/env python3
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Phase 7.1: walks the AT-SPI tree of The Timepiece (its non-pie surfaces) and
# checks roles, names and values. Prints "ok ..." or "FAIL ..." and exits 1 on
# a failure.
#   atspi-surface.py --app NAME --expect ROLE:NAME[:DESCRIPTION-REGEX] ...
#                    [--absent ROLE:NAME] [--press ROLE:NAME]
# --absent checks that no object has that role and name (an icon a setting
# took out of a band is gone from the tree, not left behind).
# --press runs the named object's press action, as a screen reader does
# (TP-15), after the checks; it fails when the object has none.
# ROLE names an AT-SPI role ("button", "panel"...). NAME is exact.
# Roles are compared as AT-SPI's role values, not as the names it prints for
# them: the names are not stable across at-spi2-core releases (the push-button
# role is "push button" in 2.52, as in KDE neon's Ubuntu 24.04 base, and
# "button" in 2.60 and later), the role is. Compared by name, an --absent
# check passed whatever the tree held.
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
parser.add_argument("--press", action="append", default=[])
parser.add_argument("--absent", action="append", default=[])
args = parser.parse_args()

# The role names this script takes where they differ from the role's own
# (Atspi.Role.PUSH_BUTTON for "button").
ROLE_ALIASES = {"button": Atspi.Role.PUSH_BUTTON}


def role_of(name):
    """The Atspi.Role a ROLE in a check names; exits 2 on an unknown name."""
    if name in ROLE_ALIASES:
        return ROLE_ALIASES[name]
    role = getattr(Atspi.Role, name.upper().replace(" ", "_"), None)
    if not isinstance(role, Atspi.Role):
        print("unknown AT-SPI role %r" % name)
        sys.exit(2)
    return role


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


def objects():
    desktop = Atspi.get_desktop(0)
    for i in range(desktop.get_child_count()):
        app = desktop.get_child_at_index(i)
        if app is not None and args.app.lower() in (app.get_name() or "").lower():
            yield from nodes(app)


def tree():
    out = []
    for n in objects():
        try:
            out.append((n.get_role(), n.get_role_name(), n.get_name() or "", n.get_description() or ""))
        except GLib.Error:
            pass
    return out


def press(role, name):
    for n in objects():
        try:
            if n.get_role() != role_of(role) or (n.get_name() or "") != name:
                continue
            action = n.get_action_iface()
            if action is None:
                return False
            for i in range(action.get_n_actions()):
                if action.get_action_name(i) in ("press", "Press", "click"):
                    return action.do_action(i)
            return False
        except GLib.Error:
            continue
    return False


failures = 0
deadline = time.time() + args.wait
found = []
while time.time() < deadline:
    found = tree()
    if all(any(r == role_of(e.split(":")[0]) and n == e.split(":")[1] for r, rn, n, d in found) for e in args.expect) \
            and not any(r == role_of(e.split(":")[0]) and n == e.split(":", 1)[1] for e in args.absent for r, rn, n, d in found):
        break
    time.sleep(0.5)
print("tree: %d nodes" % len(found))
for r, rn, n, d in found:
    if n:
        print("  %s | %s | %s" % (rn, n, d))
for e in args.expect:
    parts = e.split(":", 2)
    hit = [d for r, rn, n, d in found if r == role_of(parts[0]) and n == parts[1]]
    ok = bool(hit) and (len(parts) < 3 or any(re.search(parts[2], d) for d in hit))
    print(("ok   " if ok else "FAIL ") + e)
    failures += not ok
for e in args.absent:
    role, name = e.split(":", 1)
    ok = not any(r == role_of(role) and n == name for r, rn, n, d in found)
    print(("ok   " if ok else "FAIL ") + "absent " + e)
    failures += not ok
for e in args.press:
    role, name = e.split(":", 1)
    ok = press(role, name)
    print(("ok   " if ok else "FAIL ") + "press " + e)
    failures += not ok
sys.exit(1 if failures else 0)
