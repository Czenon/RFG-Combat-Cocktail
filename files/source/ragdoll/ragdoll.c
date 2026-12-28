// Ragdoll key for Red Faction Guerrilla Re-Mars-tered (single-player only).
// A key that makes the player go limp. It is the game's own ragdoll, the one explosions cause: he keeps the speed he has,
// and the game lets him get up once he has been lying on something for a moment. Nothing on disk is changed.
//
// The file has two roles. As ragdoll.dll it is the mod. When no other mod provides dinput8.dll, a copy with that name
// passes the game's input calls on to Windows and loads the separate mods that are there.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
typedef uint8_t u8; typedef uint32_t u32;

// ---- addresses, for the image base 0x400000 ----
#define A_CALL_HUMANS    0x007EDF25u  // main loop, right after all skeletons of this frame are done
#define A_HUMANS         0x00ADA8E0u
#define A_RAGDOLL        0x00AC9B00u  // bool human_ragdoll(human*, bool from the network, int who did it); starts with the pose and speed of this moment
#define A_FRAME_TIME     0x01519560u
#define A_PLAYER         0x03023874u
#define A_IS_MULTIPLAYER 0x02FEB588u
static u32 g_delta;
#define ADDR(a) ((u32)(a) + g_delta)
#define P32(p, o) (*(u32 *)((u8 *)(p) + (o)))
#define F32(p, o) (*(float *)((u8 *)(p) + (o)))
#define U8(p, o)  (*(u8 *)((u8 *)(p) + (o)))

static char g_dir[MAX_PATH], g_file[MAX_PATH];
static FILE *g_log; static int g_log_lines;
static void logf_(const char *f, ...) {
    if (!g_log || g_log_lines > 300) return;
    g_log_lines++;
    va_list a; va_start(a, f); vfprintf(g_log, f, a); va_end(a);
    fputc('\n', g_log); fflush(g_log);
}

// ---- settings ----
static int cfg_key = 'K', cfg_enabled = 1;
static int key_code(const char *k) {            // "X", "5", "F6", "Mouse4", "CapsLock" ... or a Windows key number like 0x58
    static const struct { const char *name; int vk; } names[] = {
        { "Mouse3", VK_MBUTTON }, { "Mouse4", VK_XBUTTON1 }, { "Mouse5", VK_XBUTTON2 }, { "CapsLock", VK_CAPITAL }, { "Tab", VK_TAB }, { "Space", VK_SPACE },
        { "LeftShift", VK_LSHIFT }, { "RightShift", VK_RSHIFT }, { "LeftCtrl", VK_LCONTROL }, { "RightCtrl", VK_RCONTROL }, { "LeftAlt", VK_LMENU }, { "RightAlt", VK_RMENU },
        { "Insert", VK_INSERT }, { "Delete", VK_DELETE }, { "Home", VK_HOME }, { "End", VK_END }, { "PageUp", VK_PRIOR }, { "PageDown", VK_NEXT },
        { "Up", VK_UP }, { "Down", VK_DOWN }, { "Left", VK_LEFT }, { "Right", VK_RIGHT }, { "Enter", VK_RETURN }, { "Backspace", VK_BACK },
        { "Num0", VK_NUMPAD0 }, { "Num1", VK_NUMPAD1 }, { "Num2", VK_NUMPAD2 }, { "Num3", VK_NUMPAD3 }, { "Num4", VK_NUMPAD4 }, { "Num5", VK_NUMPAD5 },
        { "Num6", VK_NUMPAD6 }, { "Num7", VK_NUMPAD7 }, { "Num8", VK_NUMPAD8 }, { "Num9", VK_NUMPAD9 } };
    int c = k[0]; if (c >= 'a' && c <= 'z') c -= 32;
    if (c && !k[1]) return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : 0;
    if (c == 'F' && k[1] >= '1' && k[1] <= '9') {
        int n = k[1] - '0'; if (k[2] >= '0' && k[2] <= '9' && !k[3]) n = n * 10 + k[2] - '0'; else if (k[2]) return 0;
        return n >= 1 && n <= 24 ? VK_F1 + n - 1 : 0;
    }
    if (c == '0' && (k[1] | 32) == 'x') { int v = (int)strtoul(k + 2, 0, 16); return v > 0 && v < 255 ? v : 0; }
    for (u32 i = 0; i < sizeof names / sizeof *names; i++) if (!lstrcmpiA(k, names[i].name)) return names[i].vk;
    return 0;
}
static int game_in_front(void) { DWORD pid = 0; HWND w = GetForegroundWindow(); if (w) GetWindowThreadProcessId(w, &pid); return pid == GetCurrentProcessId(); }

static float read_number(const char *t) {       // accepts 0.3 and 0,3
    float v = 0, f = 0.1f; int any = 0;
    while (*t == ' ') t++;
    for (; *t >= '0' && *t <= '9'; t++) { v = v * 10 + (float)(*t - '0'); any = 1; }
    if (*t == '.' || *t == ',') for (t++; *t >= '0' && *t <= '9'; t++, f *= 0.1f) { v += f * (float)(*t - '0'); any = 1; }
    return any ? v : -1;
}

// ---- the key ----
static const char *refused(u8 *p) {
    if (U8(ADDR(A_IS_MULTIPLAYER), 0)) return "multiplayer";
    if ((u32)p < 0x10000 || !P32(p, 0x32C) || U8(p, 0xB0) != 1) return "no character";
    if (!(F32(ADDR(A_FRAME_TIME), 0) > 0)) return "the game is paused";
    if (P32(p, 0xAC4) != 0xFFFFFFFFu || (P32(p, 0xB8) & 0x8000)) return "in a vehicle or fixed to something";
    if (P32(p, 0x2F4) == 3) return "at a mounted gun";
    if (P32(p, 0x2F4) == 4) return "dead";
    if (P32(p, 0xDCC) & 0x88) return "the game has taken the controls";                  // disable_controls, script_controlled
    if (((int (__attribute__((thiscall)) *)(u8 *))P32(P32(p, 0), 0x10))(p) & 0xFF) return "dead";
    u32 r = P32(p, 0x33C); if (r != 0 && r != 2 && r != 3) return "already down";       // 2: getting up, which can be broken off
    return 0;
}
static void __cdecl before_humans(void) {               // once a frame, on the game's main thread
    static int was_down; int down = (GetAsyncKeyState(cfg_key) & 0x8000) != 0, hit = down && !was_down; was_down = down;
    if (!hit || !cfg_enabled || !game_in_front()) return;
    u8 *p = (u8 *)P32(ADDR(A_PLAYER), 0); const char *why = refused(p);
    if (why) { logf_("no ragdoll: %s", why); return; }
    float *v = (float *)(p + 0x270); float x = v[0], y = v[1], z = v[2];
    int ok = (((int (__cdecl *)(u8 *, int, int))ADDR(A_RAGDOLL))(p, 0, -1) & 0xFF) && P32(p, 0x33C) == 1;
    logf_(ok ? "ragdoll, speed %.1f %.1f %.1f m/s" : "the game refused the ragdoll", x, y, z);
}

// ---- hook installation ----
static int readable(const void *p, u32 n) {
    MEMORY_BASIC_INFORMATION m;
    if ((u32)p < 0x10000 || !VirtualQuery(p, &m, sizeof m)) return 0;
    if (m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
    return (u32)p + n <= (u32)m.BaseAddress + m.RegionSize;
}
static u8 *g_pool; static u32 g_pool_at;
static void emit(const void *p, u32 n) { memcpy(g_pool + g_pool_at, p, n); g_pool_at += n; }
static void emit_rel(u8 op, u32 target) { u8 *d = g_pool + g_pool_at; d[0] = op; *(u32 *)(d + 1) = target - ((u32)d + 5); g_pool_at += 5; }
static void sse(int restore) {                          // keep xmm0-7: the game's compiler relies on some surviving
    static const u8 down[] = { 0x81, 0xEC, 0x80, 0, 0, 0 }, up[] = { 0x81, 0xC4, 0x80, 0, 0, 0 };
    if (!restore) emit(down, 6);
    for (int i = 0; i < 8; i++) { u8 m[] = { 0x0F, restore ? 0x10 : 0x11, (u8)(0x44 | i << 3), 0x24, (u8)(i * 16) }; emit(m, 5); }
    if (restore) emit(up, 6);
}
static void emit_mine(void *fn) {                       // call fn() and leave every register as it was
    static const u8 a[] = { 0x9C, 0x60, 0xFC }, z[] = { 0x61, 0x9D };
    emit(a, 3); sse(0); emit_rel(0xE8, (u32)fn); sse(1); emit(z, 2);
}
static u32 make_around(void *before, u32 fn, void *after) {
    u32 e = (u32)g_pool + g_pool_at; static const u8 ret = 0xC3;
    if (before) emit_mine(before);
    if (after) { emit_rel(0xE8, fn); emit_mine(after); emit(&ret, 1); } else emit_rel(0xE9, fn);
    return e;
}
static int calls(u32 at, u32 fn) { u8 *p = (u8 *)ADDR(at); return readable(p, 5) && p[0] == 0xE8 && (u32)p + 5 + P32(p, 1) == ADDR(fn); }
static int starts(u32 at, const u8 *b, u32 n) { return readable((void *)ADDR(at), 16) && !memcmp((void *)ADDR(at), b, n); }
static void redirect(u32 at, u8 op, u32 target) {
    u8 *p = (u8 *)ADDR(at); DWORD old;
    VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
    p[0] = op; *(u32 *)(p + 1) = target - ((u32)p + 5);
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}


__declspec(dllexport) int __cdecl InstallHooks(u32 image) {
    static int done; if (done) return done; done = -1;
    g_delta = image - 0x400000u;
    static const u8 RAG[] = { 0x83,0xEC,0x0C,0x53,0x55,0x56,0x8B,0x74,0x24,0x1C,0x57,0x85,0xF6,0x74 };
    if (!calls(A_CALL_HUMANS, A_HUMANS) || !starts(A_RAGDOLL, RAG, sizeof RAG)) { logf_("this version of the game is not the one this mod was made for - mod disabled, game unchanged"); return done; }
    g_pool = VirtualAlloc(0, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!g_pool) return done;
    redirect(A_CALL_HUMANS, 0xE8, make_around(before_humans, ADDR(A_HUMANS), 0));
    return done = 1;
}
static float number(const char *f, const char *key, const char *normal, float low, float high) {
    char t[32]; GetPrivateProfileStringA("Ragdoll", key, normal, t, sizeof t, f);
    float v = read_number(t); if (v < 0) v = read_number(normal);
    return v < low ? low : v > high ? high : v;
}
static int settings(char *f, char *t) {                  // f, t: room for a path and a word. Also while the game runs, when Mod Options changed something
    _snprintf(f, MAX_PATH + 32, "%sragdoll.ini", g_dir); f[MAX_PATH + 31] = 0;
    cfg_enabled = number(f, "Enabled", "1", 0, 1) > 0;
    GetPrivateProfileStringA("Ragdoll", "Key", "K", t, 40, f); int key = key_code(t); if (key) cfg_key = key;
    return key;
}
__declspec(dllexport) void __cdecl RagdollReload(void) { char f[MAX_PATH + 32], t[40]; settings(f, t); logf_("settings read again: enabled=%d, key %s", cfg_enabled, t); }
__declspec(dllexport) void __cdecl RagdollStart(void) {
    static LONG once; if (InterlockedExchange(&once, 1)) return;
    char f[MAX_PATH + 32], t[40]; int key = settings(f, t);
    if (number(f, "Log", "1", 0, 1) > 0) { _snprintf(f, sizeof f, "%sragdoll.log", g_dir); f[sizeof f - 1] = 0; g_log = fopen(f, "w"); }
    logf_("Ragdoll key 1.1, enabled=%d, key %s%s", cfg_enabled, key ? t : "K", key ? "" : " (the key in the .ini was not recognised)");
    if (InstallHooks((u32)GetModuleHandleA(0)) == 1) logf_("ready");
}

// ---- the dinput8.dll role ----
static HMODULE real(void) {
    static HMODULE h;
    if (!h) { char p[MAX_PATH + 16]; UINT n = GetSystemDirectoryA(p, MAX_PATH); if (n && n < MAX_PATH) { lstrcatA(p, "\\dinput8.dll"); h = LoadLibraryA(p); } }
    return h;
}
static void load(const char *dll, const char *fn) {
    char f[MAX_PATH + 32]; _snprintf(f, sizeof f, "%s%s", g_dir, dll); f[sizeof f - 1] = 0;
    HMODULE m = LoadLibraryA(f); void (__cdecl *go)(void) = m ? (void (__cdecl *)(void))GetProcAddress(m, fn) : 0;
    if (go) go();
}
HRESULT WINAPI My_DirectInput8Create(HINSTANCE i, DWORD v, const void *riid, void **out, void *outer) {
    static LONG once;
    if (!InterlockedExchange(&once, 1) && !lstrcmpiA(g_file, "dinput8.dll")) { load("impact_sounds.dll", "ImpactStart"); load("first_person.dll", "FirstPersonStart"); load("shootdodge.dll", "ShootdodgeStart"); load("dual_pistols.dll", "DualPistolsStart"); load("ragdoll.dll", "RagdollStart"); load("mod_options.dll", "ModOptionsStart"); }
    typedef HRESULT (WINAPI *fn)(HINSTANCE, DWORD, const void *, void **, void *);
    fn f = real() ? (fn)GetProcAddress(real(), "DirectInput8Create") : 0;
    return f ? f(i, v, riid, out, outer) : E_FAIL;
}
HRESULT WINAPI My_DllCanUnloadNow(void) { return S_FALSE; }
HRESULT WINAPI My_DllGetClassObject(const void *c, const void *r, void **o) {
    typedef HRESULT (WINAPI *fn)(const void *, const void *, void **);
    fn f = real() ? (fn)GetProcAddress(real(), "DllGetClassObject") : 0;
    return f ? f(c, r, o) : E_FAIL;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) {
    if (why == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        DWORD n = GetModuleFileNameA(h, g_dir, MAX_PATH);
        while (n && g_dir[n - 1] != '\\') n--;
        lstrcpynA(g_file, g_dir + n, sizeof g_file); g_dir[n] = 0;
    }
    return TRUE;
}
