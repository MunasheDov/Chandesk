/*
 * ChanDesk Build Script (Pure C11, zero CMake, zero scripting dependencies).
 *
 * Bootstrap once:
 *   Linux:   cc -std=c11 -O2 -I. -o nob nob.c
 *   Windows: gcc -std=c11 -O2 -I. -o nob.exe nob.c
 *
 * Usage:
 *   ./nob                Generate containers, lint, and build Linux Release
 *   ./nob gen            Regenerate gen/containers.h from app/containers.def
 *   ./nob lint           Run style & boundary checker
 *   ./nob release        Build Linux Release (bin/chandesk)
 *   ./nob debug          Build Linux Debug (ASan + UBSan)
 *   ./nob test           Build & run headless core tests (Linux)
 *   ./nob debug test     Build & run headless core tests under ASan + UBSan
 *   ./nob win            Build CRT-free Windows x64 Release (bin/chandesk.exe)
 *   ./nob win-test       Build CRT-free Windows x64 test binary (bin/test_core.exe)
 *   ./nob dist           Build Linux + Win64 Release, bundle fonts/desktop, emit dist/chandesk-manifest.ini
 *   ./nob kit-check      Compile examples/hello_kit.c against only base/ + platform/ (zero app/)
 *   ./nob bench          Build Linux Release with --verify-* benchmark harness
 *   ./nob all            Gen + Lint + Linux Release + tests + Windows Release + win-test
 *   ./nob clean          Remove build/ and bin/
 *   Flags: -v / --verbose, -jN, --no-lint
 */

#include "base/nob.h"
#include "base/base_updater.h"
#include "app/chan_version.h"

#ifndef _WIN32
#include <dirent.h>
#include <sys/stat.h>
#endif

static const char *const kAppCoreSrcs[] = {
    "app/chan_config.c",
    "app/chan_nav.c",
    "app/chan_widgets.c",
    "app/chan_comment_embed.c",
    "app/chan_post.c",
    "app/chan_views.c",
    "app/chan_popovers.c",
    "app/chan_ram_treemap.c",
};

static const char *const kAppRuntimeSrcs[] = {
    "app/chan_jobs.c",
    "app/chan_main.c",
};

static const char *const kLinuxOsSrcs[] = {
    "platform/os_linux_font.c",
    "platform/os_linux_x11.c",
    "platform/os_linux_net.c",
    "platform/os_linux_media.c",
    "platform/os_linux_sys.c",
};

static const char *const kWinOsSrcs[] = {
    "platform/os_win32_window.c",
    "platform/os_win32_font.c",
    "platform/os_win32_net.c",
    "platform/os_win32_media.c",
};

typedef u32 TargetOS;
enum {
    TARGET_LINUX = 0,
    TARGET_WIN32 = 1,
};

typedef u32 BuildCfg;
enum {
    CFG_RELEASE = 0,
    CFG_DEBUG   = 1,
    CFG_BENCH   = 2,
};

static void obj_paths(const char *obj_dir, const char *src, char *obj_out, isize obj_cap,
                      char *dep_out, isize dep_cap) {
    const char *base = cstr_find_last_char(src, '/');
    base = base ? base + 1 : src;
    char stem[128];
    cstr_copy_cstr(stem, (isize)sizeof(stem), base);
    char *dot = (char *)cstr_find_last_char(stem, '.');
    if (dot) *dot = 0;
    cstr_fmt(obj_out, obj_cap, "%s/%s.o", obj_dir, stem);
    cstr_fmt(dep_out, dep_cap, "%s/%s.d", obj_dir, stem);
}

static const char *pick_cc(TargetOS os) {
#ifdef _WIN32
    const char *env = getenv("CC");
    if (os == TARGET_WIN32) return (env && env[0]) ? env : "gcc";
    return (env && env[0]) ? env : "gcc";
#else
    if (os == TARGET_WIN32) {
        const char *env = getenv("WIN_CC");
        return (env && env[0]) ? env : "x86_64-w64-mingw32-gcc";
    }
    const char *env = getenv("CC");
    return (env && env[0]) ? env : "gcc";
#endif
}

static const char *pick_windres(void) {
#ifdef _WIN32
    const char *env = getenv("WINDRES");
    return (env && env[0]) ? env : "windres";
#else
    const char *env = getenv("WIN_RC");
    return (env && env[0]) ? env : "x86_64-w64-mingw32-windres";
#endif
}

static const char *pick_win_ar(void) {
#ifdef _WIN32
    const char *env = getenv("AR");
    return (env && env[0]) ? env : "ar";
#else
    const char *env = getenv("WIN_AR");
    return (env && env[0]) ? env : "x86_64-w64-mingw32-ar";
#endif
}

typedef struct {
    char  **items;
    isize   count;
    isize   cap;
} PathList;

static void path_list_push(PathList *pl, const char *p) {
    if (pl->count >= pl->cap) {
        isize ncap = pl->cap > 0 ? pl->cap * 2 : 64;
        pl->items = (char **)nob_xrealloc(pl->items, (usize)ncap * sizeof(char *));
        pl->cap = ncap;
    }
    isize len = cstr_len(p);
    char *cp = (char *)nob_xrealloc(0, (usize)len + 1);
    mem_copy(cp, p, (usize)len + 1);
    pl->items[pl->count++] = cp;
}

static void path_list_free(PathList *pl) {
    for (isize i = 0; i < pl->count; ++i) free(pl->items[i]);
    free(pl->items);
    pl->items = 0;
    pl->count = 0;
    pl->cap = 0;
}

static void collect_c_files_rec(const char *dir, PathList *out) {
#ifdef _WIN32
    char pat[512];
    cstr_fmt(pat, (isize)sizeof(pat), "%s\\*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (cstr_eq(fd.cFileName, ".") || cstr_eq(fd.cFileName, "..")) continue;
        char full[512];
        cstr_fmt(full, (isize)sizeof(full), "%s/%s", dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            collect_c_files_rec(full, out);
        } else if (str_ends_with_nocase(str_from_cstr(fd.cFileName), STR(".c"))) {
            path_list_push(out, full);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de = 0;
    while ((de = readdir(d)) != 0) {
        if (cstr_eq(de->d_name, ".") || cstr_eq(de->d_name, "..")) continue;
        char full[512];
        cstr_fmt(full, (isize)sizeof(full), "%s/%s", dir, de->d_name);
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            collect_c_files_rec(full, out);
        } else if (str_ends_with_nocase(str_from_cstr(de->d_name), STR(".c"))) {
            path_list_push(out, full);
        }
    }
    closedir(d);
#endif
}

static const char *kWinWebmLib = "build/win-webm/libwebm_codecs.a";

static b32 build_win_webm_archive(i32 jobs) {
    const char *dir = "build/win-webm";
    if (!nob_mkdir_p(dir)) return 0;

    const char *cc = pick_cc(TARGET_WIN32);
    const char *stamp = "build/win-webm/.flags";
    char sig[256];
    cstr_fmt(sig, (isize)sizeof(sig), "cc=%s webm=v1-o2", cc);
    nob_sync_flags_stamp(stamp, sig);

    PathList srcs = {0};
    path_list_push(&srcs, "third_party/win32_crt_shims.c");
    path_list_push(&srcs, "third_party/nestegg/src/nestegg.c");
    path_list_push(&srcs, "third_party/stb/stb_vorbis.c");
    collect_c_files_rec("third_party/opus", &srcs);
    collect_c_files_rec("third_party/libvpx", &srcs);

    PathList objs = {0};
    NobPool pool;
    nob_pool_init(&pool, jobs);
    b32 any_rebuilt = 0;

    for (isize i = 0; i < srcs.count; ++i) {
        const char *s = srcs.items[i];
        char obj[512];
        cstr_fmt(obj, (isize)sizeof(obj), "%s/w_%03lld.o", dir, (i64)i);
        path_list_push(&objs, obj);
        const char *deps[] = { s, stamp };
        if (!nob_needs_rebuild(obj, deps, countof(deps))) continue;
        any_rebuilt = 1;

        NobCmd cmd = {0};
        nob_cmd_push(&cmd, cc);
        nob_cmd_add(&cmd,
            "-std=c99", "-O2", "-DNDEBUG", "-w",
            "-fno-stack-protector", "-fno-asynchronous-unwind-tables", "-fno-unwind-tables",
            "-ffunction-sections", "-fdata-sections"
        );
        if (cstr_starts_with(s, "third_party/nestegg/")) {
            nob_cmd_add(&cmd, "-Ithird_party/nestegg/include");
        } else if (cstr_starts_with(s, "third_party/stb/")) {
            nob_cmd_add(&cmd, "-DSTB_VORBIS_NO_STDIO", "-DSTB_VORBIS_NO_INTEGER_CONVERSION");
        } else if (cstr_starts_with(s, "third_party/opus/")) {
            nob_cmd_add(&cmd,
                "-DOPUS_BUILD", "-DFIXED_POINT=1", "-DDISABLE_FLOAT_API", "-DVAR_ARRAYS",
                "-DHAVE_LRINTF", "-DHAVE_LRINT",
                "-Ithird_party/opus/include", "-Ithird_party/opus/celt",
                "-Ithird_party/opus/silk", "-Ithird_party/opus/silk/fixed", "-Ithird_party/opus/src"
            );
        } else if (cstr_starts_with(s, "third_party/libvpx/")) {
            nob_cmd_add(&cmd, "-D_CRTIMP=", "-Ithird_party/libvpx/config", "-Ithird_party/libvpx");
        }
        nob_cmd_add(&cmd, "-c", s, "-o", obj);
        nob_pool_submit(&pool, &cmd, 0);
        nob_cmd_free(&cmd);
    }
    if (!nob_pool_finish(&pool)) {
        path_list_free(&srcs);
        path_list_free(&objs);
        return 0;
    }

    b32 need_ar = any_rebuilt || (nob_mtime_ns(kWinWebmLib) == 0);
    if (!need_ar && nob_needs_rebuild(kWinWebmLib, (const char *const *)objs.items, objs.count)) {
        need_ar = 1;
    }
    b32 ok = 1;
    if (need_ar) {
        NobCmd ar = {0};
        nob_cmd_add(&ar, pick_win_ar(), "rcs", kWinWebmLib);
        for (isize i = 0; i < objs.count; ++i) nob_cmd_push(&ar, objs.items[i]);
        ok = nob_run_sync(&ar, "[AR] build/win-webm/libwebm_codecs.a");
        nob_cmd_free(&ar);
    }
    path_list_free(&srcs);
    path_list_free(&objs);
    return ok;
}

static void append_common_cc_flags(NobCmd *cmd, TargetOS os, BuildCfg cfg, b32 is_linux_os) {
    nob_cmd_add(cmd,
        "-std=c11",
        "-Wall",
        "-Wextra",
        "-Wno-unused-parameter",
        "-Wno-unused-function",
        "-Wno-missing-field-initializers",
        "-I."
    );
    if (os == TARGET_LINUX && is_linux_os) {
        nob_cmd_add(cmd, "-I/usr/include/freetype2");
    }
    if (os == TARGET_WIN32) {
        nob_cmd_add(cmd,
            "-DWIN32_LEAN_AND_MEAN", "-D_WIN32_WINNT=0x0601", "-DCOBJMACROS",
            "-Ithird_party/libvpx/config", "-Ithird_party/libvpx", "-Ithird_party/opus/include",
            "-fno-stack-protector", "-Wstack-usage=4096"
        );
    }
    if (cfg == CFG_DEBUG) {
        nob_cmd_add(cmd, "-O0", "-g");
        if (os == TARGET_LINUX) {
            nob_cmd_add(cmd, "-fsanitize=address,undefined", "-fno-omit-frame-pointer");
        }
    } else {
        nob_cmd_add(cmd,
            "-Os",
            "-DNDEBUG",
            "-flto=auto",
            "-fno-asynchronous-unwind-tables",
            "-fno-unwind-tables",
            "-fno-stack-protector",
            "-ffunction-sections",
            "-fdata-sections"
        );
        if (os == TARGET_LINUX) {
            nob_cmd_add(cmd, "-fvisibility=hidden");
        }
        if (cfg == CFG_BENCH) {
            nob_cmd_add(cmd, "-DCHANDESK_BENCH=1", "-DBASE_PROFILE=1");
        }
    }
}

static b32 run_codegen(void) {
    if (!nob_mkdir_p("bin") || !nob_mkdir_p("gen")) return 0;
#ifdef _WIN32
    const char *gen_bin = "bin/gen_containers.exe";
    const char *cc = pick_cc(TARGET_WIN32);
#else
    const char *gen_bin = "bin/gen_containers";
    const char *cc = pick_cc(TARGET_LINUX);
#endif
    const char *tool_deps[] = { "tools/gen_containers.c", "base/nob.h", "base/base.h", "base/base_str.h" };
    if (nob_needs_rebuild(gen_bin, tool_deps, countof(tool_deps))) {
        NobCmd cmd = {0};
        nob_cmd_push(&cmd, cc);
        nob_cmd_add(&cmd, "-std=c11", "-O2", "-Wall", "-Wextra", "-I.", "tools/gen_containers.c", "-o", gen_bin);
        b32 ok = nob_run_sync(&cmd, "[CC] bin/gen_containers");
        nob_cmd_free(&cmd);
        if (!ok) return 0;
    }
    const char *gen_deps[] = { "app/containers.def", gen_bin };
    if (nob_needs_rebuild("gen/containers.h", gen_deps, countof(gen_deps))) {
        NobCmd run = {0};
        nob_cmd_add(&run, gen_bin, "app/containers.def", "gen/containers.h");
        b32 ok = nob_run_sync(&run, 0);
        nob_cmd_free(&run);
        if (!ok) return 0;
    }
#ifdef _WIN32
    const char *tw_bin = "bin/gen_tweaks.exe";
#else
    const char *tw_bin = "bin/gen_tweaks";
#endif
    const char *tw_tool_deps[] = { "tools/gen_tweaks.c", "base/nob.h", "base/base.h", "base/base_str.h" };
    if (nob_needs_rebuild(tw_bin, tw_tool_deps, countof(tw_tool_deps))) {
        NobCmd cmd = {0};
        nob_cmd_push(&cmd, cc);
        nob_cmd_add(&cmd, "-std=c11", "-O2", "-Wall", "-Wextra", "-I.", "tools/gen_tweaks.c", "-o", tw_bin);
        b32 ok = nob_run_sync(&cmd, "[CC] bin/gen_tweaks");
        nob_cmd_free(&cmd);
        if (!ok) return 0;
    }
    const char *tw_deps[] = { "app/tweaks.def", tw_bin };
    if (nob_needs_rebuild("gen/tweaks.h", tw_deps, countof(tw_deps))) {
        NobCmd run = {0};
        nob_cmd_add(&run, tw_bin, "app/tweaks.def", "gen/tweaks.h");
        b32 ok = nob_run_sync(&run, 0);
        nob_cmd_free(&run);
        if (!ok) return 0;
    }
#ifdef _WIN32
    const char *ic_bin = "bin/gen_icon.exe";
#else
    const char *ic_bin = "bin/gen_icon";
#endif
    const char *ic_tool_deps[] = { "tools/gen_icon.c", "base/nob.h", "base/base.h", "base/base_str.h" };
    if (nob_needs_rebuild(ic_bin, ic_tool_deps, countof(ic_tool_deps))) {
        NobCmd cmd = {0};
        nob_cmd_push(&cmd, cc);
        nob_cmd_add(&cmd, "-std=c11", "-O2", "-Wall", "-Wextra", "-I.", "tools/gen_icon.c");
#ifndef _WIN32
        nob_cmd_push(&cmd, "-lm");
#endif
        nob_cmd_add(&cmd, "-o", ic_bin);
        b32 ok = nob_run_sync(&cmd, "[CC] bin/gen_icon");
        nob_cmd_free(&cmd);
        if (!ok) return 0;
    }
    const char *ic_deps[] = { "tools/gen_icon.c", ic_bin };
    if (nob_needs_rebuild("assets/chandesk.ico", ic_deps, countof(ic_deps)) ||
        nob_needs_rebuild("assets/chandesk.png", ic_deps, countof(ic_deps)) ||
        nob_needs_rebuild("gen/icon_data.h", ic_deps, countof(ic_deps))) {
        NobCmd run = {0};
        nob_cmd_push(&run, ic_bin);
        b32 ok = nob_run_sync(&run, 0);
        nob_cmd_free(&run);
        if (!ok) return 0;
    }
    return 1;
}

static b32 run_clint(b32 include_rep) {
    if (!nob_mkdir_p("bin")) return 0;
#ifdef _WIN32
    const char *out_bin = "bin/clint.exe";
    const char *cc = pick_cc(TARGET_WIN32);
#else
    const char *out_bin = "bin/clint";
    const char *cc = pick_cc(TARGET_LINUX);
#endif
    const char *deps[] = {
        "tools/clint_cli.c",
        "tools/clint/clint.h",
        "tools/clint/clint_tables.h",
        "tools/clint/clint_scan.h",
        "tools/clint/clint_rep.h",
        "base/base.h",
        "base/base_str.h",
        "base/nob.h",
    };
    if (nob_needs_rebuild(out_bin, deps, countof(deps))) {
        NobCmd cmd = {0};
        nob_cmd_push(&cmd, cc);
        nob_cmd_add(&cmd,
            "-std=c11", "-O2", "-s", "-Wall", "-Wextra", "-Wno-unused-function",
            "-I.", "tools/clint_cli.c", "-o", out_bin
        );
        b32 ok = nob_run_sync(&cmd, "[CC] bin/clint");
        nob_cmd_free(&cmd);
        if (!ok) return 0;
    }
    NobCmd run = {0};
    nob_cmd_push(&run, out_bin);
    if (!include_rep) nob_cmd_push(&run, "--no-rep");
    b32 ok = nob_run_sync(&run, include_rep ? "[LINT] bin/clint" : "[LINT] bin/clint --no-rep");
    nob_cmd_free(&run);
    return ok;
}

static b32 run_clint_tests(BuildCfg cfg) {
    if (!nob_mkdir_p("bin")) return 0;
#ifdef _WIN32
    const char *out_bin = "bin/test_clint.exe";
    const char *cc = pick_cc(TARGET_WIN32);
#else
    const char *out_bin = (cfg == CFG_DEBUG) ? "bin/test_clint_asan" : "bin/test_clint";
    const char *cc = pick_cc(TARGET_LINUX);
#endif
    const char *deps[] = {
        "tools/test_clint.c",
        "tools/clint/clint.h",
        "tools/clint/clint_tables.h",
        "tools/clint/clint_scan.h",
        "tools/clint/clint_rep.h",
        "base/base.h",
        "base/base_str.h",
        "base/nob.h",
    };
    if (nob_needs_rebuild(out_bin, deps, countof(deps))) {
        NobCmd cmd = {0};
        nob_cmd_push(&cmd, cc);
        nob_cmd_add(&cmd, "-std=c11", "-Wall", "-Wextra", "-Wno-unused-function", "-I.");
        if (cfg == CFG_DEBUG) {
#ifndef _WIN32
            nob_cmd_add(&cmd, "-O0", "-g", "-fsanitize=address,undefined");
#else
            nob_cmd_add(&cmd, "-O0", "-g");
#endif
        } else {
            nob_cmd_add(&cmd, "-O2");
        }
        nob_cmd_add(&cmd, "tools/test_clint.c", "-o", out_bin);
        b32 ok = nob_run_sync(&cmd, "[CC] test_clint");
        nob_cmd_free(&cmd);
        if (!ok) return 0;
    }
    NobCmd run = {0};
    nob_cmd_push(&run, out_bin);
    b32 ok = nob_run_sync(&run, (cfg == CFG_DEBUG) ? "[TEST] test_clint (asan)" : "[TEST] test_clint");
    nob_cmd_free(&run);
    return ok;
}

static b32 link_binary(const char *cc, TargetOS os, BuildCfg cfg, const char *out_bin,
                       const char *const *link_in, isize n_in, b32 is_app) {
    if (!nob_needs_rebuild(out_bin, link_in, n_in)) {
        if (is_app) nob_print("[UP-TO-DATE] %s\n", out_bin);
        return 1;
    }
    NobCmd cmd = {0};
    nob_cmd_push(&cmd, cc);
    for (isize i = 0; i < n_in - 2; ++i) nob_cmd_push(&cmd, link_in[i]);
    nob_cmd_add(&cmd, "-o", out_bin);
    if (cfg == CFG_DEBUG) {
        if (os == TARGET_LINUX) nob_cmd_add(&cmd, "-fsanitize=address,undefined");
    } else {
        nob_cmd_add(&cmd, "-Os", "-flto=auto", "-Wl,--gc-sections", "-s");
    }
    if (os == TARGET_WIN32) {
        if (is_app) {
            nob_cmd_add(&cmd,
                "-nostdlib",
                "-mwindows",
                "-Wl,-e,WinMainCRTStartup",
                "-Wl,--subsystem,windows:6.1",
                "-lkernel32", "-luser32", "-lgdi32", "-lshell32",
                "-lole32", "-lwinhttp", "-lwinmm", "-lpsapi"
            );
        } else {
            nob_cmd_add(&cmd, "-nostdlib", "-mconsole", "-Wl,-e,mainCRTStartup", "-lkernel32");
        }
    } else if (is_app) {
        nob_cmd_add(&cmd, "-ldl", "-lpthread");
    }
    char label[256];
    cstr_fmt(label, (isize)sizeof(label), "[LD] %s", out_bin);
    b32 ok = nob_run_sync(&cmd, label);
    nob_cmd_free(&cmd);
    if (!ok) return 0;
    if (is_app) {
        i64 sz = nob_file_size(out_bin);
        if (sz > 0) nob_print("[OK] %s (%.1f KB)\n", out_bin, (f64)sz / 1024.0);
    }
    return 1;
}

static b32 build_target(TargetOS os, BuildCfg cfg, b32 build_app, b32 build_test, i32 jobs) {
    const char *os_name = (os == TARGET_WIN32) ? "win" : "linux";
    const char *cfg_name = (cfg == CFG_DEBUG) ? "debug" : (cfg == CFG_BENCH ? "bench" : "release");
    const char *cc = pick_cc(os);

    char obj_dir[256];
    cstr_fmt(obj_dir, (isize)sizeof(obj_dir), "build/%s-%s", os_name, cfg_name);
    if (!nob_mkdir_p(obj_dir) || !nob_mkdir_p("bin")) {
        nob_die("failed to create build/bin directories");
    }

    char stamp_path[300];
    char stamp_sig[256];
    cstr_fmt(stamp_path, (isize)sizeof(stamp_path), "%s/.flags", obj_dir);
    cstr_fmt(stamp_sig, (isize)sizeof(stamp_sig), "cc=%s os=%s cfg=%s c11=v3", cc, os_name, cfg_name);
    nob_sync_flags_stamp(stamp_path, stamp_sig);

    char bin_stamp[300];
    char bin_sig[128];
    cstr_fmt(bin_stamp, (isize)sizeof(bin_stamp), "build/.bin-%s-cfg", os_name);
    cstr_fmt(bin_sig, (isize)sizeof(bin_sig), "%s-%s", os_name, cfg_name);
    nob_sync_flags_stamp(bin_stamp, bin_sig);

    const char *srcs[32];
    b32         is_linux_os[32];
    isize       n_srcs = 0;

    isize n_core = countof(kAppCoreSrcs);
    for (isize i = 0; i < n_core; ++i) {
        srcs[n_srcs] = kAppCoreSrcs[i];
        is_linux_os[n_srcs++] = 0;
    }

    isize app_extra_start = n_srcs;
    isize app_extra_cnt = 0;
    if (build_app) {
        for (isize i = 0; i < countof(kAppRuntimeSrcs); ++i) {
            srcs[n_srcs] = kAppRuntimeSrcs[i];
            is_linux_os[n_srcs++] = 0;
            app_extra_cnt++;
        }
        const char *const *os_list = (os == TARGET_WIN32) ? kWinOsSrcs : kLinuxOsSrcs;
        isize os_cnt = (os == TARGET_WIN32) ? countof(kWinOsSrcs) : countof(kLinuxOsSrcs);
        for (isize i = 0; i < os_cnt; ++i) {
            srcs[n_srcs] = os_list[i];
            is_linux_os[n_srcs++] = (os == TARGET_LINUX);
            app_extra_cnt++;
        }
    }

    isize test_idx = -1;
    if (build_test) {
        test_idx = n_srcs;
        srcs[n_srcs] = "app/test_core.c";
        is_linux_os[n_srcs++] = 0;
    }

    NobPool pool;
    nob_pool_init(&pool, jobs);
    char obj_bufs[32][512];
    char dep_bufs[32][512];

    for (isize i = 0; i < n_srcs; ++i) {
        obj_paths(obj_dir, srcs[i], obj_bufs[i], (isize)sizeof(obj_bufs[i]), dep_bufs[i], (isize)sizeof(dep_bufs[i]));
        if (!nob_needs_rebuild_dep(obj_bufs[i], srcs[i], dep_bufs[i], stamp_path)) continue;

        NobCmd cmd = {0};
        nob_cmd_push(&cmd, cc);
        append_common_cc_flags(&cmd, os, cfg, is_linux_os[i]);
        nob_cmd_add(&cmd, "-MMD", "-MF", dep_bufs[i], "-c", srcs[i], "-o", obj_bufs[i]);

        char label[256];
        cstr_fmt(label, (isize)sizeof(label), "[CC %s-%s] %s", os_name, cfg_name, srcs[i]);
        nob_pool_submit(&pool, &cmd, label);
        nob_cmd_free(&cmd);
    }
    if (!nob_pool_finish(&pool)) return 0;

    if (build_app) {
        char res_obj[512];
        res_obj[0] = 0;
        if (os == TARGET_WIN32) {
            if (!build_win_webm_archive(jobs)) return 0;
            cstr_fmt(res_obj, (isize)sizeof(res_obj), "%s/chandesk_res.o", obj_dir);
            const char *rc_deps[] = { "assets/chandesk.rc", "assets/chandesk.ico", "app/chan_version.h" };
            if (nob_needs_rebuild(res_obj, rc_deps, countof(rc_deps))) {
                NobCmd rcmd = {0};
                nob_cmd_push(&rcmd, pick_windres());
                nob_cmd_add(&rcmd, "-I.", "-Iassets", "-O", "coff", "-i", "assets/chandesk.rc", "-o", res_obj);
                b32 ok = nob_run_sync(&rcmd, "[RC] assets/chandesk.rc");
                nob_cmd_free(&rcmd);
                if (!ok) return 0;
            }
        }
        const char *out_bin = (os == TARGET_WIN32) ? "bin/chandesk.exe" : "bin/chandesk";
        const char *link_in[32];
        isize n_in = 0;
        for (isize i = 0; i < n_core; ++i) link_in[n_in++] = obj_bufs[i];
        for (isize i = 0; i < app_extra_cnt; ++i) link_in[n_in++] = obj_bufs[app_extra_start + i];
        if (os == TARGET_WIN32) link_in[n_in++] = kWinWebmLib;
        if (res_obj[0]) link_in[n_in++] = res_obj;
        link_in[n_in++] = stamp_path;
        link_in[n_in++] = bin_stamp;
        if (!link_binary(cc, os, cfg, out_bin, link_in, n_in, 1)) return 0;
    }

    if (build_test) {
        const char *out_bin = (os == TARGET_WIN32) ? "bin/test_core.exe" : "bin/test_core";
        const char *link_in[32];
        isize n_in = 0;
        for (isize i = 0; i < n_core; ++i) link_in[n_in++] = obj_bufs[i];
        link_in[n_in++] = obj_bufs[test_idx];
        link_in[n_in++] = stamp_path;
        link_in[n_in++] = bin_stamp;
        if (!link_binary(cc, os, cfg, out_bin, link_in, n_in, 0)) return 0;
    }

    return 1;
}

static b32 nob_copy_file(const char *src, const char *dst, b32 exec_perm) {
    isize len = 0;
    char *data = nob_read_file(src, &len);
    if (!data) {
        nob_print("[ERR] failed to read %s\n", src);
        return 0;
    }
    b32 ok = nob_write_file(dst, data, len);
    free(data);
    if (!ok) {
        nob_print("[ERR] failed to write %s\n", dst);
        return 0;
    }
#ifndef _WIN32
    if (exec_perm) chmod(dst, 0755);
#else
    (void)exec_perm;
#endif
    return 1;
}

static b32 run_dist(i32 jobs) {
    if (!build_target(TARGET_LINUX, CFG_RELEASE, 1, 0, jobs)) return 0;
    if (!build_target(TARGET_WIN32, CFG_RELEASE, 1, 0, jobs)) return 0;

    if (!nob_mkdir_p("dist/chandesk-linux/assets/fonts") ||
        !nob_mkdir_p("dist/chandesk-win64/assets/fonts")) {
        nob_print("[ERR] failed to create dist/ directories\n");
        return 0;
    }

    if (!nob_copy_file("bin/chandesk", "dist/chandesk-linux/chandesk", 1) ||
        !nob_copy_file("bin/chandesk", "dist/chandesk-linux-x64", 1) ||
        !nob_copy_file("bin/chandesk.exe", "dist/chandesk-win64/chandesk.exe", 0) ||
        !nob_copy_file("bin/chandesk.exe", "dist/chandesk-win64.exe", 0)) {
        return 0;
    }

    static const char *const kFonts[] = {
        "Arimo-Bold.ttf",
        "Arimo-Regular.ttf",
        "JetBrainsMono-Regular.ttf",
        "Roboto-Bold.ttf",
        "Roboto-Regular.ttf",
    };
    for (isize i = 0; i < countof(kFonts); ++i) {
        char src[256], dst_lin[256], dst_win[256];
        cstr_fmt(src, (isize)sizeof(src), "assets/fonts/%s", kFonts[i]);
        cstr_fmt(dst_lin, (isize)sizeof(dst_lin), "dist/chandesk-linux/assets/fonts/%s", kFonts[i]);
        cstr_fmt(dst_win, (isize)sizeof(dst_win), "dist/chandesk-win64/assets/fonts/%s", kFonts[i]);
        if (!nob_copy_file(src, dst_lin, 0) || !nob_copy_file(src, dst_win, 0)) return 0;
    }

    if (!nob_copy_file("assets/chandesk.png", "dist/chandesk-linux/chandesk.png", 0)) {
        return 0;
    }

    static const char kDesktop[] =
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=ChanDesk\n"
        "Comment=Native C11 4chan Desktop Client\n"
        "Exec=./chandesk\n"
        "Icon=chandesk.png\n"
        "Terminal=false\n"
        "Categories=Network;\n";
    if (!nob_write_file("dist/chandesk-linux/chandesk.desktop",
                        kDesktop, (isize)sizeof(kDesktop) - 1)) {
        return 0;
    }

    isize lin_len = 0, win_len = 0;
    char *lin_data = nob_read_file("bin/chandesk", &lin_len);
    char *win_data = nob_read_file("bin/chandesk.exe", &win_len);
    if (!lin_data || !win_data) {
        free(lin_data);
        free(win_data);
        return 0;
    }
    char lin_sha[UPD_SHA256_HEX_CAP], win_sha[UPD_SHA256_HEX_CAP];
    upd_sha256_hex((const u8 *)lin_data, (usize)lin_len, lin_sha);
    upd_sha256_hex((const u8 *)win_data, (usize)win_len, win_sha);
    free(lin_data);
    free(win_data);

    char *cl_raw = 0;
    isize cl_raw_len = 0;
    cl_raw = nob_read_file("CHANGELOG.md", &cl_raw_len);
    usize mcap = 2048u + (usize)UPD_CHANGELOG_CAP;
    char *manifest = (char *)calloc(1, mcap);
    if (!manifest) {
        free(cl_raw);
        return 0;
    }
    isize mlen = cstr_fmt(manifest, (isize)mcap,
        "version = %s\n"
        "notes = ChanDesk v%s\n"
        "linux_url = chandesk-linux-x64\n"
        "linux_sha256 = %s\n"
        "linux_size = %lld\n"
        "win_url = chandesk-win64.exe\n"
        "win_sha256 = %s\n"
        "win_size = %lld\n",
        CHAN_VERSION_STR, CHAN_VERSION_STR,
        lin_sha, (i64)lin_len,
        win_sha, (i64)win_len);
    if (cl_raw && cl_raw_len > 0) {
        Str rem = str_make(cl_raw, cl_raw_len);
        isize sec_start = -1;
        char *cl_out = (char *)calloc(1, (usize)UPD_CHANGELOG_CAP);
        isize cl_out_len = 0;
        isize pos = 0;
        while (pos <= rem.len) {
            isize eol = pos;
            while (eol < rem.len && rem.data[eol] != '\n') eol++;
            Str line = str_trim(str_slice(rem, pos, eol));
            b32 is_hdr = (pos < rem.len) && upd_changelog_parse_header(line, 0, 0);
            if ((is_hdr || pos == rem.len) && sec_start >= 0) {
                Str sec = str_trim(str_slice(rem, sec_start, pos));
                isize need = sec.len + (cl_out_len > 0 ? 2 : 0);
                if (sec.len > 0 && cl_out && cl_out_len + need < UPD_CHANGELOG_CAP) {
                    if (cl_out_len > 0) {
                        cl_out[cl_out_len++] = '\n';
                        cl_out[cl_out_len++] = '\n';
                    }
                    mem_copy(cl_out + cl_out_len, sec.data, (usize)sec.len);
                    cl_out_len += sec.len;
                } else if (sec.len > 0) {
                    break;
                }
            }
            if (is_hdr) sec_start = pos;
            if (pos == rem.len) break;
            pos = (eol < rem.len) ? (eol + 1) : rem.len;
        }
        if (cl_out && cl_out_len > 0 && mlen + cl_out_len + 16 < (isize)mcap) {
            mlen += cstr_fmt(manifest + mlen, (isize)mcap - mlen, "\n[changelog]\n%.*s\n", (i32)cl_out_len, cl_out);
        }
        free(cl_out);
    }
    free(cl_raw);
    b32 wrote_ok = nob_write_file("dist/chandesk-manifest.ini", manifest, mlen);
    free(manifest);
    if (!wrote_ok) return 0;

    nob_print("[DIST] v%s\n", CHAN_VERSION_STR);
    nob_print("  Linux: dist/chandesk-linux-x64 (%lld bytes)\n", (i64)lin_len);
    nob_print("  Win64: dist/chandesk-win64.exe (%lld bytes)\n", (i64)win_len);
    nob_print("  Manifest: dist/chandesk-manifest.ini\n");
    return 1;
}

static b32 run_kit_check(b32 also_win) {
    if (!nob_mkdir_p("bin")) return 0;
    {
        NobCmd cmd = {0};
        nob_cmd_push(&cmd, pick_cc(TARGET_LINUX));
        nob_cmd_add(&cmd,
            "-std=c11", "-Os", "-Wall", "-Wextra",
            "-Wno-unused-parameter", "-Wno-unused-function", "-Wno-missing-field-initializers",
            "-I.", "-I/usr/include/freetype2",
            "examples/hello_kit.c"
        );
        for (isize i = 0; i < countof(kLinuxOsSrcs); ++i) nob_cmd_push(&cmd, kLinuxOsSrcs[i]);
        nob_cmd_add(&cmd, "-ldl", "-lpthread", "-o", "bin/hello_kit");
        b32 ok = nob_run_sync(&cmd, "[KIT] bin/hello_kit (base+platform only)");
        nob_cmd_free(&cmd);
        if (!ok) return 0;
    }
    if (also_win) {
        if (!build_win_webm_archive(0)) return 0;
        NobCmd cmd = {0};
        nob_cmd_push(&cmd, pick_cc(TARGET_WIN32));
        nob_cmd_add(&cmd,
            "-std=c11", "-Os", "-Wall", "-Wextra",
            "-Wno-unused-parameter", "-Wno-unused-function", "-Wno-missing-field-initializers",
            "-DWIN32_LEAN_AND_MEAN", "-D_WIN32_WINNT=0x0601", "-DCOBJMACROS",
            "-Ithird_party/libvpx/config", "-Ithird_party/libvpx", "-Ithird_party/opus/include",
            "-fno-stack-protector", "-Wstack-usage=4096",
            "-I.", "examples/hello_kit.c"
        );
        for (isize i = 0; i < countof(kWinOsSrcs); ++i) nob_cmd_push(&cmd, kWinOsSrcs[i]);
        nob_cmd_push(&cmd, kWinWebmLib);
        nob_cmd_add(&cmd,
            "-nostdlib", "-mwindows", "-Wl,-e,WinMainCRTStartup",
            "-Wl,--subsystem,windows:6.1",
            "-lkernel32", "-luser32", "-lgdi32", "-lshell32",
            "-lole32", "-lwinhttp", "-lwinmm", "-lpsapi",
            "-o", "bin/hello_kit.exe"
        );
        b32 ok = nob_run_sync(&cmd, "[KIT] bin/hello_kit.exe (base+platform only)");
        nob_cmd_free(&cmd);
        if (!ok) return 0;
    }
    return 1;
}

int main(int argc, char **argv) {
    NOB_SELF_REBUILD(argc, argv, "base/nob.h", "base/base.h", "base/base_str.h",
                     "base/base_updater.h", "app/chan_version.h");

    b32 do_clean = 0;
    b32 do_gen = 0;
    b32 do_lint = 0;
    b32 do_no_lint = 0;
    b32 do_debug = 0;
    b32 do_release = 0;
    b32 do_bench = 0;
    b32 do_test = 0;
    b32 do_win = 0;
    b32 do_win_test = 0;
    b32 do_dist = 0;
    b32 do_kit_check = 0;
    b32 do_all = 0;
    i32 jobs = 0;

    for (i32 i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (cstr_eq(a, "-v") || cstr_eq(a, "--verbose")) {
            g_nob_verbose = 1;
        } else if (cstr_starts_with(a, "-j") && a[2]) {
            i64 jv = 0;
            if (str_parse_i64(str_from_cstr(a + 2), &jv)) jobs = (i32)jv;
        } else if (cstr_eq(a, "clean")) {
            do_clean = 1;
        } else if (cstr_eq(a, "gen")) {
            do_gen = 1;
        } else if (cstr_eq(a, "lint")) {
            do_lint = 1;
        } else if (cstr_eq(a, "--no-lint")) {
            do_no_lint = 1;
        } else if (cstr_eq(a, "debug")) {
            do_debug = 1;
        } else if (cstr_eq(a, "release")) {
            do_release = 1;
        } else if (cstr_eq(a, "bench")) {
            do_bench = 1;
        } else if (cstr_eq(a, "test")) {
            do_test = 1;
        } else if (cstr_eq(a, "win") || cstr_eq(a, "windows")) {
            do_win = 1;
        } else if (cstr_eq(a, "win-test")) {
            do_win_test = 1;
        } else if (cstr_eq(a, "dist")) {
            do_dist = 1;
        } else if (cstr_eq(a, "kit-check")) {
            do_kit_check = 1;
        } else if (cstr_eq(a, "all")) {
            do_all = 1;
        } else if (cstr_eq(a, "-h") || cstr_eq(a, "--help")) {
            nob_print("Usage: %s [release|debug|test|gen|lint|win|win-test|dist|kit-check|bench|all|clean] [-v] [-jN] [--no-lint]\n", argv[0]);
            return 0;
        } else {
            nob_die("unknown argument '%s' (try --help)", a);
        }
    }

    if (do_clean) {
        nob_print("[CLEAN] build/ bin/\n");
        nob_rm_rf("build");
        nob_rm_rf("bin");
        if (!do_gen && !do_lint && !do_debug && !do_release && !do_bench &&
            !do_test && !do_win && !do_win_test && !do_all) {
            return 0;
        }
    }

    if (!run_codegen()) return 1;
    if (do_gen && !do_lint && !do_debug && !do_release && !do_bench &&
        !do_test && !do_win && !do_win_test && !do_all) {
        return 0;
    }

    if (!do_no_lint) {
        if (!run_clint(do_lint)) return 1;
    }
    if (do_lint && !do_debug && !do_release && !do_bench &&
        !do_test && !do_win && !do_win_test && !do_dist && !do_kit_check && !do_all) {
        return 0;
    }

    if (do_dist) {
        return run_dist(jobs) ? 0 : 1;
    }

    if (do_kit_check) {
        return run_kit_check(do_win) ? 0 : 1;
    }

    if (do_all) {
        if (!build_target(TARGET_LINUX, CFG_RELEASE, 1, 1, jobs)) return 1;
        NobCmd run = {0};
        nob_cmd_add(&run, "./bin/test_core");
        if (!nob_run_sync(&run, "[TEST] ./bin/test_core")) return 1;
        nob_cmd_free(&run);
        if (!run_clint_tests(CFG_RELEASE)) return 1;
        if (!build_target(TARGET_WIN32, CFG_RELEASE, 1, 1, jobs)) return 1;
        return 0;
    }

    if (!do_debug && !do_release && !do_bench && !do_test && !do_win && !do_win_test) {
#ifdef _WIN32
        do_win = 1;
#else
        do_release = 1;
#endif
    }

    if (do_debug) {
        if (!build_target(TARGET_LINUX, CFG_DEBUG, 1, 1, jobs)) return 1;
        if (do_test) {
            NobCmd run = {0};
            nob_cmd_add(&run, "./bin/test_core");
            b32 ok = nob_run_sync(&run, "[TEST] ./bin/test_core (debug/asan)");
            nob_cmd_free(&run);
            if (!ok) return 1;
            if (!run_clint_tests(CFG_DEBUG)) return 1;
        }
    } else if (do_bench) {
        if (!build_target(TARGET_LINUX, CFG_BENCH, 1, 0, jobs)) return 1;
        const char *pdeps[] = { "tools/prof_dump.c", "base/nob.h", "base/base_prof.h", "base/base.h", "base/base_str.h" };
        if (nob_needs_rebuild("bin/prof_dump", pdeps, countof(pdeps))) {
            NobCmd pcmd = {0};
            nob_cmd_push(&pcmd, pick_cc(TARGET_LINUX));
            nob_cmd_add(&pcmd, "-std=c11", "-O2", "-Wall", "-Wextra", "-Wno-unused-function",
                        "-I.", "tools/prof_dump.c", "-o", "bin/prof_dump");
            b32 ok = nob_run_sync(&pcmd, "[CC] bin/prof_dump");
            nob_cmd_free(&pcmd);
            if (!ok) return 1;
        }
    } else if (do_release || do_test) {
        if (!build_target(TARGET_LINUX, CFG_RELEASE, do_release, do_test, jobs)) return 1;
        if (do_test) {
            NobCmd run = {0};
            nob_cmd_add(&run, "./bin/test_core");
            b32 ok = nob_run_sync(&run, "[TEST] ./bin/test_core");
            nob_cmd_free(&run);
            if (!ok) return 1;
            if (!run_clint_tests(CFG_RELEASE)) return 1;
        }
    }

    if (do_win || do_win_test) {
        if (!build_target(TARGET_WIN32, CFG_RELEASE, do_win, do_win_test, jobs)) return 1;
    }

    return 0;
}
