#!/usr/bin/env python3
"""Phase 3 NATIVE 1024 settings default, preservation and model masks."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]

C_SOURCE = r'''
#define _POSIX_C_SOURCE 200809L
#include "rgds_settings.h"
#include "rgds_settings_internal.h"
#include "platform_settings.h"
#include "rgds_panel.h"
#include "gfx_rgds_gles.h"
#include "perf_overlay.h"
#include "banana_input_remap.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int gPortHudTop;
static int prepare_calls, select_calls, last_selected;
int rgds_gles_prepare_resolution(int preset, int width, int height) {
    (void)preset;
    assert(width > 0 && height > 0);
    prepare_calls++;
    return 1;
}
void rgds_gles_select_resolution(int preset) { select_calls++; last_selected = preset; }
void rgds_gles_set_dither_enabled(int enabled) { (void)enabled; }
void rgds_gles_set_presentation_filter(int mode, int intensity) { (void)mode; (void)intensity; }
void rgds_gles_set_vanishing_paths(int enabled) { (void)enabled; }
void rgds_perf_overlay_set_mode(int mode) { (void)mode; }

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    assert(f);
    assert(fputs(text, f) >= 0);
    assert(!fclose(f));
}
static void read_file(const char *path, char *buf, size_t cap) {
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t n = fread(buf, 1, cap - 1, f);
    assert(!ferror(f));
    assert(!fclose(f));
    buf[n] = 0;
}
static void clear_phase3_env(void) {
    unsetenv("RGDS_P3_PROFILE");
    unsetenv("RGDS_P3_NATIVE_DEFAULT");
    unsetenv("RGDS_P2R_AUDIO_FIRST");
    unsetenv("RGDS_P2R_BUDGET");
    unsetenv("RGDS_P2_GPU_PROBE");
    unsetenv("RGDS_P3_SHADER_EXACT");
    unsetenv("RGDS_P3_TEXTURE_CONST");
}
static void assert_native_effective(const char *profile) {
    struct RgdsSettingsEffective e;
    rgds_settings_effective(&e);
    assert(e.resolution_preset == 3 && e.resolution_width == 1024 && e.resolution_height == 768);
    assert(e.target_hz == 60 && e.logic_hz == 20 && e.interpolation_poses == 3 && e.two_panels == 1);
    assert(e.audio_first == 1 && e.budget_admission == 0 && e.effects_exact == 1);
    assert(e.dynamic_resolution == 0 && e.frameskip == 0 && e.auto_reduction == 0);
    assert(e.native_default == 1);
    assert(!strcmp(e.profile_requested, profile));
    assert(!strcmp(e.profile_effective, profile));
}

int main(int argc, char **argv) {
    char dir[] = "/tmp/rgds-p3-settings-XXXXXX";
    assert(mkdtemp(dir));
    char path[256], other[256];
    snprintf(path, sizeof path, "%s/options.txt", dir);
    snprintf(other, sizeof other, "%s/other.txt", dir);

    /* Legacy/stable behavior remains when no Phase 3 profile is active. */
    clear_phase3_env();
    struct RgdsSettings defaults;
    rgds_settings_defaults(&defaults);
    assert(defaults.value[RGDS_RESOLUTION] == 1 && defaults.value[RGDS_FPS] == 2);
    assert(defaults.active_preset == RGDS_PRESET_RECOMMENDED);
    assert(rgds_settings_load(path) && rgds_settings_get(RGDS_RESOLUTION) == 1);

    /* Fresh Phase 3 install: NATIVE 1024 -- 60 FPS default. */
    setenv("RGDS_P3_PROFILE", "optimized", 1);
    rgds_settings_defaults(&defaults);
    assert(defaults.value[RGDS_RESOLUTION] == 3 && defaults.value[RGDS_FPS] == 2);
    assert(defaults.value[RGDS_FILTER_MODE] == 0 && defaults.value[RGDS_DITHER] == 1);
    assert(defaults.active_preset == RGDS_PRESET_CUSTOM);
    assert(defaults.custom_image[0] == 3 && defaults.custom_image[1] == 2 &&
           defaults.custom_image[2] == 0 && defaults.custom_image[3] == 1);
    assert(rgds_settings_load(path) && rgds_settings_get(RGDS_RESOLUTION) == 3 &&
           rgds_settings_get(RGDS_FPS) == 2);
    { int w = 0, h = 0; assert(rgds_settings_size(rgds_settings_get(RGDS_RESOLUTION), &w, &h));
      assert(w == 1024 && h == 768); }
    assert_native_effective("optimized");
    assert(!rgds_settings_option_available(RGDS_RESOLUTION));
    /* Existing labels/names and 20/30/60 + all four sizes remain valid. */
    assert(rgds_settings_fps(0) == 20 && rgds_settings_fps(1) == 30 && rgds_settings_fps(2) == 60);
    for (int i = 0; i < 4; i++) {
        int w = 0, h = 0;
        assert(rgds_settings_size(i, &w, &h));
        assert((w == 320 && h == 240) || (w == 480 && h == 360) ||
               (w == 640 && h == 480) || (w == 1024 && h == 768));
    }
    assert(!strcmp(rgds_settings_category_name(RGDS_CAT_PRESETS), "Presets"));
    assert(!strcmp(rgds_settings_category_name(RGDS_CAT_DISPLAY), "Image"));
    /* Explicit legacy default flag also activates NATIVE 1024 without a profile. */
    clear_phase3_env();
    setenv("RGDS_P3_NATIVE_DEFAULT", "1", 1);
    rgds_settings_defaults(&defaults);
    assert(defaults.value[RGDS_RESOLUTION] == 3 && defaults.value[RGDS_FPS] == 2);
    unsetenv("RGDS_P3_NATIVE_DEFAULT");

    /* Existing configuration wins: no overwrite, no migration write. */
    clear_phase3_env();
    setenv("RGDS_P3_PROFILE", "optimized", 1);
    const char *legacy =
        "resolution=1\nfps=1\nfilter_mode=1\ndithering=0\nfilter_intensity=4\n"
        "vol_music=70\ndeadzone=12\nsensitivity=130\nremap_rt=7\npreset=3\n";
    write_file(path, legacy);
    char before[512], after[512];
    read_file(path, before, sizeof before);
    assert(rgds_settings_load(path));
    assert(rgds_settings_get(RGDS_RESOLUTION) == 1 && rgds_settings_get(RGDS_FPS) == 1);
    assert(rgds_settings_get(RGDS_FILTER_MODE) == 1 && rgds_settings_get(RGDS_DITHER) == 0);
    assert(rgds_settings_get(RGDS_VOL_MUSIC) == 70 && rgds_settings_get(RGDS_DEADZONE) == 12);
    assert(rgds_settings_get(RGDS_SENSITIVITY) == 130 && rgds_settings_get(RGDS_REMAP_RT) == 7);
    read_file(path, after, sizeof after);
    assert(!strcmp(before, after)); /* load never rewrites the user's file */
    struct RgdsSettingsEffective e;
    rgds_settings_effective(&e);
    assert(e.resolution_preset == 1 && e.resolution_width == 480 && e.resolution_height == 360);
    assert(e.target_hz == 30 && e.interpolation_poses == 2 && e.profile_requested &&
           !strcmp(e.profile_requested, "optimized"));
    /* Existing custom 1024/30 also survives untouched. */
    const char *custom =
        "resolution=3\nfps=1\nfilter_mode=0\ndithering=1\npreset=2\n"
        "custom_resolution=3\ncustom_fps=1\ncustom_filter_mode=0\ncustom_dithering=1\n";
    write_file(other, custom);
    assert(rgds_settings_load(other));
    assert(rgds_settings_get(RGDS_RESOLUTION) == 3 && rgds_settings_get(RGDS_FPS) == 1);
    struct RgdsSettings loaded;
    assert(rgds_settings_store_load(other, &loaded));
    assert(loaded.active_preset == RGDS_PRESET_CUSTOM && loaded.custom_image[0] == 3 &&
           loaded.custom_image[1] == 1);
    read_file(other, after, sizeof after);
    assert(!strcmp(custom, after));

    /* Effective policy query reflects real env flags and unknown profile fails closed. */
    setenv("RGDS_P3_PROFILE", "unknown", 1);
    setenv("RGDS_P2R_AUDIO_FIRST", "0", 1);
    setenv("RGDS_P2R_BUDGET", "1", 1);
    setenv("RGDS_P2_GPU_PROBE", "flat-rgb", 1);
    setenv("RGDS_P3_SHADER_EXACT", "0", 1);
    setenv("RGDS_P3_TEXTURE_CONST", "1", 1);
    rgds_settings_effective(&e);
    assert(e.native_default == 1 && !strcmp(e.profile_requested, "unknown"));
    assert(!strcmp(e.profile_effective, "optimized"));
    assert(e.audio_first == 0 && e.budget_admission == 1 && e.effects_exact == 0);
    clear_phase3_env();
    setenv("RGDS_P3_PROFILE", "reference", 1);
    setenv("RGDS_P2R_AUDIO_FIRST", "1", 1);
    setenv("RGDS_P2_GPU_PROBE", "exact", 1);
    setenv("RGDS_P3_SHADER_EXACT", "1", 1);
    setenv("RGDS_P3_TEXTURE_CONST", "0", 1);
    rgds_settings_effective(&e);
    assert(e.audio_first == 1 && e.budget_admission == 0 && e.effects_exact == 1);
    assert(!strcmp(e.profile_effective, "reference"));

    /* Model resolution masks: Plus exposes 1024, Original masks it.
     * An imported/fresh 1024 preference is preserved and falls back to the
     * prepared 320x240 session mode on Original without rewriting options. */
    clear_phase3_env();
    setenv("RGDS_P3_PROFILE", "optimized", 1);
    rgds_settings_set_resolution_mask(UINT32_C(0x0f));
    assert(rgds_settings_resolution_available(3));
    struct RgdsPanel panel = {0};
    prepare_calls = select_calls = 0;
    assert(rgds_settings_load(path)); /* existing 480x30 file */
    assert(rgds_platform_register_settings(&panel, 0));
    assert(prepare_calls == 1 && select_calls == 1 && last_selected == 1 &&
           rgds_platform_effective_resolution() == 1);
    remove(path);
    prepare_calls = select_calls = 0;
    assert(rgds_settings_load(path)); /* fresh env default = 1024/60 */
    assert(rgds_settings_get(RGDS_RESOLUTION) == 3 && rgds_settings_get(RGDS_FPS) == 2);
    assert(rgds_platform_register_settings(&panel, 0));
    assert(prepare_calls == 1 && select_calls == 1 && last_selected == 3 &&
           rgds_platform_effective_resolution() == 3);
    rgds_settings_set_resolution_mask(UINT32_C(0x07)); /* Original model */
    assert(!rgds_settings_resolution_available(3));
    assert(rgds_settings_resolution_available(0) && rgds_settings_resolution_available(1) &&
           rgds_settings_resolution_available(2));
    remove(path);
    prepare_calls = select_calls = 0;
    assert(rgds_settings_load(path)); /* preference 3, unavailable on Original */
    assert(rgds_settings_get(RGDS_RESOLUTION) == 3 && rgds_settings_get(RGDS_FPS) == 2);
    assert(rgds_platform_register_settings(&panel, 0));
    assert(prepare_calls == 1 && select_calls == 1 && last_selected == 0 &&
           rgds_platform_effective_resolution() == 0);
    assert(rgds_settings_get(RGDS_RESOLUTION) == 3); /* persisted choice untouched */
    rmdir(dir);

    if (argc == 2 && !strcmp(argv[1], "--log-once")) {
        char logdir[] = "/tmp/rgds-p3-log-XXXXXX";
        assert(mkdtemp(logdir));
        char logpath[256];
        snprintf(logpath, sizeof logpath, "%s/options.txt", logdir);
        assert(rgds_settings_load(logpath));
        rmdir(logdir);
        return 0;
    }
    puts("PASS: NATIVE 1024/60 default, existing config preserved, effective query, Plus/Original masks");
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix="rgds p3 settings ") as td:
    d = Path(td)
    src = d / "p3_settings_test.c"
    exe = d / "p3_settings_test"
    src.write_text(C_SOURCE)
    subprocess.run([
        "cc", "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror",
        "-Iport", "-Iport/abi", "-Icontracts",
        str(ROOT / "port/rgds_settings.c"),
        str(ROOT / "port/rgds_settings_store.c"),
        str(ROOT / "port/platform_settings.c"),
        str(src), "-o", str(exe),
    ], check=True, cwd=ROOT)
    r = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True)
    assert r.returncode == 0, (r.stdout, r.stderr)
    assert "PASS: NATIVE 1024/60 default" in r.stdout, r.stdout
    env = dict(os.environ, RGDS_P3_PROFILE="optimized", RGDS_P2R_AUDIO_FIRST="1",
               RGDS_P2R_BUDGET="0", RGDS_P2_GPU_PROBE="exact",
               RGDS_P3_SHADER_EXACT="1", RGDS_P3_TEXTURE_CONST="0")
    r = subprocess.run([str(exe), "--log-once"], cwd=ROOT, env=env, capture_output=True, text=True)
    assert r.returncode == 0, (r.stdout, r.stderr)
    line = [x for x in r.stderr.splitlines() if x.startswith("[settings] effective profile=")]
    assert line, r.stderr
    expected = ("[settings] effective profile=optimized requested=optimized "
                "resolution=1024x768 preset=3 target=60 logic_hz=20 interpolation_poses=3 "
                "two_panels=1 effects_exact=1 audio_first=1 budget_admission=0 "
                "dynamic_resolution=0 frameskip=0 auto_reduction=0 native_default=1")
    assert line[-1] == expected, line[-1]
print("PASS: p3 settings fixture (new default, preservation, effective telemetry, model masks)")
