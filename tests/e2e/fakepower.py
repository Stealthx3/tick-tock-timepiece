#!/usr/bin/env python3
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Stand-ins for the power services the Battery pie reads, for the e2e case
# batterypie: UPower (a laptop battery, a mouse, a headset), PowerDevil's
# power profiles, keyboard backlight and PolicyAgent (one app blocking
# sleep), org.freedesktop.PowerManagement.Inhibit and org.freedesktop.
# ScreenSaver. All on the session bus; the case points the app's system bus
# at it, so the machine's own services stay out. Logs calls to argv[1].

import sys

from gi.repository import Gio, GLib

log = open(sys.argv[1], "a", buffering=1)

UPOWER = """<node>
  <interface name="org.freedesktop.UPower">
    <method name="EnumerateDevices"><arg type="ao" direction="out"/></method>
    <signal name="DeviceAdded"><arg type="o"/></signal>
    <signal name="DeviceRemoved"><arg type="o"/></signal>
  </interface>
</node>"""
DEVICE = """<node>
  <interface name="org.freedesktop.UPower.Device">
    <property name="Type" type="u" access="read"/>
    <property name="PowerSupply" type="b" access="read"/>
    <property name="IsPresent" type="b" access="read"/>
    <property name="Percentage" type="d" access="read"/>
    <property name="State" type="u" access="read"/>
    <property name="WarningLevel" type="u" access="read"/>
    <property name="Capacity" type="d" access="read"/>
    <property name="Model" type="s" access="read"/>
  </interface>
</node>"""
PROFILE = """<node>
  <interface name="org.kde.Solid.PowerManagement.Actions.PowerProfile">
    <method name="profileChoices"><arg type="as" direction="out"/></method>
    <method name="currentProfile"><arg type="s" direction="out"/></method>
    <method name="setProfile"><arg type="s" direction="in"/></method>
    <signal name="currentProfileChanged"><arg type="s"/></signal>
    <signal name="profileChoicesChanged"><arg type="as"/></signal>
  </interface>
</node>"""
KEYBOARD = """<node>
  <interface name="org.kde.Solid.PowerManagement.Actions.KeyboardBrightnessControl">
    <method name="keyboardBrightness"><arg type="i" direction="out"/></method>
    <method name="keyboardBrightnessMax"><arg type="i" direction="out"/></method>
    <method name="setKeyboardBrightnessSilent"><arg type="i" direction="in"/></method>
    <signal name="keyboardBrightnessChanged"><arg type="i"/></signal>
    <signal name="keyboardBrightnessMaxChanged"><arg type="i"/></signal>
  </interface>
</node>"""
AGENT = """<node>
  <interface name="org.kde.Solid.PowerManagement.PolicyAgent">
    <method name="ListInhibitions"><arg type="a(ss)" direction="out"/></method>
    <signal name="InhibitionsChanged"><arg type="a(ss)"/><arg type="as"/></signal>
  </interface>
</node>"""
INHIBIT = """<node>
  <interface name="%s">
    <method name="Inhibit"><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="u" direction="out"/></method>
    <method name="UnInhibit"><arg type="u" direction="in"/></method>
  </interface>
</node>"""

devices = {
    "/org/freedesktop/UPower/devices/DisplayDevice": dict(Type=2, PowerSupply=True, IsPresent=True, Percentage=81.0, State=2,
                                                           WarningLevel=1, Capacity=0.0, Model=""),
    "/org/freedesktop/UPower/devices/battery_BAT0": dict(Type=2, PowerSupply=True, IsPresent=True, Percentage=81.0, State=2,
                                                          WarningLevel=1, Capacity=87.0, Model="Laptop battery"),
    "/org/freedesktop/UPower/devices/mouse_0": dict(Type=5, PowerSupply=False, IsPresent=True, Percentage=40.0, State=2,
                                                     WarningLevel=1, Capacity=0.0, Model="Mouse"),
    "/org/freedesktop/UPower/devices/headset_0": dict(Type=17, PowerSupply=False, IsPresent=True, Percentage=75.0, State=2,
                                                       WarningLevel=1, Capacity=0.0, Model="Headset"),
}
TYPES = dict(Type="u", PowerSupply="b", IsPresent="b", Percentage="d", State="u", WarningLevel="u", Capacity="d", Model="s")
state = dict(profile="balanced", keyboard=1, cookie=40, held=set())


def call(conn, sender, path, iface, method, params, inv):
    log.write("%s %s %s\n" % (path, method, params.unpack() if params else ""))
    if method == "EnumerateDevices":
        inv.return_value(GLib.Variant("(ao)", ([p for p in devices if not p.endswith("DisplayDevice")],)))
    elif method == "profileChoices":
        inv.return_value(GLib.Variant("(as)", (["power-saver", "balanced", "performance"],)))
    elif method == "currentProfile":
        inv.return_value(GLib.Variant("(s)", (state["profile"],)))
    elif method == "setProfile":
        state["profile"] = params.unpack()[0]
        inv.return_value(None)
        conn.emit_signal(None, path, iface, "currentProfileChanged", GLib.Variant("(s)", (state["profile"],)))
    elif method == "keyboardBrightness":
        inv.return_value(GLib.Variant("(i)", (state["keyboard"],)))
    elif method == "keyboardBrightnessMax":
        inv.return_value(GLib.Variant("(i)", (3,)))
    elif method == "setKeyboardBrightnessSilent":
        state["keyboard"] = params.unpack()[0]
        inv.return_value(None)
        conn.emit_signal(None, path, iface, "keyboardBrightnessChanged", GLib.Variant("(i)", (state["keyboard"],)))
    elif method == "ListInhibitions":
        inv.return_value(GLib.Variant("(a(ss))", ([("Video Player", "Playing a video")],)))
    elif method == "Inhibit":
        state["cookie"] += 1
        state["held"].add(state["cookie"])
        inv.return_value(GLib.Variant("(u)", (state["cookie"],)))
    elif method == "UnInhibit":
        state["held"].discard(params.unpack()[0])
        inv.return_value(None)
    else:
        inv.return_dbus_error("org.freedesktop.DBus.Error.UnknownMethod", method)


def device_property(conn, sender, path, iface, name):
    return GLib.Variant(TYPES[name], devices[path][name])


def own(name, objects):
    def acquired(conn, _name):
        for path, xml in objects:
            info = Gio.DBusNodeInfo.new_for_xml(xml).interfaces[0]
            if info.name == "org.freedesktop.UPower.Device":
                conn.register_object(path, info, None, device_property, None)
            else:
                conn.register_object(path, info, call, None, None)
        log.write("owned %s\n" % name)
    Gio.bus_own_name(Gio.BusType.SESSION, name, Gio.BusNameOwnerFlags.NONE, acquired, None, None)


own("org.freedesktop.UPower", [("/org/freedesktop/UPower", UPOWER)] + [(p, DEVICE) for p in devices])
own("org.kde.Solid.PowerManagement", [("/org/kde/Solid/PowerManagement/Actions/PowerProfile", PROFILE),
                                      ("/org/kde/Solid/PowerManagement/Actions/KeyboardBrightnessControl", KEYBOARD)])
own("org.kde.Solid.PowerManagement.PolicyAgent", [("/org/kde/Solid/PowerManagement/PolicyAgent", AGENT)])
own("org.freedesktop.PowerManagement", [("/org/freedesktop/PowerManagement/Inhibit", INHIBIT % "org.freedesktop.PowerManagement.Inhibit")])
own("org.freedesktop.ScreenSaver", [("/ScreenSaver", INHIBIT % "org.freedesktop.ScreenSaver")])
GLib.MainLoop().run()
