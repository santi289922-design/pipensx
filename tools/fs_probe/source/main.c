// fs_probe: reproduce, on real Horizon FS, the exact file operations pipensx's
// debrid large-file path performs (debrid_transfer.cpp: makeDirectories ->
// saveSplitResume -> split folder "00" -> concatenation attribute), with
// ASCII and Unicode names. Writes ONLY under sdmc:/switch/pipensx/_probe/
// (plus one create+delete probe inside an existing download folder) and logs
// to sdmc:/switch/pipensx/_probe/probe.log. No downloads, no installs.
#include <switch.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>

#define BASE "sdmc:/switch/pipensx/_probe"
static FILE* g_log;

static void logf_(const char* fmt, ...) {
    va_list a; va_start(a, fmt); vprintf(fmt, a); va_end(a);
    if (g_log) { va_start(a, fmt); vfprintf(g_log, fmt, a); va_end(a); fflush(g_log); }
    consoleUpdate(NULL);
}
#define LOG(...) logf_(__VA_ARGS__)

static int mkdirs(const char* path) {           // same rule as storage.c mkdir_one
    char b[1024]; snprintf(b, sizeof b, "%s", path);
    char* s = strchr(b, ':'); s = s ? s + 2 : b + 1;
    for (char* p = s; ; ++p) {
        char c = *p;
        if (c == '/' || c == 0) {
            *p = 0;
            if (mkdir(b, 0755) != 0 && errno != EEXIST) return -1;
            struct stat st; if (stat(b, &st) != 0) return -1;
            if (!S_ISDIR(st.st_mode)) { errno = ENOTDIR; return -1; }
            *p = c;
            if (!c) break;
        }
    }
    return 0;
}

static const char* kind(const char* p) {
    struct stat st; if (stat(p, &st) != 0) return "missing";
    return S_ISDIR(st.st_mode) ? "dir" : S_ISREG(st.st_mode) ? "file" : "other";
}

// Mirrors pipensx: saveSplitResume() then a split folder with part "00".
static int scenario(const char* label, const char* dir, const char* leaf) {
    char local[1024], tmp[1100], marker[1100], part[1100];
    int fail = 0;
    snprintf(local, sizeof local, "%s/%s", dir, leaf);
    snprintf(marker, sizeof marker, "%s.pipensx-partial", local);
    snprintf(tmp, sizeof tmp, "%s.tmp", marker);
    LOG("\n[%s] dir=%s\n[%s] leaf=%s (bytes=%zu)\n", label, dir, label, leaf, strlen(leaf));
    if (mkdirs(dir) != 0) { LOG("[%s] mkdirs FAIL errno=%d %s\n", label, errno, strerror(errno)); return 1; }
    LOG("[%s] mkdirs ok (kind=%s)\n", label, kind(dir));
    errno = 0;
    FILE* f = fopen(tmp, "wb");
    if (!f) { LOG("[%s] RESUME fopen(tmp) FAIL errno=%d %s  <== pipensx error point\n", label, errno, strerror(errno)); return 1; }
    fprintf(f, "0\n"); fclose(f);
    remove(marker);
    if (rename(tmp, marker) != 0) { LOG("[%s] rename marker FAIL errno=%d %s\n", label, errno, strerror(errno)); fail = 1; }
    else LOG("[%s] resume marker ok\n", label);
    if (mkdir(local, 0755) != 0 && errno != EEXIST) { LOG("[%s] split mkdir FAIL errno=%d %s\n", label, errno, strerror(errno)); return 1; }
    snprintf(part, sizeof part, "%s/00", local);
    f = fopen(part, "wb");
    if (!f) { LOG("[%s] part 00 fopen FAIL errno=%d %s\n", label, errno, strerror(errno)); return 1; }
    static char buf[1 << 20]; memset(buf, 0x5a, sizeof buf);
    size_t w = fwrite(buf, 1, sizeof buf, f); fclose(f);
    LOG("[%s] part 00 wrote %zu bytes\n", label, w);
    Result rc = fsdevSetConcatenationFileAttribute(local);
    struct stat st; int sr = stat(local, &st);
    LOG("[%s] concat attr rc=0x%08X -> kind=%s size=%lld\n", label, rc, kind(local), sr == 0 ? (long long)st.st_size : -1LL);
    if (R_FAILED(rc)) fail = 1;
    // cleanup (best effort): concatenation file is deleted as a file.
    if (remove(local) != 0) { remove(part); rmdir(local); }
    remove(marker); remove(tmp);
    LOG("[%s] RESULT %s\n", label, fail ? "PARTIAL" : "OK");
    return fail;
}

int main(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad; padInitializeDefault(&pad);
    mkdirs(BASE);
    g_log = fopen(BASE "/probe.log", "w");
    LOG("fs_probe 1.1  (pipensx debrid split-path reproduction)\n");

    int bad = 0;
    // A/B: same >4 GiB code path, ASCII vs Unicode names (authorized-name stand-ins).
    bad += scenario("A_ascii",   BASE "/A", "ubuntu-26.04.1-desktop-amd64.iso");
    bad += scenario("B_unicode", BASE "/B", "[Nintendo Switch] Prueba de nombre (\xd0\xbf\xd0\xbe\xd1\x80\xd1\x82 ABC 5) [NRO][RUSMulti12].zip");
    // C: isolate character classes.
    bad += scenario("C_cyrillic", BASE "/C", "\xd1\x82\xd0\xb5\xd1\x81\xd1\x82.bin");
    bad += scenario("D_brackets", BASE "/D", "[a] b [c].bin");
    bad += scenario("E_parens",   BASE "/E", "a (b 5).bin");
    // F: pipensx-style download folder name (safeComponent) + Unicode leaf.
    bad += scenario("F_folder_unicode", BASE "/downloads/Nintendo_Switch_Prueba_ABC_5_NRORUSMulti12-00000000",
                    "[Nintendo Switch] Prueba de nombre (\xd0\xbf\xd0\xbe\xd1\x80\xd1\x82 ABC 5) [NRO][RUSMulti12].zip");

    // I: names produced by the functional fix (diskSafeComponent) must be writable.
    bad += scenario("I_fix_mixed", BASE "/I", "[Nintendo Switch] Prueba de nombre (_ ABC 5) [NRO][RUSMulti12]~60ca32.zip");
    bad += scenario("I_fix_cyr",   BASE "/I", "_~41bb03.bin");
    // J: other non-ASCII classes, to document what Horizon accepts.
    bad += scenario("J_latin_accents", BASE "/J", "caf\xc3\xa9 \xc3\xb1and\xc3\xba.bin");
    bad += scenario("J_cjk",           BASE "/J", "\xe6\x97\xa5\xe6\x9c\xac.bin");

    // G: how HOS sees the existing failing task folder (read-only + 1 tmp file create/delete).
    const char* task = "sdmc:/switch/pipensx/downloads/Nintendo_Switch_Grand_Theft_Auto_V__GTA_5_NRORUSMulti12-2df1555c";
    LOG("\n[G_task] kind=%s\n", kind(task));
    FsFileSystem* sd = fsdevGetDeviceFileSystem("sdmc");
    FsDirEntryType et = 0;
    Result rc = sd ? fsFsGetEntryType(sd, task + 5, &et) : 0xFFFFFFFF;
    LOG("[G_task] fsFsGetEntryType rc=0x%08X type=%d (0=dir 1=file)\n", rc, (int)et);
    char probe[512]; snprintf(probe, sizeof probe, "%s/_fs_probe.tmp", task);
    errno = 0; FILE* f = fopen(probe, "wb");
    LOG("[G_task] create ascii tmp inside: %s errno=%d %s\n", f ? "OK" : "FAIL", errno, strerror(errno));
    if (f) { fclose(f); remove(probe); }

    // H: archive-bit simulation on a probe folder (the hypothesis already ruled out by attrib).
    const char* arch = BASE "/H_archsim";
    mkdirs(arch);
    rc = fsdevSetConcatenationFileAttribute(arch);
    char child[512]; snprintf(child, sizeof child, "%s/x.tmp", arch);
    errno = 0; f = fopen(child, "wb");
    LOG("\n[H_archsim] attr rc=0x%08X kind=%s child fopen=%s errno=%d %s\n", rc, kind(arch), f ? "OK" : "FAIL", errno, strerror(errno));
    if (f) fclose(f);
    remove(child); if (remove(arch) != 0) rmdir(arch);

    LOG("\nDONE: %d scenario(s) not OK. Log: " BASE "/probe.log\nPress + to exit.\n", bad);
    if (g_log) fclose(g_log);
    while (appletMainLoop()) { padUpdate(&pad); if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break; consoleUpdate(NULL); }
    consoleExit(NULL);
    return 0;
}
