// First person for Red Faction Guerrilla Re-Mars-tered (single-player only).
// The game's own camera keeps doing its work (mouse look, aiming, zoom). After each of its updates the viewpoint is
// moved from behind the character to the character's eyes, and put back before the next update, so the game's own
// calculations never notice. The head is folded away while drawing. Nothing on disk is changed.
//
// The file has two roles. As first_person.dll it is the mod. When no other mod provides dinput8.dll, a copy with that
// name passes the game's input calls on to Windows and loads first_person.dll (and impact_sounds.dll, if it is there).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <math.h>
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
typedef struct { float x, y, z; } v3;

// ---- addresses, for the image base 0x400000 ----
#define A_CAMERA_FRAME   0x006DFFA0u  // one camera update
#define A_CALL_CAMERA1   0x007EDE4Eu  // the two places in the main loop that call it
#define A_CALL_CAMERA2   0x007EE0F9u
#define A_TO_RENDERER    0x006D0900u  // hands the camera to the renderer
#define A_CALL_TO_REND   0x007EE43Au
#define A_GET_SKIN       0x00C925D0u  // matrix43* get_skin_matrices(anim_handle), used by the renderer
#define A_GET_EYE        0x00AB2260u  // void human_get_eye(human*, vector* pos, matrix* orient or 0)
#define A_RAISE_WEAPON   0x00A2EAE0u  // void human_raise_weapon(human*, bool on, int ms): the stance after a shot
#define A_SET_ALPHA      0x00A7E1D0u  // void __thiscall human::set_alpha(float), with everything carried
#define A_CAM_MODE       0x01DE4B50u
#define A_CAM_POS        0x01DE4B7Cu
#define A_CAM_LAST_POS   0x01DE4B94u
#define A_CAM_FORWARD    0x01DE4BB8u
#define A_CAM_FOV        0x01DE4C0Cu  // degrees
#define A_CAM_TARGET     0x01DE4C18u
#define A_PHOTO_CAMERA   0x01DE48DBu
#define A_FRAME_TIME     0x01519560u
#define A_PLAYER         0x03023874u
#define A_IS_MULTIPLAYER 0x02FEB588u
#define A_ANIM_ARRAY     0x039ACBD0u  // animation instances, 356 of 0x410 bytes
#define ANIM_COUNT 356
#define ANIM_SIZE  0x410
#define MAX_BONES  64
#define B_HEAD     0x01A64824u        // name fingerprints of two bones
#define B_NECK     0x01BE48ABu
static u32 g_delta;
#define ADDR(a) ((u32)(a) + g_delta)
#define P32(p, o) (*(u32 *)((u8 *)(p) + (o)))
#define F32(p, o) (*(float *)((u8 *)(p) + (o)))
#define U8(p, o)  (*(u8 *)((u8 *)(p) + (o)))

static char g_dir[MAX_PATH], g_file[MAX_PATH];
static FILE *g_log; static int g_log_lines;
static void logf_(const char *f, ...) {
    if (!g_log || g_log_lines > 1000) return;
    g_log_lines++;
    va_list a; va_start(a, f); vfprintf(g_log, f, a); va_end(a);
    fputc('\n', g_log); fflush(g_log);
}

// ---- settings ----
static int cfg_enabled = 1, cfg_key = VK_XBUTTON1, cfg_start = 0, cfg_wider = 20, cfg_forward = 10, cfg_up = 0, cfg_bob = 30, cfg_raise = 1, cfg_body = 1;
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

// ---- when first person can be shown ----
static const char *blocked(u8 *p) {
    if (U8(ADDR(A_IS_MULTIPLAYER), 0)) return "multiplayer";
    if (!p || (u32)p < 0x10000) return "no character";
    if (P32(ADDR(A_CAM_MODE), 0) != 10 || U8(ADDR(A_PHOTO_CAMERA), 0)) return "another camera is in use";
    if (P32(p, 0xAC4) != 0xFFFFFFFFu) return "in a vehicle";
    if (P32(ADDR(A_CAM_TARGET), 0) != P32(p, 0x6C)) return "the camera follows something else";
    switch (P32(p, 0x2F4)) { case 0: case 1: case 2: case 6: case 12: case 13: case 15: break; case 4: return "dead"; case 5: return "on a ladder"; default: return "vehicle, turret or satellite"; }
    u32 r = P32(p, 0x33C); if (r == 1 || r == 2 || r == 5 || r == 6) return "knocked down";
    if (!P32(p, 0x32C)) return "no character";
    return 0;
}

// ---- the camera ----
static volatile LONG g_hide_body, g_hide_head;          // animation handles + 1 whose head is folded away
static int g_on, g_shown;                               // switched on / really on the screen
static v3 g_offset, g_flat, g_eye, g_eye_before, g_saved; static float g_saved_fov, g_put_fov; static u32 g_player;
static v3 vget(const void *p) { v3 v; memcpy(&v, p, 12); return v; }
static void vput(void *p, v3 v) { memcpy(p, &v, 12); }
static int sane(float f) { return f == f && f > -50000 && f < 50000; }

static int find_eye(u8 *p, int first) {                 // eye position relative to the character, steadied
    v3 pos = vget(p + 4), e = pos; const float *m = (const float *)(p + 0x10), *f = (const float *)ADDR(A_CAM_FORWARD);
    ((void (__cdecl *)(u8 *, v3 *, float *))ADDR(A_GET_EYE))(p, &e, 0);
    v3 d = { e.x - pos.x, e.y - pos.y, e.z - pos.z };
    if (!sane(d.x) || !sane(d.y) || !sane(d.z) || d.x * d.x + d.z * d.z > 2.25f || d.y < 0.2f || d.y > 2.8f) return 0;
    v3 l = { d.x * m[0] + d.y * m[1] + d.z * m[2], d.x * m[3] + d.y * m[4] + d.z * m[5], d.x * m[6] + d.y * m[7] + d.z * m[8] };
    static v3 good; static int stale;                   // the pose is not always ready: then the game only guesses a height
    int ready = (P32(p, 0xB8) & 0x2000000) != 0;
    if (ready || first || ++stale > 30) { good = l; if (ready || first) stale = 0; } else l = good;
    float dt = F32(ADDR(A_FRAME_TIME), 0), k = dt > 0 && dt < 1 ? 1 - expf(-dt / 0.12f) : 1;
    if (first) g_flat = l;
    else { g_flat.x += (l.x - g_flat.x) * k; g_flat.y += (l.y - g_flat.y) * k; g_flat.z += (l.z - g_flat.z) * k; }
    float b = (float)cfg_bob * 0.01f; v3 u = { g_flat.x + (l.x - g_flat.x) * b, g_flat.y + (l.y - g_flat.y) * b, g_flat.z + (l.z - g_flat.z) * b };
    float n = sqrtf(f[0] * f[0] + f[2] * f[2]), w = n > 0.01f ? (float)cfg_forward * 0.01f / n : 0;
    g_offset.x = u.x * m[0] + u.y * m[3] + u.z * m[6] + f[0] * w;
    g_offset.y = u.x * m[1] + u.y * m[4] + u.z * m[7] + (float)cfg_up * 0.01f;
    g_offset.z = u.x * m[2] + u.y * m[5] + u.z * m[8] + f[2] * w;
    static int told; if (first && told < 20) { told++; logf_("eyes %.2f m above the ground, %.2f m from the middle%s", d.y, sqrtf(d.x * d.x + d.z * d.z), ready ? "" : " (estimated)"); }
    return 1;
}
static void put_eye(u8 *p) {
    v3 pos = vget(p + 4); g_eye.x = pos.x + g_offset.x; g_eye.y = pos.y + g_offset.y; g_eye.z = pos.z + g_offset.z;
    vput((void *)ADDR(A_CAM_POS), g_eye);
}
static void set_alpha(u8 *p, float a) { ((void (__thiscall *)(u8 *, float))ADDR(A_SET_ALPHA))(p, a); }

static void __cdecl before_camera(void) {               // the game gets its own values back
    u8 *p = (u8 *)P32(ADDR(A_PLAYER), 0);
    if (!g_shown) return;
    if (!memcmp((void *)ADDR(A_CAM_POS), &g_eye, 12)) vput((void *)ADDR(A_CAM_POS), g_saved);
    if (F32(ADDR(A_CAM_FOV), 0) == g_put_fov) F32(ADDR(A_CAM_FOV), 0) = g_saved_fov;
    if (cfg_raise && !blocked(p) && P32(p, 0x2F4) == 0) ((void (__cdecl *)(u8 *, int, int))ADDR(A_RAISE_WEAPON))(p, 1, 0);
}
static void __cdecl after_camera(void) {
    static int was_down; static const char *told = "";
    u8 *p = (u8 *)P32(ADDR(A_PLAYER), 0); const char *why = blocked(p);
    int down = (GetAsyncKeyState(cfg_key) & 0x8000) != 0;
    if (!cfg_enabled) g_on = 0;
    if (cfg_enabled && down && !was_down && game_in_front() && !U8(ADDR(A_IS_MULTIPLAYER), 0)) { g_on = !g_on; told = ""; logf_("first person %s%s%s", g_on ? "on" : "off", g_on && why ? ", waiting: " : "", g_on && why ? why : ""); if (g_on && why) told = why; }
    was_down = down;
    int first = !g_shown || g_player != (u32)p, show = g_on && !why && find_eye(p, first);
    if (g_on && why != told && (why || told[0])) { logf_(why ? "third person for now: %s" : "first person again", why); told = why ? why : ""; }
    if (!show) {
        if (g_shown) { g_shown = 0; InterlockedExchange(&g_hide_body, 0); InterlockedExchange(&g_hide_head, 0); if (!cfg_body && (u32)p == g_player && U8(ADDR(A_IS_MULTIPLAYER), 0) == 0) set_alpha(p, 1); }
        return;
    }
    g_saved = vget((void *)ADDR(A_CAM_POS)); g_saved_fov = F32(ADDR(A_CAM_FOV), 0);
    g_eye_before = g_eye; put_eye(p);
    vput((void *)ADDR(A_CAM_LAST_POS), first ? g_eye : g_eye_before);       // the camera did not jump two metres in one frame
    if (cfg_wider && P32(p, 0xD58) != 3 && g_saved_fov > 1 && g_saved_fov < 120) {      // not through a scope
        float t = tanf(g_saved_fov * 0.00872664626f) * (1 + (float)cfg_wider * 0.01f); F32(ADDR(A_CAM_FOV), 0) = atanf(t) * 114.591559f;
    }
    g_put_fov = F32(ADDR(A_CAM_FOV), 0);
    if (!(P32(p, 0xB8) & 0x70)) set_alpha(p, cfg_body ? 1.0f : 0.0f);       // the game fades the character out when its own camera is close
    u32 body = P32(P32(p, 0x32C), 0), head = P32(p, 0xA8);
    InterlockedExchange(&g_hide_body, (int)body >= 0 ? (LONG)body + 1 : 0);
    InterlockedExchange(&g_hide_head, U8(p, 0xB0) == 1 && (int)head >= 0 && head != body ? (LONG)head + 1 : 0);
    g_player = (u32)p; g_shown = 1;
}
static void __cdecl before_renderer(void) {             // the character may have moved since the camera update
    u8 *p = (u8 *)P32(ADDR(A_PLAYER), 0);
    if (g_shown && (u32)p == g_player && !blocked(p) && !memcmp((void *)ADDR(A_CAM_POS), &g_eye, 12)) put_eye(p);
}

// ---- the head ----
static u32 g_skin_before;                               // another mod's version of the function, if there is one
static float g_copy[2][MAX_BONES][12];
static u8 *__cdecl hk_get_skin(u32 handle) {
    if ((int)handle < 0) return 0;
    u8 *in = (u8 *)ADDR(A_ANIM_ARRAY) + (handle % ANIM_COUNT) * ANIM_SIZE;
    u8 *skin = g_skin_before ? ((u8 *(__cdecl *)(u32))g_skin_before)(handle) : (u8 *)P32(in, 0);
    int whole = (LONG)handle + 1 == g_hide_head;
    if (!skin || (!whole && (LONG)handle + 1 != g_hide_body)) return skin;
    u8 *pose = (u8 *)P32(in, 4), *rig = (u8 *)P32(in, 0x18), *used = (u8 *)P32(in, 0x124);
    if (!pose || !rig || !used) return skin;
    int n = (int)P32(used, 4), rn = (int)P32(rig, 0x24); const u32 *crc = (const u32 *)P32(rig, 0x34); const u8 *bones = (const u8 *)P32(rig, 0x38);
    if (n <= 0 || n > MAX_BONES || rn <= 0 || rn > MAX_BONES || !crc || !bones) return skin;
    int head = -1, neck = -1; for (int i = 0; i < rn; i++) { if (crc[i] == B_HEAD) head = i; if (crc[i] == B_NECK) neck = i; }
    if (head < 0) return skin;
    if (neck < 0) neck = head;
    int j = -1; for (int i = 0; i < n; i++) { int r = (signed char)used[0xC + i]; if (r == neck || (j < 0 && r == head)) j = i; }
    if (j < 0) { if (!whole) return skin; j = 0; }
    float (*out)[12] = g_copy[whole]; memcpy(out, skin, (u32)n * 48);
    const float *J = (const float *)(pose + j * 48 + 36);
    for (int i = 0; i < n; i++) {
        int r = (signed char)used[0xC + i], q = r, hit = whole; if (r < 0 || r >= rn) continue;
        for (int k = 0; !hit && q >= 0 && q < rn && k < MAX_BONES; k++) { if (q == head) hit = 1; q = (int)P32(bones + q * 36, 0x1C); }
        if (!hit) continue;
        const float *R = (const float *)(pose + i * 48), *inv = (const float *)(bones + r * 36 + 4);
        for (int k = 0; k < 9; k++) out[i][k] = R[k] * 0.0005f;             // not exactly zero, so surface normals stay valid
        for (int k = 0; k < 3; k++) out[i][9 + k] = J[k] + inv[0] * out[i][k] + inv[1] * out[i][3 + k] + inv[2] * out[i][6 + k];
    }
    return (u8 *)out;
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
static u32 make_skin_stub(void) {                       // hk_get_skin(handle) without disturbing xmm registers
    u32 e = (u32)g_pool + g_pool_at;
    static const u8 arg[] = { 0xFF, 0xB4, 0x24, 0x84, 0, 0, 0 }, drop[] = { 0x83, 0xC4, 0x04 }, ret[] = { 0xC3 };
    sse(0); emit(arg, 7); emit_rel(0xE8, (u32)hk_get_skin); emit(drop, 3); sse(1); emit(ret, 1);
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
    static const u8 SKIN[] = { 0x8B,0x4C,0x24,0x04,0x85,0xC9,0x78,0x29 }, EYE[] = { 0x83,0xEC,0x3C,0x53,0x55,0xB8,1,0,0,0 }, RAISE[] = { 0x56,0x8B,0x74,0x24,0x08,0x85,0xF6,0x74 }, ALPHA[] = { 0x56,0x57,0x8B,0xF9,0x85,0xFF,0x74 };
    u8 *s = (u8 *)ADDR(A_GET_SKIN);
    int ok = calls(A_CALL_CAMERA1, A_CAMERA_FRAME) && calls(A_CALL_CAMERA2, A_CAMERA_FRAME) && calls(A_CALL_TO_REND, A_TO_RENDERER) &&
             starts(A_GET_EYE, EYE, sizeof EYE) && starts(A_RAISE_WEAPON, RAISE, sizeof RAISE) && starts(A_SET_ALPHA, ALPHA, sizeof ALPHA);
    if (ok && readable(s, 16) && s[0] == 0xE9) g_skin_before = (u32)s + 5 + P32(s, 1);      // the Dismemberment mod was here first: work on top of it
    else if (!ok || !starts(A_GET_SKIN, SKIN, sizeof SKIN)) { logf_("this version of the game is not the one this mod was made for - mod disabled, game unchanged"); return done; }
    g_pool = VirtualAlloc(0, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!g_pool) return done;
    u32 cam = make_around(before_camera, ADDR(A_CAMERA_FRAME), after_camera), ren = make_around(before_renderer, ADDR(A_TO_RENDERER), 0), skin = make_skin_stub();
    redirect(A_GET_SKIN, 0xE9, skin); redirect(A_CALL_CAMERA1, 0xE8, cam); redirect(A_CALL_CAMERA2, 0xE8, cam); redirect(A_CALL_TO_REND, 0xE8, ren);
    return done = 1;
}
static int number(const char *f, const char *key, int normal, int low, int high) {
    char t[32], n[16]; _snprintf(n, sizeof n, "%d", normal); GetPrivateProfileStringA("FirstPerson", key, n, t, sizeof t, f);
    char *e; int v = (int)strtol(t, &e, 10); if (e == t) v = normal;
    return v < low ? low : v > high ? high : v;
}
static int settings(char *f, char *t) {                  // f, t: room for a path and a word. Also while the game runs, when Mod Options changed something
    _snprintf(f, MAX_PATH + 32, "%sfirst_person.ini", g_dir); f[MAX_PATH + 31] = 0;
    cfg_enabled = number(f, "Enabled", 1, 0, 1);
    GetPrivateProfileStringA("FirstPerson", "Key", "Mouse4", t, 40, f); int key = key_code(t); if (key) cfg_key = key;
    cfg_start = number(f, "StartOn", 0, 0, 1); cfg_wider = number(f, "WiderView", 20, 0, 100); cfg_forward = number(f, "Forward", 10, -30, 50); cfg_up = number(f, "Up", 0, -50, 50);
    cfg_bob = number(f, "HeadBob", 30, 0, 100); cfg_raise = number(f, "RaiseWeapon", 1, 0, 1); cfg_body = number(f, "ShowBody", 1, 0, 1);
    return key;
}
__declspec(dllexport) void __cdecl FirstPersonReload(void) { char f[MAX_PATH + 32], t[40]; settings(f, t); logf_("settings read again: enabled=%d, key %s", cfg_enabled, t); }
__declspec(dllexport) void __cdecl FirstPersonStart(void) {
    static LONG once; if (InterlockedExchange(&once, 1)) return;
    char f[MAX_PATH + 32], t[40]; int key = settings(f, t);
    if (number(f, "Log", 1, 0, 1)) { _snprintf(f, sizeof f, "%sfirst_person.log", g_dir); f[sizeof f - 1] = 0; g_log = fopen(f, "w"); }
    logf_("First person 1.1, enabled=%d, key %s%s", cfg_enabled, key ? t : "Mouse4", key ? "" : " (the key in the .ini was not recognised)");
    g_on = cfg_enabled && cfg_start;
    if (InstallHooks((u32)GetModuleHandleA(0)) == 1) logf_("ready%s", g_skin_before ? ", together with the Dismemberment mod" : "");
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
    if (!InterlockedExchange(&once, 1) && !lstrcmpiA(g_file, "dinput8.dll")) { load("impact_sounds.dll", "ImpactStart"); load("first_person.dll", "FirstPersonStart"); load("mod_options.dll", "ModOptionsStart"); }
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
