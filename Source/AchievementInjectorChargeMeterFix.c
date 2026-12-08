/*
 * Achievement Injector - Charge Meter Fix
 *
 * Patch for "Achievement Injector" by Nicklaj (https://www.nexusmods.com/skyrimspecialedition/mods/126220).
 * This file contains no code or data from Achievement Injector; it only adjusts one value in its
 * plugin at runtime.
 *
 * The bug
 * -------
 * Achievement Injector 1.4.x keeps its popup menu ("AchievementWidget") open for the whole session,
 * with depthPriority 3 (one above the HUD Menu, which is 2).
 *
 * Skyrim's HUD charge meter (HUDChargeMeter, the enchanted weapon / staff bars next to the
 * health/magicka/stamina bars) only updates when the top-most open menu below depth 6 has
 * depthPriority == 2, meaning "nothing but the HUD is up". With the popup sitting at depth 3 that
 * check never passes, so the meters never appear.
 *
 * The fix
 * -------
 * Change the depth Achievement Injector gives its widget from 3 to 2. The game sorts its menu stack
 * by depth every frame with a stable sort, so the widget, which opens after the HUD, still draws
 * on top of the HUD, but the charge meter check now passes again.
 *
 * The AchievementWidget constructor sets the depth and the menu flags on the same object:
 *     C6 43 18 03            mov  byte ptr [rbx+18h], 3        ; depthPriority = 3
 *     81 4B 1C 02 88 01 00   or   dword ptr [rbx+1Ch], 18802h  ; kAlwaysOpen|kAllowSaving|
 *                                                              ; kCustomRendering|kAssignCursorToRenderer
 * The flag value 18802h is specific to this menu, so the plugin looks for that OR, then for the
 * depth store on the same register within 64 bytes either side, and changes the 3 to a 2. Any base
 * register (including r8-r15 and the SIB encodings of rsp/r12) is accepted, so a rebuild of
 * Achievement Injector that only changes register allocation or instruction order still matches.
 * If there isn't exactly one such pair, it changes nothing and says so in its log.
 *
 * Dependency
 * ----------
 * This DLL imports SKSEPlugin_Version from AchievementInjector.dll (see AchievementInjector.def).
 * That makes AchievementInjector.dll a hard load-time dependency: if it is missing, Windows refuses
 * to load this plugin. SKSE loads plugins in alphabetical order (on Windows and under Wine/Proton),
 * so AchievementInjector.dll is always loaded first and the import resolves to it.
 *
 * No C runtime
 * ------------
 * The plugin is built without the C runtime (-nostdlib) and only imports from kernel32, shell32 and
 * AchievementInjector.dll. The log is assembled in a static buffer and written with one WriteFile.
 *
 * Build (MinGW-w64): see build.sh.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PLUGIN_NAME "AchievementInjectorChargeMeterFix"
#define PLUGIN_VERSION 3

#define DEPTH_FROM 3
#define DEPTH_TO 2
#define SEARCH_WINDOW 64

/* ---- freestanding helpers -------------------------------------------------------------------- */

/* GCC may emit calls to these even without the C runtime. */
void* memset(void* dst, int value, size_t count) {
    unsigned char* d = dst;
    while (count--) *d++ = (unsigned char)value;
    return dst;
}

void* memcpy(void* dst, const void* src, size_t count) {
    unsigned char* d = dst;
    const unsigned char* s = src;
    while (count--) *d++ = *s++;
    return dst;
}

/* ---- SKSE64 plugin API (C layout) ------------------------------------------------------------ */

typedef struct SKSEInterface {
    uint32_t skseVersion;
    uint32_t runtimeVersion;
    uint32_t editorVersion;
    uint32_t isEditor;
    void* (*QueryInterface)(uint32_t id);
    uint32_t (*GetPluginHandle)(void);
    uint32_t (*GetReleaseIndex)(void);
    const void* (*GetPluginInfo)(const char* name);
} SKSEInterface;

/* Used by SKSE for Skyrim 1.6.x (AE). Layout must match SKSEPluginVersionData. */
typedef struct SKSEPluginVersionData {
    uint32_t dataVersion;
    uint32_t pluginVersion;
    char name[256];
    char author[256];
    char supportEmail[252];
    uint32_t versionIndependenceEx;
    uint32_t versionIndependence;
    uint32_t compatibleVersions[16];
    uint32_t seVersionRequired;
} SKSEPluginVersionData;

_Static_assert(sizeof(SKSEPluginVersionData) == 0x350, "SKSEPluginVersionData layout");

enum {
    kVersionIndependentEx_NoStructUse = 1 << 0,
    kVersionIndependent_Signatures = 1 << 1,
};

/* Used by SKSE for Skyrim 1.5.97 (SE). */
typedef struct PluginInfo {
    uint32_t infoVersion;
    const char* name;
    uint32_t version;
} PluginInfo;

__declspec(dllexport) const SKSEPluginVersionData SKSEPlugin_Version = {
    1,              /* dataVersion */
    PLUGIN_VERSION, /* pluginVersion */
    PLUGIN_NAME,    /* name */
    "",             /* author */
    "",             /* supportEmail */
    kVersionIndependentEx_NoStructUse, /* uses no game structures */
    kVersionIndependent_Signatures,    /* finds its target by byte signature, not by address */
    {0},
    0,
};

/* Achievement Injector's own SKSEPlugin_Version, imported from AchievementInjector.dll. */
__declspec(dllimport) extern const SKSEPluginVersionData AI_SKSEPlugin_Version;

/* ---- log ------------------------------------------------------------------------------------- */

static char g_log[1024];
static size_t g_logLen;

static void log_str(const char* s, size_t max) {
    for (size_t i = 0; i < max && s[i] && g_logLen < sizeof(g_log); ++i) g_log[g_logLen++] = s[i];
}

static void log_s(const char* s) { log_str(s, (size_t)-1); }

static void log_hex(uint64_t value, int digits) {
    static const char hex[] = "0123456789ABCDEF";
    char buf[16];
    if (digits < 1 || digits > 16) digits = 16;
    for (int i = digits - 1; i >= 0; --i, value >>= 4) buf[i] = hex[value & 0xF];
    log_s("0x");
    log_str(buf, (size_t)digits);
}

static void log_dec(uint32_t value) {
    char buf[10];
    int n = 0;
    do buf[n++] = (char)('0' + value % 10); while ((value /= 10) && n < 10);
    while (n) {
        char c[2] = {buf[--n], 0};
        log_s(c);
    }
}

/* Writes the log next to skse64.log. Tries the Steam folder, then the GOG one. */
static void log_flush(void) {
    static const wchar_t* const folders[] = {
        L"\\My Games\\Skyrim Special Edition\\SKSE\\",
        L"\\My Games\\Skyrim Special Edition GOG\\SKSE\\",
    };
    static const wchar_t file[] = L"" PLUGIN_NAME ".log";
    wchar_t path[MAX_PATH + 128];
    wchar_t docs[MAX_PATH];

    if (SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, SHGFP_TYPE_CURRENT, docs) != S_OK) return;

    for (size_t f = 0; f < sizeof(folders) / sizeof(folders[0]); ++f) {
        size_t n = 0;
        for (const wchar_t* s = docs; *s && n < MAX_PATH; ++s) path[n++] = *s;
        for (const wchar_t* s = folders[f]; *s; ++s) path[n++] = *s;
        for (const wchar_t* s = file; *s; ++s) path[n++] = *s;
        path[n] = 0;

        HANDLE h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD written;
            WriteFile(h, g_log, (DWORD)g_logLen, &written, NULL);
            CloseHandle(h);
            return;
        }
    }
}

/* ---- signature ------------------------------------------------------------------------------- */

/*
 * Decodes "[REX] opcode ModRM(mod=01, reg=regField) [SIB] disp8" at p, i.e. an instruction on
 * [base+disp8]. Returns the base register (0-15) and points *disp at the disp8 byte, or returns -1.
 * rsp/r12 as base need a SIB byte (24h); other bases don't. A REX prefix is only taken as such if it
 * is 0x41 (REX.B), the only prefix these two instructions can carry.
 * The caller guarantees at least 9 readable bytes from p.
 */
static int decode_mem_disp8(const uint8_t* lo, const uint8_t* p, uint8_t opcode, uint8_t regField,
                            const uint8_t** disp) {
    uint8_t modrm;
    int rm;
    const uint8_t* q = p + 2;
    if (p[0] != opcode) return -1;
    modrm = p[1];
    if ((modrm & 0xC0) != 0x40 || ((modrm >> 3) & 7) != regField) return -1;
    rm = modrm & 7;
    if (rm == 4) {
        if (*q != 0x24) return -1; /* only [base+disp8], no index */
        ++q;
    }
    *disp = q;
    return rm | ((p > lo && p[-1] == 0x41) ? 8 : 0);
}

typedef struct Match {
    uint8_t* imm;  /* the depth byte to rewrite */
    int count;     /* number of matching pairs in the module */
} Match;

/* or dword ptr [reg+1Ch], 18802h  ->  [41] 81 /1 [24] 1C 02 88 01 00 */
static int flags_or_register(const uint8_t* lo, const uint8_t* p) {
    const uint8_t* d;
    int reg = decode_mem_disp8(lo, p, 0x81, 1, &d);
    if (reg < 0 || d[0] != 0x1C || d[1] != 0x02 || d[2] != 0x88 || d[3] != 0x01 || d[4] != 0x00) return -1;
    return reg;
}

/* mov byte ptr [reg+18h], imm8  ->  [41] C6 /0 [24] 18 ib, imm8 being 3 (unpatched) or 2 (patched) */
static uint8_t* find_depth_store(const uint8_t* lo, const uint8_t* hi, const uint8_t* at, int reg) {
    const uint8_t* from = at - lo > SEARCH_WINDOW ? at - SEARCH_WINDOW : lo;
    const uint8_t* to = hi - at > SEARCH_WINDOW + 9 ? at + SEARCH_WINDOW : hi - 9;
    uint8_t* found = NULL;
    for (const uint8_t* p = from; p < to; ++p) {
        const uint8_t* d;
        if (decode_mem_disp8(lo, p, 0xC6, 0, &d) == reg && d[0] == 0x18 && (d[1] == DEPTH_FROM || d[1] == DEPTH_TO)) {
            if (found) return NULL; /* two candidates: ambiguous */
            found = (uint8_t*)d + 1;
        }
    }
    return found;
}

static void scan_code(const uint8_t* lo, const uint8_t* hi, Match* m) {
    for (const uint8_t* p = lo; p + 9 <= hi; ++p) {
        int reg;
        if (*p != 0x81 || (reg = flags_or_register(lo, p)) < 0) continue;
        uint8_t* imm = find_depth_store(lo, hi, p, reg);
        if (imm) {
            m->imm = imm;
            ++m->count;
        }
    }
}

static Match find_target(HMODULE module) {
    Match m = {NULL, 0};
    const uint8_t* base = (const uint8_t*)module;
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
    const IMAGE_NT_HEADERS64* nt;
    const IMAGE_SECTION_HEADER* sec;

    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return m;
    nt = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return m;

    sec = IMAGE_FIRST_SECTION(nt);
    for (WORD s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || sec->Misc.VirtualSize < 16) continue;
        scan_code(base + sec->VirtualAddress, base + sec->VirtualAddress + sec->Misc.VirtualSize, &m);
    }
    return m;
}

/* ---- fix ------------------------------------------------------------------------------------- */

static void apply_fix(void) {
    HMODULE module = NULL;
    Match m;

    /* The module that actually provided our import, whatever its path. */
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)(const void*)&AI_SKSEPlugin_Version, &module)) {
        log_s("Could not find the loaded AchievementInjector.dll; nothing was changed.\r\n");
        return;
    }

    m = find_target(module);
    if (m.count == 0) {
        log_s("Signature not found in AchievementInjector.dll. This version of Achievement Injector is not "
              "supported (made for 1.4.1); nothing was changed.\r\n");
        return;
    }
    if (m.count > 1) {
        log_s("Signature found more than once in AchievementInjector.dll; nothing was changed.\r\n");
        return;
    }
    if (*m.imm == DEPTH_TO) {
        log_s("AchievementInjector.dll already gives the widget depth 2; nothing to do.\r\n");
        return;
    }

    DWORD old;
    if (!VirtualProtect(m.imm, 1, PAGE_EXECUTE_READWRITE, &old)) {
        log_s("VirtualProtect failed (error ");
        log_dec(GetLastError());
        log_s("); nothing was changed.\r\n");
        return;
    }
    *m.imm = DEPTH_TO;
    VirtualProtect(m.imm, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), m.imm, 1);

    log_s("Patched AchievementInjector.dll+");
    log_hex((uint64_t)(m.imm - (uint8_t*)module), 8);
    log_s(": widget depthPriority 3 -> 2.\r\nFix applied. The enchantment charge meter should show again.\r\n");
}

/* ---- SKSE entry points ----------------------------------------------------------------------- */

__declspec(dllexport) bool SKSEPlugin_Query(const SKSEInterface* skse, PluginInfo* info) {
    info->infoVersion = 1;
    info->name = PLUGIN_NAME;
    info->version = PLUGIN_VERSION;
    return skse && !skse->isEditor;
}

__declspec(dllexport) bool SKSEPlugin_Load(const SKSEInterface* skse) {
    if (!skse) return false;

    log_s(PLUGIN_NAME " v");
    log_dec(PLUGIN_VERSION);
    log_s("\r\nAchievement Injector: ");
    log_str(AI_SKSEPlugin_Version.name, sizeof(AI_SKSEPlugin_Version.name));
    log_s(" by ");
    log_str(AI_SKSEPlugin_Version.author, sizeof(AI_SKSEPlugin_Version.author));
    log_s(" (plugin version ");
    log_hex(AI_SKSEPlugin_Version.pluginVersion, 8);
    log_s(")\r\n");

    /* AchievementInjector.dll is an import of this DLL, so it is always loaded by now. Its widget
       menu is only created after a save loads, so patching here is in time. */
    apply_fix();
    log_flush();
    return true;
}

/* Entry point (no C runtime). */
BOOL WINAPI DllEntry(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(instance);
    return TRUE;
}
