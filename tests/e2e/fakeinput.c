// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Copied from tick-tock-input (tests/e2e/fakeinput.c, milestone M1).
//
// ticktock-fake-input: drives a nested KWin through its fake-input protocol
// (org_kde_kwin_fake_input), for the end-to-end tests only. KWin grants the
// protocol in tests started with KWIN_WAYLAND_NO_PERMISSION_CHECKS=1.
//
// Usage: ticktock-fake-input command [args] [command [args]...]
//   move X Y        pointer to (X, Y) on the screen
//   down B | up B   button B: left, right, or a number (evdev BTN_*)
//   click B         down and up
//   key K           press and release evdev key K (125 = left Meta)
//   keydown K       hold key K across other input (125 = left Meta, 56 = left Alt)
//   keyup K         let go of it
//   sleep MS

#include "wayland-fake-input-client-protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wayland-client.h>

static struct org_kde_kwin_fake_input *fake;
static uint32_t fakeVersion;

static void global(void *data, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    (void)data;
    if (strcmp(interface, org_kde_kwin_fake_input_interface.name) == 0) {
        fakeVersion = version < 4 ? version : 4;
        fake = wl_registry_bind(registry, name, &org_kde_kwin_fake_input_interface, fakeVersion);
    }
}

static void globalRemove(void *data, struct wl_registry *registry, uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

static const struct wl_registry_listener registryListener = {global, globalRemove};

static uint32_t button(const char *s)
{
    if (strcmp(s, "left") == 0) {
        return 0x110;
    }
    if (strcmp(s, "right") == 0) {
        return 0x111;
    }
    return (uint32_t)strtoul(s, NULL, 0);
}

static void pause_ms(long ms)
{
    struct timespec t = {ms / 1000, (ms % 1000) * 1000000L};
    nanosleep(&t, NULL);
}

int main(int argc, char **argv)
{
    struct wl_display *display = wl_display_connect(NULL);
    if (!display) {
        fprintf(stderr, "ticktock-fake-input: no Wayland display\n");
        return 1;
    }
    struct wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registryListener, NULL);
    wl_display_roundtrip(display);
    if (!fake) {
        fprintf(stderr, "ticktock-fake-input: the compositor offers no org_kde_kwin_fake_input\n");
        return 1;
    }
    org_kde_kwin_fake_input_authenticate(fake, "tick-tock tests", "end-to-end test input");

    for (int i = 1; i < argc; ++i) {
        const char *cmd = argv[i];
        if (strcmp(cmd, "move") == 0 && i + 2 < argc) {
            if (fakeVersion < 2) {
                fprintf(stderr, "ticktock-fake-input: absolute motion needs fake-input version 2\n");
                return 1;
            }
            org_kde_kwin_fake_input_pointer_motion_absolute(fake, wl_fixed_from_double(atof(argv[i + 1])), wl_fixed_from_double(atof(argv[i + 2])));
            i += 2;
        } else if ((strcmp(cmd, "down") == 0 || strcmp(cmd, "up") == 0) && i + 1 < argc) {
            org_kde_kwin_fake_input_button(fake, button(argv[i + 1]), strcmp(cmd, "down") == 0 ? WL_POINTER_BUTTON_STATE_PRESSED : WL_POINTER_BUTTON_STATE_RELEASED);
            i += 1;
        } else if (strcmp(cmd, "click") == 0 && i + 1 < argc) {
            org_kde_kwin_fake_input_button(fake, button(argv[i + 1]), WL_POINTER_BUTTON_STATE_PRESSED);
            wl_display_roundtrip(display);
            pause_ms(30);
            org_kde_kwin_fake_input_button(fake, button(argv[i + 1]), WL_POINTER_BUTTON_STATE_RELEASED);
            i += 1;
        } else if (strcmp(cmd, "key") == 0 && i + 1 < argc) {
            if (fakeVersion < 4) {
                fprintf(stderr, "ticktock-fake-input: keys need fake-input version 4\n");
                return 1;
            }
            const uint32_t key = (uint32_t)strtoul(argv[i + 1], NULL, 0);
            org_kde_kwin_fake_input_keyboard_key(fake, key, WL_KEYBOARD_KEY_STATE_PRESSED);
            wl_display_roundtrip(display);
            pause_ms(30);
            org_kde_kwin_fake_input_keyboard_key(fake, key, WL_KEYBOARD_KEY_STATE_RELEASED);
            i += 1;
        } else if ((strcmp(cmd, "keydown") == 0 || strcmp(cmd, "keyup") == 0) && i + 1 < argc) {
            /* A key held across other input, such as a modifier during a drag. */
            if (fakeVersion < 4) {
                fprintf(stderr, "ticktock-fake-input: keys need fake-input version 4\n");
                return 1;
            }
            const uint32_t key = (uint32_t)strtoul(argv[i + 1], NULL, 0);
            org_kde_kwin_fake_input_keyboard_key(fake, key, strcmp(cmd, "keydown") == 0 ? WL_KEYBOARD_KEY_STATE_PRESSED : WL_KEYBOARD_KEY_STATE_RELEASED);
            wl_display_roundtrip(display);
            i += 1;
        } else if (strcmp(cmd, "sleep") == 0 && i + 1 < argc) {
            wl_display_roundtrip(display);
            pause_ms(atol(argv[i + 1]));
            i += 1;
        } else {
            fprintf(stderr, "ticktock-fake-input: unknown command %s\n", cmd);
            return 2;
        }
        wl_display_roundtrip(display);
    }
    wl_display_disconnect(display);
    return 0;
}
