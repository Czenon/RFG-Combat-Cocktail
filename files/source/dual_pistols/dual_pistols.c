// Dual pistols for Red Faction Guerrilla Re-Mars-tered (single-player only).
// Adds a new weapon to the game's own tables while they are in memory: a copy of the EDF pistol with twice the ammunition
// and a second pistol in the left hand. That one is made with the same functions of the game as the right one and kept where the
// game keeps what the other hand holds, so the game hides and removes it. This file also poses the arms and makes both fire with every shot.
// Nothing on disk is changed.
//
// The file has two roles. As dual_pistols.dll it is the mod. When no other mod provides dinput8.dll, a copy with that name
// passes the game's input calls on to Windows and loads the separate mods that are there.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <math.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef struct { float x, y, z; } v3;
typedef struct { float m[9]; v3 t; } Mat;             // rows: right, up, forward; then the position. A point p becomes p*m + t

// ---- addresses, for the image base 0x400000 ----
#define A_POSES_JMP      0x00A07B70u  // waits until all skeletons of this frame are done; only a jump to the next one
#define A_POSES          0x00C89350u
#define A_CALL_TABLE_END 0x00BDFB91u  // last step of loading a weapon table
#define A_TABLE_END      0x00BDA2B0u
#define A_CALL_LOCKER    0x0087CD95u  // the weapon locker opens: adds what the player carries to its list
#define A_LOCKER         0x0087CBC0u
#define A_CALL_LIST_SAVE 0x008C782Au  // the locker's list goes into a save file
#define A_LIST_SAVE      0x0085B440u
#define A_LIST_KNOWN     0x0085B3B0u  // bool (weapon, owned): marks a weapon that is in the list
#define A_LIST_ADD       0x00877200u  // (weapon, owned)
#define A_LIST           0x01661ED0u  // the list: entries {weapon number, owned} at +4, how many at +0xC
#define A_FIRE           0x00BEB270u  // weapon::fire(aim), once per shot; ecx = weapon
#define A_SHOT_LINE      0x00BEAAF0u  // (&start, &direction, &muzzle), ecx = weapon: where a shot goes
#define A_FREE_AMMO      0x00BDBC10u  // ecx = weapon: shots cost nothing
#define A_TEXT_FIND      0x008BD690u  // bool (text number, wchar **), ecx = the texts
#define A_TEXT_HASH      0x00889540u  // text number from its name
#define A_NAME_HASH      0x0056B9A0u  // number (name, 0)
#define A_WEAPONS        0x03882C9Cu  // -> weapons, 0x230 bytes each; loaded with room for 16 more
#define A_WEAPON_COUNT   0x03882C94u
#define A_INVENTORY      0x0306E550u  // inventory items, 0x28 bytes each, 64 at most
#define A_INVENTORY_N    0x0302F0E4u
#define A_OBJECTS        0x02F98490u
#define A_OBJ_FIND       0x0093C050u  // object *(handle), ecx = objects; 0 when it no longer exists
#define A_GIVE           0x00AB5210u  // carried *(human, item, count, ammo, slot, 1, 0, 1)
#define A_TAKE           0x00AC7A90u  // (human, carried, 0, 0)
#define A_SELECT         0x00ABF800u  // (human, carried)
#define A_NEW_INFO       0x006FB890u  // describes a new weapon: (info, item, position, orientation, &flags, layer, 1.0), ecx = 64 bytes of room
#define A_NEW_OBJECT     0x0093E6B0u  // object *(kind, description, 0, -1), ecx = objects
#define A_NEW_DONE       0x00921950u  // ecx = description
#define A_WEAPON_KIND    0x03882CFCu
#define A_WEAPON_LAYER   0x0165FE30u
#define A_ATTACH         0x00AA2C40u  // (object, point on the human, point on the object, 0, 1), ecx = human
#define A_OWN            0x00A916D0u  // (owner's handle, 1), ecx = object: it belongs to somebody, so nobody picks it up
#define A_VIEW_AHEAD     0x01DE4BB8u  // where the player's view points, in the world
#define A_CAM_MODE       0x01DE4B50u
#define A_FRAME_TIME     0x01519560u
#define A_PLAYER         0x03023874u
#define A_IS_MULTIPLAYER 0x02FEB588u
#define A_ANIM_ARRAY     0x039ACBD0u
#define ANIM_COUNT 356
#define ANIM_SIZE  0x410
#define MAX_BONES  64
#define PISTOL     5                                    // the EDF pistol's number
#define DUAL       151                                  // a number no weapon in the game or its add-on uses. The Dismemberment mod knows it too (casings)
static u32 g_delta;
#define ADDR(a) ((u32)(a) + g_delta)
#define P32(p, o) (*(u32 *)((u8 *)(p) + (o)))
#define P16(p, o) (*(u16 *)((u8 *)(p) + (o)))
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
static int cfg_key = VK_F7, cfg_mag = 32, cfg_reserve = 128, cfg_apart = 17, cfg_offset = 8;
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


// ---- the weapon ----
static char NAME[] = "dual_pistols", LABEL[] = "WEAP_DUAL_PISTOLS";
static wchar_t g_label[40] = L"Dual Pistols";
static u8 *g_info, *g_item;                             // the weapon and its inventory item
static int g_failed;
static u8 *find_weapon(int number, const char *name) {
    u8 *w = (u8 *)P32(ADDR(A_WEAPONS), 0); int n = (int)P32(ADDR(A_WEAPON_COUNT), 0); if (!w || n <= 0 || n > 250) return 0;
    for (int i = 0; i < n; i++, w += 0x230) if (name ? (const char *)P32(w, 0) == name : (int)P32(w, 8) == number) return w;
    return 0;
}
static int readable(const void *p, u32 n);
static u32 name_hash(const char *s) { return ((u32 (__cdecl *)(const char *, u32))ADDR(A_NAME_HASH))(s, 0); }
static void give_up(const char *why) { g_failed = 1; g_info = g_item = 0; logf_("the weapon was not added: %s", why); }
static void ensure_weapon(void) {                       // puts the weapon in, whenever the tables were loaded anew
    g_info = g_item = 0;
    if (g_failed || U8(ADDR(A_IS_MULTIPLAYER), 0)) return;
    u8 *mine = find_weapon(0, NAME), *old = find_weapon(PISTOL, 0);
    if (mine && P32(mine, 0x18)) { g_info = mine; g_item = (u8 *)P32(mine, 0x18); return; }
    if (!old) return;                                    // the tables are not there yet
    u8 *oi = (u8 *)P32(old, 0x18), *o3 = (u8 *)P32(old, 0x14); int n = (int)P32(ADDR(A_WEAPON_COUNT), 0), k = (int)P32(ADDR(A_INVENTORY_N), 0);
    if (!readable(oi, 0x28) || !readable(o3, 0xF0) || !readable((void *)P32(old, 0), 11) || strcmp((const char *)P32(old, 0), "edf_pistol")) { give_up("the pistol is not as expected"); return; }
    if (find_weapon(DUAL, 0) || n > 200 || k < 1 || k >= 64) { give_up("no free place in the game's tables"); return; }
    if (name_hash("edf_pistol") != P32(old, 4) || name_hash("edf_pistol") != P32(oi, 4)) { give_up("unknown kind of name number"); return; }
    u8 *base = (u8 *)P32(ADDR(A_WEAPONS), 0), *w = base + n * 0x230, *item = (u8 *)ADDR(A_INVENTORY) + k * 0x28;
    if (!readable(w, 0x230)) { give_up("no room behind the weapons"); return; }
    memcpy(item, oi, 0x28); P32(item, 0) = (u32)NAME; P32(item, 4) = name_hash(NAME); P32(item, 8) = (u32)LABEL; P32(item, 0x1C) = (u32)w; U8(item, 0x20) = (u8)k;
    memcpy(w, old, 0x230); P32(w, 0) = (u32)NAME; P32(w, 4) = name_hash(NAME); P32(w, 8) = DUAL; P32(w, 0x18) = (u32)item;
    P16(w, 0x10C) = (u16)cfg_mag; P16(w, 0x110) = P16(w, 0x112) = (u16)cfg_reserve; P16(w, 0x114) = (u16)(P16(old, 0x114) * 2);     // magazine, most ammunition, ammunition per box
    P32(ADDR(A_INVENTORY_N), 0) = (u32)k + 1; P32(ADDR(A_WEAPON_COUNT), 0) = (u32)n + 1;
    g_info = w; g_item = item;
    static int told; if (told < 10) { told++; logf_("weapon added: number %d, place %d, item %d, magazine %d (the pistol has %d), reserve %d (%d)", DUAL, n, k, cfg_mag, P16(old, 0x10C), cfg_reserve, P16(old, 0x110)); }
}
static void __cdecl after_table(void) { ensure_weapon(); }
static void __cdecl after_locker(void) {
    ensure_weapon(); if (!g_info) return;
    if (!((u8 (__cdecl *)(u8 *, int))ADDR(A_LIST_KNOWN))(g_info, 1)) ((void (__cdecl *)(u8 *, int))ADDR(A_LIST_ADD))(g_info, 1);
    static int told; if (told < 3) { told++; logf_("in the weapon locker"); }
}
static void __cdecl save_list(void *stream) {            // the weapon stays out of the locker's saved list, so saves also work without the mod
    u32 *e = (u32 *)P32(ADDR(A_LIST), 4); int *n = (int *)(ADDR(A_LIST) + 0xC);
    if (e && *n > 0 && *n < 256) for (int i = 0; i < *n; i++) if (e[i * 2] == DUAL) { memmove(e + i * 2, e + i * 2 + 2, (u32)(*n - 1 - i) * 8); --*n; i--; }
    ((void (__cdecl *)(void *))ADDR(A_LIST_SAVE))(stream);
}
static u32 g_text[2];
static u8 __attribute__((thiscall)) my_text(void *self, u32 number, const wchar_t **out);
static u8 *g_text_old;                                   // the start of the game's function and a jump into the rest of it
static u8 __attribute__((thiscall)) my_text(void *self, u32 number, const wchar_t **out) {
    if (number && (number == g_text[0] || number == g_text[1])) { *out = g_label; return 1; }
    return ((u8 (__attribute__((thiscall)) *)(void *, u32, const wchar_t **))g_text_old)(self, number, out);
}

// ---- who holds what ----
static u8 *object(u32 handle) { return handle == 0xFFFFFFFFu ? 0 : ((u8 *(__attribute__((thiscall)) *)(void *, u32))ADDR(A_OBJ_FIND))((void *)ADDR(A_OBJECTS), handle); }
static u8 *carried_weapon(u8 *c) { u8 *w = c ? object(P32(c, 0x18)) : 0; return w && U8(w, 0x7E) == 1 && U8(w, 0x7F) == 7 ? w : 0; }
static u8 *in_hand(u8 *p) { u8 *c = (u8 *)P32(p, 0xC90); return g_item && c && (u8 *)P32(c, 8) == g_item ? carried_weapon(c) : 0; }
static u8 *left_gun(u8 *p) { u8 *o = object(P32(p, 0xA44)); return o && U8(o, 0x7E) == 1 && U8(o, 0x7F) == 7 && (u8 *)P32(o, 0x148) == g_info ? o : 0; }
static void make_left_gun(u8 *p) {                       // step by step what the game does for the right one
    static int tries, told; static u32 last; u32 now = GetTickCount();
    if (tries && now - last < 500) return;
    last = now; if (++tries > 40) return;
    int point = (int)P32(p, 0xA54); if (point < 0 || !P32(g_info, 0x14)) { if (told < 3) { told++; logf_("no place for a gun in the left hand (%d)", point); } return; }
    if (P32(p, 0xA44) != 0xFFFFFFFFu && object(P32(p, 0xA44))) { if (told < 3) { told++; logf_("the left hand is in use"); } return; }
    u32 room[24], flags = 0x6006; memset(room, 0, sizeof room);
    ((void *(__attribute__((thiscall)) *)(void *, u8 *, u32, u8 *, u8 *, u32 *, u32, float))ADDR(A_NEW_INFO))(room, g_info, P32(g_info, 0x14), p + 4, p + 0x10, &flags, P32(ADDR(A_WEAPON_LAYER), 0), 1.0f);
    u8 *o = ((u8 *(__attribute__((thiscall)) *)(void *, u32, void *, int, int))ADDR(A_NEW_OBJECT))((void *)ADDR(A_OBJECTS), P32(ADDR(A_WEAPON_KIND), 0), room, 0, -1);
    if (o) {
        ((int (__attribute__((thiscall)) *)(u8 *, u8 *, int, int, int, int))ADDR(A_ATTACH))(p, o, point, (int)P32(o, 0x244), 0, 1);
        ((void (__attribute__((thiscall)) *)(u8 *, u32, int))ADDR(A_OWN))(o, P32(p, 0x6C), 1);     // without an owner the player would pick it up as ammunition
        ((void (__attribute__((thiscall)) *)(u8 *, u8 *, int))P32(P32(o, 0), 0x88))(o, p, 1);
        U8(o, 0x56) |= 0x20; P32(p, 0xA44) = P32(o, 0x6C); tries = 1;
    }
    ((void (__attribute__((thiscall)) *)(void *))ADDR(A_NEW_DONE))(room);
    if (told < 6) { told++; logf_("left pistol: %s, point %d (right hand %d), kind %d/%d, model %d", o ? "made" : "the game refused", point, (int)P32(p, 0xA50), o ? U8(o, 0x7E) : -1, o ? U8(o, 0x7F) : -1, o ? P32(o, 0xBC) != 0 : 0); }
}
static u8 *carried(u8 *p, const u8 *item, int slot) {
    u8 *first = (u8 *)P32(p, 0xA2C), *c = first;
    for (int i = 0; c && i < 32; i++) { if (item ? (u8 *)P32(c, 8) == item : (int)P32(c, 0x10) == slot) return c; c = (u8 *)P32(c, 0); if (c == first) break; }
    return 0;
}

// ---- firing: both pistols at once ----
static float g_weight;                                  // how far the arms are in the two-gun pose
static u32 g_shot_at;                                   // when the last shot was
static float chance(void) { static u32 x; if (!x) x = GetTickCount() | 1; x = x * 1664525u + 1013904223u; return (float)(x >> 8) / 16777216.0f; }
static v3 left_aim(u8 *w, const v3 *aim) {               // where the left pistol shoots: at the same point, a little to the left, with the spread of the right one
    v3 from, d, muzzle; ((void (__attribute__((thiscall)) *)(u8 *, v3 *, v3 *, v3 *))ADDR(A_SHOT_LINE))(w, &from, &d, &muzzle);
    float a = aim->x * aim->x + aim->y * aim->y + aim->z * aim->z; if (a > 0.9f && a < 1.1f) d = *aim;
    float flat = sqrtf(d.x * d.x + d.z * d.z); if (!(flat > 0.01f && flat < 1.1f)) return d;
    v3 side = { d.z / flat, 0, -d.x / flat }, up = { d.y * side.z, d.z * side.x - d.x * side.z, -d.y * side.x };
    float spread = *(float *)(w + 0x214); if (!(spread > 0 && spread < 0.07f)) spread = spread > 0 ? 0.07f : 0;
    float round = chance() * 6.2831853f, r = chance() * spread, x = cosf(round) * r - (float)cfg_offset * 0.001f, y = sinf(round) * r;     // the setting: centimetres at ten metres
    d.x += side.x * x + up.x * y; d.y += up.y * y; d.z += side.z * x + up.z * y;
    float l = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z); d.x /= l; d.y /= l; d.z /= l; return d;
}
static void __attribute__((thiscall)) my_fire(u8 *w, v3 aim) {
    typedef void (__attribute__((thiscall)) *fire_t)(u8 *, v3); fire_t fire = (fire_t)ADDR(A_FIRE);
    u8 *p = (u8 *)P32(ADDR(A_PLAYER), 0), *l = 0;
    if (!g_info || (u8 *)P32(w, 0x148) != g_info || !p || P32(w, 0x13C) != P32(p, 0x6C)) { fire(w, aim); return; }
    g_shot_at = GetTickCount() | 1;
    int free_ammo = ((u8 (__attribute__((thiscall)) *)(u8 *))ADDR(A_FREE_AMMO))(w), have = (int)P32(w, 0x20C);
    if (P32(p, 0xAC4) == 0xFFFFFFFFu && (free_ammo || have >= 2)) l = left_gun(p);       // the last round of an odd number comes from the right one
    if (l == w) l = 0;
    static int told; if (told < 6) { told++; logf_("shot %d: %s, %d in the magazine", told, l ? "both pistols" : "the right pistol only", have); }
    if (l) {                                             // the left pistol is a complete weapon: it makes its own flash, shell, tracer and hit. Its round comes out of the common magazine
        v3 to = left_aim(w, &aim);
        if (!free_ammo) P32(w, 0x20C) = (u32)(have - 1);
        P32(l, 0x20C) = (u32)cfg_mag; P32(l, 0x210) = 1;
        fire(l, to);
    }
    fire(w, aim);
}

// ---- the arms ----
static float smooth(float t) { return t <= 0 ? 0 : t >= 1 ? 1 : t * t * (3 - 2 * t); }
static v3 vget(const void *p) { v3 v; memcpy(&v, p, 12); return v; }
static int sane(const float *f, int n) { for (int i = 0; i < n; i++) if (!(f[i] > -1000 && f[i] < 1000)) return 0; return 1; }
static v3 xf(v3 p, const float *m) { v3 r = { p.x * m[0] + p.y * m[3] + p.z * m[6], p.x * m[1] + p.y * m[4] + p.z * m[7], p.x * m[2] + p.y * m[5] + p.z * m[8] }; return r; }
static void mul(float *o, const float *a, const float *b) { float t[9]; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) t[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j]; memcpy(o, t, 36); }
static void transpose(float *o, const float *a) { float t[9]; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) t[i * 3 + j] = a[j * 3 + i]; memcpy(o, t, 36); }
static void turn(float *m, v3 a, float w) {             // turns points by w radians around the unit axis a (right-handed: x to y around z)
    float c = cosf(w), s = sinf(w), k = 1 - c;
    m[0] = c + a.x * a.x * k;       m[1] = a.x * a.y * k + a.z * s; m[2] = a.x * a.z * k - a.y * s;
    m[3] = a.x * a.y * k - a.z * s; m[4] = c + a.y * a.y * k;       m[5] = a.y * a.z * k + a.x * s;
    m[6] = a.x * a.z * k + a.y * s; m[7] = a.y * a.z * k - a.x * s; m[8] = c + a.z * a.z * k;
}
static void straighten(float *m) {                      // make a blend of two rotations a rotation again
    v3 f = { m[6], m[7], m[8] }, u = { m[3], m[4], m[5] }; float l = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z); if (l < 1e-4f) return;
    f.x /= l; f.y /= l; f.z /= l; l = u.x * f.x + u.y * f.y + u.z * f.z; u.x -= l * f.x; u.y -= l * f.y; u.z -= l * f.z; l = sqrtf(u.x * u.x + u.y * u.y + u.z * u.z); if (l < 1e-4f) return;
    u.x /= l; u.y /= l; u.z /= l; m[0] = u.y * f.z - u.z * f.y; m[1] = u.z * f.x - u.x * f.z; m[2] = u.x * f.y - u.y * f.x; m[3] = u.x; m[4] = u.y; m[5] = u.z; m[6] = f.x; m[7] = f.y; m[8] = f.z;
}
typedef struct { Mat *skin, *pose; const u32 *crc; const u8 *bones; const u8 *used; int n, rn; } Anim;
static int anim_get(u32 h, Anim *a) {
    if ((int)h < 0) return 0;
    u8 *in = (u8 *)ADDR(A_ANIM_ARRAY) + (h % ANIM_COUNT) * ANIM_SIZE, *rig = (u8 *)P32(in, 0x18);
    a->skin = (Mat *)P32(in, 0); a->pose = (Mat *)P32(in, 4); a->used = (u8 *)P32(in, 0x124); if (!a->skin || !a->pose || !a->used || !rig) return 0;
    a->n = (int)P32(a->used, 4); a->rn = (int)P32(rig, 0x24); a->crc = (const u32 *)P32(rig, 0x34); a->bones = (const u8 *)P32(rig, 0x38);
    return a->n > 0 && a->n <= MAX_BONES && a->rn > 0 && a->rn <= MAX_BONES && a->crc && a->bones;
}
static int rig_of(const Anim *a, int i) { int r = (signed char)a->used[0xC + i]; return r < a->rn ? r : -1; }
static int parent(const Anim *a, int r) { int p = (int)P32(a->bones, r * 36 + 0x1C); return p >= 0 && p < a->rn && p != r ? p : -1; }
static v3 bind(const Anim *a, int r) { v3 v = vget(a->bones + r * 36 + 4); v.x = -v.x; v.y = -v.y; v.z = -v.z; return v; }
static int find(const Anim *a, u32 c) { for (int i = 0; i < a->n; i++) { int r = rig_of(a, i); if (r >= 0 && a->crc[r] == c) return i; } return -1; }

typedef struct { float x, y, z, w; } Quat;
static v3 sub(v3 a, v3 b) { v3 r = { a.x - b.x, a.y - b.y, a.z - b.z }; return r; }
static v3 add(v3 a, v3 b, float k) { v3 r = { a.x + b.x * k, a.y + b.y * k, a.z + b.z * k }; return r; }
static float dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static v3 cross(v3 a, v3 b) { v3 r = { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; return r; }
static float len(v3 a) { return sqrtf(dot(a, a)); }
static v3 unit(v3 a) { float l = len(a); v3 up = { 0, 1, 0 }; if (l < 1e-5f) return up; a.x /= l; a.y /= l; a.z /= l; return a; }
static float bound(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static Quat to_quat(const float *m) {
    Quat q; float t = m[0] + m[4] + m[8];
    if (t > 0) { float s = sqrtf(t + 1) * 2; q.w = s / 4; q.x = (m[5] - m[7]) / s; q.y = (m[6] - m[2]) / s; q.z = (m[1] - m[3]) / s; }
    else if (m[0] > m[4] && m[0] > m[8]) { float s = sqrtf(1 + m[0] - m[4] - m[8]) * 2; q.w = (m[5] - m[7]) / s; q.x = s / 4; q.y = (m[1] + m[3]) / s; q.z = (m[6] + m[2]) / s; }
    else if (m[4] > m[8]) { float s = sqrtf(1 + m[4] - m[0] - m[8]) * 2; q.w = (m[6] - m[2]) / s; q.x = (m[1] + m[3]) / s; q.y = s / 4; q.z = (m[5] + m[7]) / s; }
    else { float s = sqrtf(1 + m[8] - m[0] - m[4]) * 2; q.w = (m[1] - m[3]) / s; q.x = (m[6] + m[2]) / s; q.y = (m[5] + m[7]) / s; q.z = s / 4; }
    return q;
}
static void from_quat(float *m, const float *v) {
    float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]); if (l < 1e-5f) { memset(m, 0, 36); m[0] = m[4] = m[8] = 1; return; }
    float x = v[0] / l, y = v[1] / l, z = v[2] / l, w = v[3] / l;
    m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y + w * z); m[2] = 2 * (x * z - w * y);
    m[3] = 2 * (x * y - w * z); m[4] = 1 - 2 * (x * x + z * z); m[5] = 2 * (y * z + w * x);
    m[6] = 2 * (x * z + w * y); m[7] = 2 * (y * z - w * x); m[8] = 1 - 2 * (x * x + y * y);
}

static void swing(float *m, v3 from, v3 to) {                          // the smallest turn that takes one direction to another
    v3 a = cross(from, to); float s = len(a), c = dot(from, to);
    if (s < 1e-5f) { memset(m, 0, 36); m[0] = m[4] = m[8] = 1; return; }
    a.x /= s; a.y /= s; a.z /= s; turn(m, a, atan2f(s, c));
}

typedef struct { int up[MAX_BONES], order[MAX_BONES], count, pel; } Tree;
// puts the bones of the tree in place, from their turns and their distances to the bones they hang on
static void place(Mat *m, const v3 *off, const Tree *r, const float (*local)[9], v3 hips) {
    for (int j = 0; j < r->count; j++) {
        int i = r->order[j], u = r->up[i]; if (!j) { memcpy(m[i].m, local[i], 36); m[i].t = hips; continue; }
        mul(m[i].m, local[i], m[u].m); m[i].t = add(m[u].t, xf(off[i], m[u].m), 1);
    }
}

static void set_world(float (*local)[9], int i, const float *world, const float *above) { float inv[9]; transpose(inv, above); mul(local[i], world, inv); }

static const u32 C_NECK = 0x01BE48ABu, C_SIDE[2] = { 0x2C8EA1BDu, 0x2B0EA1BDu };       // neck; left and right collarbone
#define PAIRS 15
static const u32 C_PAIR[PAIRS][2] = {                   // left and right: upper arm, its twist, forearm, its twist, hand, then fingers and the point that holds things
    { 0x888ED23Bu, 0xF08ED23Bu }, { 0x888ED238u, 0xF08ED238u }, { 0xFEFD378Bu, 0x1EFD378Au }, { 0xBF4DE2CEu, 0xBF4DE2B6u }, { 0x2CA60BFFu, 0xACA60BF8u },
    { 0x2FF6FECBu, 0x2FE8FECBu }, { 0x2FF6FEC8u, 0x2FE8FEC8u }, { 0x2FF6FEC9u, 0x2FE8FEC9u }, { 0x2FF6FECEu, 0x2FE8FECEu }, { 0xFEEB9DBBu, 0xF96B9DBBu },
    { 0xFDBFB2FAu, 0xFA3FB2FAu }, { 0xFDBFB23Au, 0xFA3FB23Au }, { 0xFDBFB27Au, 0xFA3FB27Au }, { 0xFDBFB3BAu, 0xFA3FB3BAu }, { 0x69D37A7Cu, 0x69D3027Cu } };
static const u32 C_THUMB[2] = { 0x74DE9F2Bu, 0x74C09F2Bu };
// bends and swings an arm so that its hand gets to a place; the hand keeps the way it is turned
static void reach(Mat *m, const v3 *off, const Tree *r, float (*local)[9], v3 root, const int *bone, v3 goal, const float *hand) {
    float w[9], x[9]; v3 S = m[bone[0]].t, M = m[bone[1]].t, E = m[bone[2]].t; float l1 = len(sub(M, S)), l2 = len(sub(E, M)), l = bound(len(sub(goal, S)), fabsf(l1 - l2) + 0.02f, (l1 + l2) * 0.985f);
    v3 hinge = cross(sub(M, S), sub(E, M)); if (len(hinge) > 0.001f && l1 > 0.05f && l2 > 0.05f) {
        hinge = unit(hinge); float is = acosf(bound(dot(unit(sub(M, S)), unit(sub(E, M))), -1, 1)), be = acosf(bound((l * l - l1 * l1 - l2 * l2) / (2 * l1 * l2), -1, 1));
        turn(x, hinge, be - is); mul(w, m[bone[1]].m, x); set_world(local, bone[1], w, m[r->up[bone[1]]].m); place(m, off, r, local, root); E = m[bone[2]].t;
    }
    swing(x, unit(sub(E, S)), unit(sub(goal, S))); mul(w, m[bone[0]].m, x); set_world(local, bone[0], w, m[r->up[bone[0]]].m); place(m, off, r, local, root);
    set_world(local, bone[2], hand, m[r->up[bone[2]]].m); place(m, off, r, local, root);
}
static void mirror(float *o, const float *m, v3 n) {    // the same bone of the other side, seen in an upright mirror with the normal n
    for (int i = 0; i < 3; i++) { v3 a = { m[i * 3], m[i * 3 + 1], m[i * 3 + 2] }; a = add(a, n, -2 * dot(a, n)); float s = i ? 1.0f : -1.0f; o[i * 3] = a.x * s; o[i * 3 + 1] = a.y * s; o[i * 3 + 2] = a.z * s; }
}
static void blend(float *o, const float *a, const float *b, float k) {
    Quat p = to_quat(a), q = to_quat(b); float s = p.x * q.x + p.y * q.y + p.z * q.z + p.w * q.w < 0 ? -k : k, v[4] = { p.x * (1 - k) + q.x * s, p.y * (1 - k) + q.y * s, p.z * (1 - k) + q.z * s, p.w * (1 - k) + q.w * s }; from_quat(o, v);
}
static float g_ahead = -1;                              // how far the mirror follows the pistol, 0 to 1; -1 = not set yet
static void two_guns(u8 *p, float k, float dt) {
    Anim a; if (!anim_get(P32(P32(p, 0x32C), 0), &a)) return;
    int neck = find(&a, C_NECK), side[2] = { find(&a, C_SIDE[0]), find(&a, C_SIDE[1]) }, pair[PAIRS + 1][2], at[MAX_BONES], rl[3], rr[3];
    for (int i = 0; i <= PAIRS; i++) for (int s = 0; s < 2; s++) pair[i][s] = find(&a, i < PAIRS ? C_PAIR[i][s] : C_THUMB[s]);
    if (neck < 0 || side[0] < 0 || side[1] < 0 || pair[0][0] < 0 || pair[0][1] < 0 || pair[2][0] < 0 || pair[2][1] < 0 || pair[4][0] < 0 || pair[4][1] < 0) { static int told; if (!told++) logf_("unknown skeleton: the arms stay as they are"); return; }
    static Mat was[MAX_BONES], now[MAX_BONES]; memcpy(was, a.pose, (u32)a.n * 48); if (!sane((const float *)was, a.n * 12)) return; memcpy(now, was, (u32)a.n * 48);
    // one tree per arm, from the collarbone down
    static Tree tree[2]; static float local[MAX_BONES][9]; static v3 off[MAX_BONES];
    for (int r = 0; r < MAX_BONES; r++) at[r] = -1;
    for (int i = 0; i < a.n; i++) { int r = rig_of(&a, i); if (r >= 0) at[r] = i; }
    for (int s = 0; s < 2; s++) {
        Tree *t = &tree[s]; t->count = 0; t->order[t->count++] = t->pel = side[s];
        for (int i = 0; i < a.n; i++) { t->up[i] = -1; int r = rig_of(&a, i); if (r < 0) continue; for (int g = 0; g < MAX_BONES && (r = parent(&a, r)) >= 0; g++) if (at[r] >= 0) { t->up[i] = at[r]; break; } }
        for (int j = 0; j < t->count; j++) for (int i = 0; i < a.n; i++) if (t->up[i] == t->order[j] && i != side[s] && t->count < MAX_BONES) t->order[t->count++] = i;
        for (int j = 0; j < t->count; j++) { int i = t->order[j]; if (!j) { memcpy(local[i], was[i].m, 36); continue; } float inv[9]; transpose(inv, was[t->up[i]].m); mul(local[i], was[i].m, inv); off[i] = xf(sub(was[i].t, was[t->up[i]].t), inv); }
    }
    for (int j = 0; j < 3; j++) { static const int L[3] = { 0, 2, 4 }; rl[j] = pair[L[j]][0]; rr[j] = pair[L[j]][1]; }
    // the mirror stands in the middle of the body and looks where the right pistol points, as far as that is ahead
    const float *hp = was[rr[2]].m; int prop = pair[9][1] >= 0 ? pair[9][1] : rr[2]; const float *g = was[prop].m;
    v3 gun = { 0.683f * g[0] - 0.729f * g[3] + 0.049f * g[6], 0, 0.683f * g[2] - 0.729f * g[5] + 0.049f * g[8] };     // the holding point's forward axis
    float l = len(gun), ahead = l > 0.2f ? smooth((gun.z / l - 0.72f) / 0.16f) * smooth((l - 0.2f) / 0.4f) : 0; if (l > 0.2f) { gun.x /= l; gun.z /= l; }
    // while he aims, the body turns to where he walks and the pistol stays on the target: then the view tells what is ahead, not the body
    int zoom = P32(p, 0xD58) != 0, aims = zoom || (g_shot_at && GetTickCount() - g_shot_at < 1500);
    if (aims && l > 0.2f) {
        v3 view = vget((void *)ADDR(A_VIEW_AHEAD)), r0 = vget(p + 0x10), r2 = vget(p + 0x28); v3 c = { dot(view, r0), 0, dot(view, r2) }; float cl = len(c);
        if (cl > 0.05f && cl < 1.5f) { float on = smooth((dot(gun, c) / cl - (zoom ? 0.2f : 0.72f)) / (zoom ? 0.3f : 0.16f)) * smooth((l - 0.2f) / 0.4f); if (on > ahead) ahead = on; }
    }
    if (g_ahead < 0) g_ahead = ahead; else g_ahead += bound(ahead - g_ahead, -6 * dt, 6 * dt);     // never at once
    float side_ = l > 0.2f ? atan2f(gun.x, gun.z) * g_ahead : 0; v3 f = { sinf(side_), 0, cosf(side_) }, n = { f.z, 0, -f.x };
    { static int told; static u32 last; float body = l > 0.2f ? gun.z : 1; if (aims && body < 0.72f && told < 12 && GetTickCount() - last > 1000) { told++; last = GetTickCount(); logf_("aiming with the body turned %.0f degrees away%s, the pistols follow the view: %.2f", atan2f(gun.x, gun.z) * 57.3f, zoom ? " (zoomed in)" : "", g_ahead); } }
    v3 hand = was[rr[2]].t; float out = dot(sub(hand, was[neck].t), n), apart = (float)cfg_apart * 0.01f, wide = out > apart ? out : apart;
    if (aims && wide > apart + 0.05f) wide += (apart + 0.05f - wide) * g_ahead;            // with the body turned they would drift apart
    v3 right = add(hand, n, wide - out), left = add(right, n, -2 * wide);
    if (aims) {                                          // the shoulder that is turned away may not reach: then both hands come back a little, side by side
        v3 S = was[rl[0]].t, q = sub(left, S); float L = (len(sub(was[rl[1]].t, S)) + len(sub(was[rl[2]].t, was[rl[1]].t))) * 0.97f, b = dot(q, f), d = b * b - dot(q, q) + L * L, t = dot(q, q) > L * L ? bound(b - (d > 0 ? sqrtf(d) : 0), 0, 0.3f) * g_ahead : 0;
        right = add(right, f, -t); left = add(left, f, -t);
    }
    float keep[9], w[9], x[9]; memcpy(keep, hp, 36);
    // lowered, a single pistol points across the body; two would cross, so they are turned to point ahead
    float inward = l > 0.2f ? -0.1f - atan2f(dot(gun, n), dot(gun, f)) : 0; v3 upright = { 0, 1, 0 };
    if (inward > 0) { turn(x, upright, bound(inward, 0, 1.3f) * smooth((l - 0.2f) / 0.4f) * k); mul(keep, hp, x); }
    reach(now, off, &tree[1], local, was[side[1]].t, rr, add(hand, sub(right, hand), k), keep);
    if (k >= 1) { static int told; if (told < 4) { told++; logf_("arms: right hand %.2f %.2f %.2f, moved out %.2f, pistol points %.2f %.2f, left hand was %.2f %.2f %.2f, goes to %.2f %.2f %.2f", hand.x, hand.y, hand.z, wide - out, gun.x, gun.z, was[rl[2]].t.x, was[rl[2]].t.y, was[rl[2]].t.z, left.x, left.y, left.z); } }
    // the left arm: every bone as the right one in the mirror, then the hand to its place
    static Mat goal[MAX_BONES]; 
    for (int i = 0; i <= PAIRS; i++) if (pair[i][0] >= 0 && pair[i][1] >= 0) { mirror(w, now[pair[i][1]].m, n); blend(goal[pair[i][0]].m, was[pair[i][0]].m, w, k); }
    if (pair[9][0] >= 0 && pair[9][1] >= 0 && tree[0].up[pair[9][0]] == rl[2]) {      // the point which holds the pistol sits in the left hand where it sits in the right one
        v3 v = sub(now[pair[9][1]].t, now[rr[2]].t); v = add(v, n, -2 * dot(v, n)); float inv[9]; mirror(w, now[rr[2]].m, n); transpose(inv, w); v = xf(v, inv);
        static int told; if (told < 4 && k >= 1) { told++; logf_("holding point in the left hand: was %.3f %.3f %.3f, now %.3f %.3f %.3f", off[pair[9][0]].x, off[pair[9][0]].y, off[pair[9][0]].z, v.x, v.y, v.z); }
        off[pair[9][0]] = add(off[pair[9][0]], sub(v, off[pair[9][0]]), k);
    }
    for (int j = 1; j < tree[0].count; j++) {
        int i = tree[0].order[j]; for (int q = 0; q <= PAIRS; q++) if (pair[q][0] == i && pair[q][1] >= 0) { set_world(local, i, goal[i].m, now[tree[0].up[i]].m); break; }
        place(now, off, &tree[0], local, was[side[0]].t);
    }
    memcpy(x, now[rl[2]].m, 36); reach(now, off, &tree[0], local, was[side[0]].t, rl, add(was[rl[2]].t, sub(left, was[rl[2]].t), k), x);
    for (int s = 0; s < 2; s++) for (int j = 1; j < tree[s].count; j++) {              // the matrices the renderer uses get the same extra movement
        int i = tree[s].order[j]; float inv[9]; Mat d; transpose(inv, was[i].m); mul(d.m, inv, now[i].m); d.t = xf(was[i].t, d.m); d.t = sub(now[i].t, d.t);
        Mat old = a.skin[i]; mul(a.skin[i].m, old.m, d.m); a.skin[i].t = add(xf(old.t, d.m), d.t, 1); a.pose[i] = now[i];
    }
}

// ---- once a frame ----
static int ready(u8 *p) { return P32(p, 0x32C) && U8(p, 0xB0) == 1 && (u32)P32(p, 0x9C) > 0x10000; }
static const char *refused(u8 *p) {
    if (P32(p, 0xAC4) != 0xFFFFFFFFu) return "in a vehicle";
    if (P32(p, 0x2F4) != 0) return "jumping, falling, in cover, on a ladder or dead";
    if (P32(p, 0x33C) != 0 && P32(p, 0x33C) != 3) return "knocked down";
    if (P32(ADDR(A_CAM_MODE), 0) != 10) return "another camera is in use";
    if ((P32(p, 0xDCC) & 0x2088) || P32(p, 0x2D4) != 0xFFFFFFFFu) return "busy";
    u8 *c = (u8 *)P32(p, 0xC90), *w = carried_weapon(c); if (w && (U8((u8 *)P32(w, 0x148), 0xD) & 1)) return "hands full";
    return 0;
}
static const u8 *g_put_away; static int g_put_ammo, g_dual_ammo = -1;                  // what the pistols took the place of
static int ammo_of(u8 *c) { u8 *w = carried_weapon(c); return w ? (int)(P32(w, 0x20C) + P32(w, 0x210)) : 0; }
static u8 *give(u8 *p, const u8 *item, int ammo, int slot) { return ((u8 *(__cdecl *)(u8 *, const u8 *, int, int, int, int, int, int))ADDR(A_GIVE))(p, item, 0, ammo, slot, 1, 0, 1); }
static void select_(u8 *p, u8 *c) { ((void (__cdecl *)(u8 *, u8 *))ADDR(A_SELECT))(p, c); }
static void take(u8 *p, u8 *c) { ((void (__cdecl *)(u8 *, u8 *, int, int))ADDR(A_TAKE))(p, c, 0, 0); }
static int known_item(const u8 *item) { u32 at = (u32)item - ADDR(A_INVENTORY); return at % 0x28 == 0 && at / 0x28 < P32(ADDR(A_INVENTORY_N), 0) && P32(item, 0x1C); }
static void key_pressed(u8 *p) {
    const char *why = refused(p); static int told; if (why) { if (told < 30) { told++; logf_("not now: %s", why); } return; }
    u8 *mine = carried(p, g_item, 0), *now = (u8 *)P32(p, 0xC90);
    if (mine && now != mine) { select_(p, mine); logf_("drawn"); return; }
    if (mine) {                                          // in the hands: back to the weapon they took the place of
        int slot = (int)P32(mine, 0x10); if (!g_put_away || !known_item(g_put_away) || carried(p, g_put_away, 0)) {      // nothing to change back to: draw the one before
            u8 *c = (u8 *)P32(p, 0xA34); for (int i = 0; i < 4; i++) if (c && c != mine && carried(p, 0, i) == c) { select_(p, c); logf_("changed to the weapon before"); return; }
            logf_("already in the hands"); return;
        }
        g_dual_ammo = ammo_of(mine); take(p, mine); u8 *c = give(p, g_put_away, g_put_ammo, slot); if (c) select_(p, c);
        logf_("put away, slot %d", slot); g_put_away = 0; return;
    }
    int slot = -1; for (int s = 0; s < 3 && slot < 0; s++) if (!carried(p, 0, s)) slot = s;
    g_put_away = 0;
    if (slot < 0) {
        slot = now && P32(now, 0x10) < 3 ? (int)P32(now, 0x10) : 0; u8 *c = carried(p, 0, slot);
        if (c) { g_put_away = (const u8 *)P32(c, 8); g_put_ammo = ammo_of(c); take(p, c); }
    }
    u8 *c = give(p, g_item, g_dual_ammo, slot); if (c) select_(p, c);
    logf_("%s, slot %d%s", c ? "given" : "the game refused", slot, g_put_away ? ", in place of another weapon" : "");
    if (!c && g_put_away) { c = give(p, g_put_away, g_put_ammo, slot); if (c) select_(p, c); g_put_away = 0; }
}
static int game_in_front(void);
static void __cdecl after_poses(void) {
    if (U8(ADDR(A_IS_MULTIPLAYER), 0)) { g_info = g_item = 0; return; }
    ensure_weapon(); if (!g_info) return;
    u8 *p = (u8 *)P32(ADDR(A_PLAYER), 0); static int was_down; int down = cfg_key && (GetAsyncKeyState(cfg_key) & 0x8000) != 0, pressed = down && !was_down; was_down = down;
    if ((u32)p < 0x10000 || !ready(p)) { g_weight = 0; return; }
    if (pressed && game_in_front()) key_pressed(p);
    float dt = F32(ADDR(A_FRAME_TIME), 0); if (!(dt >= 0 && dt < 0.25f)) dt = 0;
    u32 st = P32(p, 0x2F4), rag = P32(p, 0x33C);
    u8 *w = in_hand(p); int walk = P32(p, 0xAC4) == 0xFFFFFFFFu, free_ = st != 4 && st != 5 && st != 12 && (rag == 0 || rag == 3) && P32(p, 0x2D4) == 0xFFFFFFFFu;
    if (w) {
        P32(w, 0x248) = 0xFFFFFFFFu;                       // no second grip on the right pistol: the game would pull the left hand to it
        if (walk && !left_gun(p)) make_left_gun(p);
    }
    static u32 seen; u32 tick = GetTickCount(); int have = w && walk && left_gun(p); if (have) seen = tick | 1;
    int on = have || (w && walk && seen && tick - seen < 1000);      // a pistol that is being made anew does not move the arms
    if (!w) seen = 0;
    { static int was_state = -1, lines; int state = (w != 0) | (on != 0) << 1 | walk << 2 | free_ << 3; if (state != was_state && lines < 60) { lines++; was_state = state; logf_("%s%s%s%s, movement %d, action %d, other hand %d", w ? "held" : "not held", on ? ", two pistols" : "", walk ? "" : ", in a vehicle", free_ ? "" : ", arms left to the game", (int)st, (int)P32(p, 0x2D4), (int)P32(p, 0xA44)); } }
    if (!on || (rag != 0 && rag != 3)) g_weight = 0; else g_weight = bound(g_weight + (free_ ? dt : -dt) * 5, 0, 1);
    if (g_weight <= 0) g_ahead = -1;
    if (g_weight <= 0 || !(P32(p, 0xB8) & 0x2000000)) return;      // the second: the skeleton was not made anew this frame
    two_guns(p, smooth(g_weight), dt);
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

static const u32 FIRE_CALLS[] = { 0x00980479u, 0x00ABE535u, 0x00AC5B8Bu, 0x00AC5D04u, 0x00ACC924u, 0x00BEC2AEu };
__declspec(dllexport) int __cdecl InstallHooks(u32 image) {
    static int done; if (done) return done; done = -1;
    g_delta = image - 0x400000u;
    static const u8 TEXT[] = { 0x8B,0x54,0x24,0x04,0x56,0x8B,0xF1,0x8B,0xCA }, GIVE[] = { 0x83,0xEC,0x10,0x55,0x57,0x8B,0x7C,0x24,0x1C }, SEL[] = { 0x56,0x8B,0x74,0x24,0x08,0x85,0xF6 }, NEWI[] = { 0xF3,0x0F,0x10,0x44,0x24,0x1C,0x8B,0x44 }, OWN[] = { 0x80,0x7C,0x24,0x08,0x00,0x8B,0x44,0x24 }, LINE[] = { 0x81,0xEC,0x84,0x00,0x00,0x00,0x53,0x55 }, FREEA[] = { 0x55,0x56,0x57,0x8B,0xF9,0x8B,0x87,0x3C,0x01 }, ATT[] = { 0x81,0xEC,0xB4,0x00,0x00,0x00,0x56,0x8B }, KNOWN[] = { 0x56,0x8B,0x74,0x24,0x08,0x85,0xF6,0x74 },
                    ADD[] = { 0x83,0xEC,0x08,0x56,0x8B,0x74,0x24,0x10 };
    u8 *j = (u8 *)ADDR(A_POSES_JMP);
    int ok = readable(j, 5) && j[0] == 0xE9 && (u32)j + 5 + P32(j, 1) == ADDR(A_POSES) && calls(A_CALL_TABLE_END, A_TABLE_END) && calls(A_CALL_LOCKER, A_LOCKER) && calls(A_CALL_LIST_SAVE, A_LIST_SAVE) && starts(A_SHOT_LINE, LINE, sizeof LINE) && starts(A_FREE_AMMO, FREEA, sizeof FREEA)
        && starts(A_TEXT_FIND, TEXT, sizeof TEXT) && starts(A_GIVE, GIVE, sizeof GIVE) && starts(A_SELECT, SEL, sizeof SEL) && starts(A_NEW_INFO, NEWI, sizeof NEWI) && starts(A_OWN, OWN, sizeof OWN) && starts(A_ATTACH, ATT, sizeof ATT) && starts(A_LIST_KNOWN, KNOWN, sizeof KNOWN) && starts(A_LIST_ADD, ADD, sizeof ADD);
    for (u32 i = 0; i < sizeof FIRE_CALLS / 4; i++) ok = ok && calls(FIRE_CALLS[i], A_FIRE);
    if (!ok) { logf_("this version of the game is not the one this mod was made for - mod disabled, game unchanged"); return done; }
    g_pool = VirtualAlloc(0, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!g_pool) return done;
    u32 poses = make_around(0, ADDR(A_POSES), after_poses), table = make_around(0, ADDR(A_TABLE_END), after_table), locker = make_around(0, ADDR(A_LOCKER), after_locker);
    g_text_old = g_pool + g_pool_at; emit(TEXT, 7); emit_rel(0xE9, ADDR(A_TEXT_FIND) + 7);
    g_text[0] = ((u32 (__cdecl *)(const char *))ADDR(A_TEXT_HASH))(LABEL); g_text[1] = name_hash(LABEL);
    redirect(A_POSES_JMP, 0xE9, poses); redirect(A_CALL_TABLE_END, 0xE8, table); redirect(A_CALL_LOCKER, 0xE8, locker); redirect(A_CALL_LIST_SAVE, 0xE8, (u32)save_list); redirect(A_TEXT_FIND, 0xE9, (u32)my_text);
    for (u32 i = 0; i < sizeof FIRE_CALLS / 4; i++) redirect(FIRE_CALLS[i], 0xE8, (u32)my_fire);
    return done = 1;
}
static float number(const char *f, const char *key, const char *normal, float low, float high) {
    char t[32]; GetPrivateProfileStringA("DualPistols", key, normal, t, sizeof t, f);
    float v = read_number(t); if (v < 0) v = read_number(normal);
    return v < low ? low : v > high ? high : v;
}
static int settings(char *f, char *t) {                  // f, t: room for a path and a word. Also while the game runs, when Mod Options changed something
    _snprintf(f, MAX_PATH + 32, "%sdual_pistols.ini", g_dir); f[MAX_PATH + 31] = 0;
    GetPrivateProfileStringA("DualPistols", "Key", "F7", t, 40, f); int none = !lstrcmpiA(t, "None"), key = none ? 0 : key_code(t); if (key || none) cfg_key = key;
    cfg_mag = (int)number(f, "Magazine", "32", 2, 200); cfg_reserve = (int)number(f, "Reserve", "128", 0, 999); cfg_apart = (int)number(f, "Apart", "17", 8, 35); cfg_offset = (int)number(f, "Offset", "8", 0, 100);
    return key || none;
}
__declspec(dllexport) void __cdecl DualPistolsReload(void) {
    char f[MAX_PATH + 32], t[40]; settings(f, t); if (!g_delta) return;
    if (U8(ADDR(A_IS_MULTIPLAYER), 0)) return;
    u8 *w = find_weapon(0, NAME); if (w) { P16(w, 0x10C) = (u16)cfg_mag; P16(w, 0x110) = P16(w, 0x112) = (u16)cfg_reserve; }
    logf_("settings read again: key %s, magazine %d, reserve %d%s", t, cfg_mag, cfg_reserve, w ? "" : " (the weapon is not there yet)");
}
__declspec(dllexport) void __cdecl DualPistolsStart(void) {
    static LONG once; if (InterlockedExchange(&once, 1)) return;
    char f[MAX_PATH + 32], t[40]; int known = settings(f, t), enabled = number(f, "Enabled", "1", 0, 1) > 0;
    if (number(f, "Log", "1", 0, 1) > 0) { _snprintf(f, sizeof f, "%sdual_pistols.log", g_dir); f[sizeof f - 1] = 0; g_log = fopen(f, "w"); }
    logf_("Dual pistols 1.5, enabled=%d, key %s%s, magazine %d, reserve %d", enabled, known ? t : "F7", known ? "" : " (the key in the .ini was not recognised)", cfg_mag, cfg_reserve);
    if (enabled && InstallHooks((u32)GetModuleHandleA(0)) == 1) logf_("ready");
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
    if (!InterlockedExchange(&once, 1) && !lstrcmpiA(g_file, "dinput8.dll")) { load("impact_sounds.dll", "ImpactStart"); load("first_person.dll", "FirstPersonStart"); load("shootdodge.dll", "ShootdodgeStart"); load("dual_pistols.dll", "DualPistolsStart"); load("mod_options.dll", "ModOptionsStart"); }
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

