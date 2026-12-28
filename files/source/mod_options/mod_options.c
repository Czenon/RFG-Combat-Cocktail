// Mod Options for Red Faction Guerrilla Re-Mars-tered: puts a "Mod Options" entry into the game's own Options menu, in
// which everything can be changed that is in the .ini files of the mods. Single-player use.
//
// How it works: the menu is made with the game's own menu functions. The list of mods stands in for the Options menu;
// the page of a mod is shown on the game's Audio screen, which has rows with a name and a value. A change is written to
// the mod's .ini at once, and when the page is closed the mod is told to read its .ini again.
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
typedef uint8_t u8; typedef uint32_t u32;
static u32 g_delta;
#define ADDR(a) ((a) + g_delta)
#define P32(p, o) (*(u32 *)((u32)(p) + (o)))
#define U8(p, o)  (*(u8 *)((u32)(p) + (o)))

// the game's functions and values
#define A_MENU_NEW     0x008CBD10u  // (doc, title, 0, on_action, prefix, show, ?, animation, ?) -> number
#define A_MENU_CLOSE   0x008CBE00u  // (number)
#define A_ADD_BUTTON   0x008B8FF0u  // (menu, label, on_press, 1, 0, 0)
#define A_ADD_LIST     0x008B9260u  // (menu, label, texts, count, on_change, which, sound)
#define A_LIST_STEP    0x008B7DC0u  // list row->change(0 forward, 1 back)
#define A_HINT         0x008CBA50u  // menu->hint(place, key, text, picture)
#define A_HINT_PICTURE 0x00704DB0u  // (out, size, key, player)
#define A_TRANSLATE    0x008DD050u  // (name) -> text or 0
#define A_TO_TEXT      0x006FB380u  // (out, size, text)
#define A_DIALOG       0x008F6C70u  // (kind, title, text, on_answer, 0, 0, 0, 0, 0) -> number
#define A_STATE        0x007BFCF0u  // () -> the screen the game is in: 7 options, 9 audio
#define A_STATE_PUSH   0x007D87C0u  // (screen, 1, 0)
#define A_STATE_POP    0x007D8870u
#define A_HUB_BUILD    0x008E7A30u  // makes the Options menu
#define A_HUB_PRESS    0x008E7900u  // (row) its buttons
#define A_HUB_CLOSE    0x008D6F30u
#define A_AUDIO_BUILD  0x009016E0u
#define A_AUDIO_MOUSE  0x009015D0u
#define A_AUDIO_ACTION 0x009014C0u
#define A_AUDIO_VALUES 0x00483130u  // the first thing the Audio screen asks when it opens
#define A_MENUS        0x0166769Cu  // the open menus and how many
#define A_MENU_COUNT   0x016676A4u
#define A_HUB_MENU     0x01664278u
#define A_HUB_ANIM     0x0166427Cu
#define A_HUB_SHOW     0x02C07FC5u  // 1 = come in with the animation
#define A_HUB_ROW      0x02C07FD0u  // the row to start on
#define A_IN_GAME      0x02C03754u
#define A_DOC_GAME     0x01664104u
#define A_DOC_TITLE    0x016631ACu
#define A_PAGE_MENU    0x0166414Cu
#define A_PAGE_DOC     0x01664140u
#define A_PAGE_DIALOG  0x01664150u
#define A_PAGE_PREFIX  0x01305DB0u
#define A_PLAYER_PAD   0x01E2A9CCu
#define A_MENU_INPUT   0x01664FD0u  // 1 = menus listen to keys
#define A_KEYS_SEEN    0x02BF1E49u  // one byte per menu key, 0x18 apart: wait until it is let go

static char g_dir[MAX_PATH]; static FILE *g_log;
static void logf_(const char *f, ...) { if (!g_log) return; va_list a; va_start(a, f); vfprintf(g_log, f, a); va_end(a); fputc('\n', g_log); fflush(g_log); }

// ---- keys ----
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
static void key_text(int vk, char *out) {               // the name key_code() understands
    static const struct { const char *name; int vk; } names[] = { 
        { "Mouse3", VK_MBUTTON }, { "Mouse4", VK_XBUTTON1 }, { "Mouse5", VK_XBUTTON2 }, { "CapsLock", VK_CAPITAL }, { "Tab", VK_TAB }, { "Space", VK_SPACE },
        { "LeftShift", VK_LSHIFT }, { "RightShift", VK_RSHIFT }, { "LeftCtrl", VK_LCONTROL }, { "RightCtrl", VK_RCONTROL }, { "LeftAlt", VK_LMENU }, { "RightAlt", VK_RMENU },
        { "Insert", VK_INSERT }, { "Delete", VK_DELETE }, { "Home", VK_HOME }, { "End", VK_END }, { "PageUp", VK_PRIOR }, { "PageDown", VK_NEXT },
        { "Up", VK_UP }, { "Down", VK_DOWN }, { "Left", VK_LEFT }, { "Right", VK_RIGHT }, { "Enter", VK_RETURN }, { "Backspace", VK_BACK },
        { "Num0", VK_NUMPAD0 }, { "Num1", VK_NUMPAD1 }, { "Num2", VK_NUMPAD2 }, { "Num3", VK_NUMPAD3 }, { "Num4", VK_NUMPAD4 }, { "Num5", VK_NUMPAD5 },
        { "Num6", VK_NUMPAD6 }, { "Num7", VK_NUMPAD7 }, { "Num8", VK_NUMPAD8 }, { "Num9", VK_NUMPAD9 }  };
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { out[0] = (char)vk; out[1] = 0; return; }
    if (vk >= VK_F1 && vk < VK_F1 + 24) { _snprintf(out, 40, "F%d", vk - VK_F1 + 1); return; }
    for (u32 i = 0; i < sizeof names / sizeof *names; i++) if (names[i].vk == vk) { lstrcpynA(out, names[i].name, 40); return; }
    _snprintf(out, 40, "0x%02X", vk);
}

// ---- what can be changed ----
enum { SW, NUM, PART, PICK, KEY, KEY0, WORDS, FILES };      // on/off; whole number; number with decimals (low, high, step, normal in hundredths); one of several names; a key; a key or none; a word; a sound file next to rfg.exe
typedef struct { const char *section, *key, *label; int kind, low, high, step, normal; const char *text; } Setting;     // text: the unit, or the names, or the normal key or word
typedef struct { const char *dll, *reload, *ini; } Mod;
enum { DIS, IMP, FP, SD, DUAL, RAG, N_MOD };
static const Mod MOD[N_MOD] = {
    { "dinput8.dll", "DismembermentReload", "dismemberment.ini" }, { "impact_sounds.dll", "ImpactReload", "impact_sounds.ini" }, { "first_person.dll", "FirstPersonReload", "first_person.ini" },
    { "shootdodge.dll", "ShootdodgeReload", "shootdodge.ini" }, { "dual_pistols.dll", "DualPistolsReload", "dual_pistols.ini" }, { "ragdoll.dll", "RagdollReload", "ragdoll.ini" } };
#define D "Dismemberment"
#define H "HitSounds"
#define S "SlowMotion"
#define C "Shells"
#define I "ImpactSounds"
#define F "FirstPerson"
#define J "Shootdodge"
#define P "DualPistols"
#define R "Ragdoll"
#define SOUNDS "dirt|concrete|composite|plastic|glass|ricco|original"
static const Setting S_DIS[] = {
    { D, "Enabled", "Dismemberment", SW, 0, 1, 1, 1 }, { D, "OneShotPercent", "Damage needed", NUM, 0, 100, 5, 80, "%" }, { D, "Explosions", "Explosions take limbs", SW, 0, 1, 1, 1 }, { D, "AllHumans", "Works on", PICK, 0, 1, 1, 0, "EDF only|Everyone" },
    { D, "SliceKeepsUpperBody", "Disc cut leaves", PICK, 0, 1, 1, 1, "Legs|Upper body" }, { D, "FlyingLimbs", "Flying limbs", SW, 0, 1, 1, 1 }, { D, "LimbForce", "Limb force", NUM, 0, 300, 10, 100, "%" }, { D, "Log", "Log file (restart)", SW, 0, 1, 1, 1 },
    { D, "Blood", "Blood at the stump", SW, 0, 1, 1, 1 }, { D, "LimbSplatter", "Limbs leave blood", SW, 0, 1, 1, 1 }, { D, "BloodStar", "Blood splash", PICK, 0, 2, 1, 1, "None|Big splash|Star" }, { D, "BloodStarSize", "Splash size", NUM, 25, 300, 25, 100, "%" }, { D, "BloodStarBrightness", "Splash brightness", NUM, 10, 400, 10, 80, "%" }, { 0 } };
static const Setting S_HIT[] = {
    { H, "Enabled", "Hit sounds", SW, 0, 1, 1, 1 }, { H, "HitVolume", "Hit volume", NUM, 0, 100, 5, 60, "%" }, { H, "KillVolume", "Kill volume", NUM, 0, 100, 5, 70, "%" }, { H, "MeleeHits", "Hammer hits too", SW, 0, 1, 1, 0 },
    { H, "DismemberChance", "Dismember sound chance", NUM, 0, 100, 5, 70, "%" }, { H, "DismemberVolume", "Dismember volume", NUM, 0, 100, 5, 70, "%" }, { H, "EvenLoudness", "Even loudness (restart)", SW, 0, 1, 1, 1 }, { 0 } };
static const Setting S_SLOW[] = {
    { S, "Enabled", "Slow motion", SW, 0, 1, 1, 1 }, { S, "Key", "Key", KEY, 0, 0, 0, 0, "X" }, { S, "Speed", "Game speed", PART, 10, 100, 5, 30, "" }, { S, "Sepia", "Sepia tone", NUM, 0, 100, 5, 10, "%" },
    { S, "BlinkMs", "Blink", NUM, 0, 500, 10, 20, " ms" }, { S, "SoundVolume", "Sound volume", NUM, 0, 100, 5, 40, "%" }, { S, "SlowSounds", "Slow down all sounds", SW, 0, 1, 1, 1 }, { 0 } };
static const Setting S_SHELL[] = {
    { C, "Enabled", "Bullet casings", SW, 0, 1, 1, 1 }, { C, "Seconds", "Stay on the ground", NUM, 5, 120, 5, 10, " s" }, { C, "Volume", "Volume", NUM, 0, 100, 5, 20, "%" }, { C, "Size", "Size", NUM, 50, 500, 10, 130, "%" }, { C, "OthersToo", "Other people too", SW, 0, 1, 1, 1 },
    { C, "Rifle", "Assault rifle", SW, 0, 1, 1, 1 }, { C, "Shotgun", "Shotgun", SW, 0, 1, 1, 1 }, { C, "PumpMs", "Shotgun pump delay", NUM, 0, 1000, 10, 470, " ms" }, { C, "Peacekeeper", "Peacekeeper", SW, 0, 1, 1, 1 }, { 0 } };
static const Setting S_IMP[] = {
    { I, "Enabled", "Impact sounds", SW, 0, 1, 1, 1 }, { I, "Volume", "Volume", NUM, 0, 200, 5, 60, "%" }, { I, "Distance", "Heard up to", NUM, 10, 300, 10, 120, " m" }, { I, "SlowMotion", "Follow slow motion", SW, 0, 1, 1, 1 }, { I, "Log", "Log file (restart)", SW, 0, 1, 1, 1 },
    { "Surfaces", "Dirt", "Sound on dirt", WORDS, 0, 0, 0, 0, "dirt" }, { "Surfaces", "Sand", "Sound on sand", WORDS, 0, 0, 0, 0, "dirt" }, { "Surfaces", "Gravel", "Sound on gravel", WORDS, 0, 0, 0, 0, "dirt" }, { "Surfaces", "Stone", "Sound on stone", WORDS, 0, 0, 0, 0, "dirt" },
    { "Surfaces", "Ice", "Sound on ice", WORDS, 0, 0, 0, 0, "dirt" }, { "Surfaces", "Concrete", "Sound on concrete", WORDS, 0, 0, 0, 0, "concrete" }, { "Surfaces", "Composite", "Sound on composite", WORDS, 0, 0, 0, 0, "composite" }, { "Surfaces", "Plastic", "Sound on plastic", WORDS, 0, 0, 0, 0, "plastic" },
    { "Surfaces", "Glass", "Sound on glass", WORDS, 0, 0, 0, 0, "glass" }, { "Surfaces", "Metal", "Sound on metal", WORDS, 0, 0, 0, 0, "ricco" }, { "Surfaces", "Vehicles", "Sound on vehicles", WORDS, 0, 0, 0, 0, "ricco" }, { 0 } };
static const Setting S_FP[] = {
    { F, "Enabled", "First person", SW, 0, 1, 1, 1 }, { F, "Key", "Key", KEY, 0, 0, 0, 0, "Mouse4" }, { F, "WiderView", "Wider view", NUM, 0, 100, 5, 20, "%" }, { F, "Forward", "Eyes forward", NUM, -30, 50, 1, 10, " cm" }, { F, "Up", "Eyes up", NUM, -50, 50, 1, 0, " cm" }, { F, "HeadBob", "Head movement", NUM, 0, 100, 5, 30, "%" },
    { F, "RaiseWeapon", "Weapon stays raised", SW, 0, 1, 1, 1 }, { F, "ShowBody", "Show body and weapon", SW, 0, 1, 1, 1 }, { F, "StartOn", "Start in first person", SW, 0, 1, 1, 0 }, { F, "Log", "Log file (restart)", SW, 0, 1, 1, 1 }, { 0 } };
static const Setting S_SD[] = {
    { J, "Enabled", "Shootdodge", SW, 0, 1, 1, 1 }, { J, "Key", "Key", KEY, 0, 0, 0, 0, "Mouse5" }, { J, "SlowMotion", "Slow motion", SW, 0, 1, 1, 0 }, { J, "Distance", "Distance", PART, 100, 1500, 50, 500, " m" }, { J, "Height", "Height", PART, 20, 300, 10, 70, " m" }, { J, "Dust", "Dust", PICK, 0, 2, 1, 2, "None|Landing|Landing and slide" },
    { J, "LandVolume", "Landing volume", NUM, 0, 100, 5, 70, "%" }, { J, "Log", "Log file (restart)", SW, 0, 1, 1, 1 },
    { J, "SlideMs", "Slide", NUM, 0, 3000, 50, 450, " ms" }, { J, "LieMs", "Lie still", NUM, 0, 5000, 50, 350, " ms" }, { J, "GetUpMs", "Get up", NUM, 0, 3000, 50, 900, " ms" }, { J, "Lower", "Lie lower", NUM, 0, 40, 1, 0, " cm" }, { J, "LandSound", "Landing sound (restart)", FILES, 0, 0, 0, 0, "land.mp3" }, { 0 } };
static const Setting S_DUAL[] = {
    { P, "Enabled", "Dual pistols (restart)", SW, 0, 1, 1, 1 }, { P, "Key", "Key", KEY0, 0, 0, 0, 0, "F7" }, { P, "Magazine", "Magazine", NUM, 2, 200, 2, 32, "" }, { P, "Reserve", "Reserve", NUM, 0, 992, 16, 128, "" },
    { P, "Apart", "Distance apart", NUM, 8, 35, 1, 17, " cm" }, { P, "Offset", "Left pistol offset", NUM, 0, 100, 1, 8, " cm" }, { P, "Log", "Log file (restart)", SW, 0, 1, 1, 1 }, { 0 } };
static const Setting S_RAG[] = { { R, "Enabled", "Ragdoll key", SW, 0, 1, 1, 1 }, { R, "Key", "Key", KEY, 0, 0, 0, 0, "K" }, { R, "Log", "Log file (restart)", SW, 0, 1, 1, 1 }, { 0 } };
static const struct { const char *title; int mod; const Setting *set; } PAGE[] = {
    { "Dismemberment", DIS, S_DIS }, { "Hit Sounds", DIS, S_HIT }, { "Slow Motion", DIS, S_SLOW }, { "Bullet Casings", DIS, S_SHELL }, { "Impact Sounds", IMP, S_IMP }, { "First Person", FP, S_FP }, { "Shootdodge", SD, S_SD }, { "Dual Pistols", DUAL, S_DUAL }, { "Ragdoll Key", RAG, S_RAG } };
#define N_PAGE ((int)(sizeof PAGE / sizeof *PAGE))
#define ROWS 9                                           // on one screen; a longer page gets a last row to turn it
#define MAX_VALUES 128
#undef D
#undef H
#undef S
#undef C
#undef I
#undef F
#undef J
#undef P
#undef R

// ---- reading and writing the .ini files ----
static void ini_path(int mod, char *out) { _snprintf(out, MAX_PATH + 32, "%s%s", g_dir, MOD[mod].ini); out[MAX_PATH + 31] = 0; }
static void ini_read(int page, const Setting *s, char *out) { char f[MAX_PATH + 32]; ini_path(PAGE[page].mod, f); GetPrivateProfileStringA(s->section, s->key, "", out, 40, f); }
static int hundredths(const char *t, int *out) {         // "0.35" -> 35, "-5" -> -500
    int sign = 1, v = 0, any = 0; while (*t == ' ') t++;
    if (*t == '-') { sign = -1; t++; } else if (*t == '+') t++;
    for (; *t >= '0' && *t <= '9' && v < 100000; t++) { v = v * 10 + *t - '0'; any = 1; }
    v *= 100;
    if (*t == '.' || *t == ',') { t++; if (*t >= '0' && *t <= '9') { v += (*t++ - '0') * 10; any = 1; if (*t >= '0' && *t <= '9') v += *t - '0'; } }
    *out = sign * v; return any;
}
static void number_text(const Setting *s, int v, char *out) {      // as in the .ini
    if (s->kind != PART) { _snprintf(out, 40, "%d", v); return; }
    if (v % 100 == 0) _snprintf(out, 40, "%d", v / 100); else if (v % 10 == 0) _snprintf(out, 40, "%d.%d", v / 100, v / 10 % 10); else _snprintf(out, 40, "%d.%02d", v / 100, v % 100);
}
static int number_read(int page, const Setting *s) { char t[40]; int h; ini_read(page, s, t); return !hundredths(t, &h) ? s->normal : s->kind == PART ? h : h / 100; }
static int g_changed[N_MOD];
static void ini_write(int page, const Setting *s, const char *value) {
    char f[MAX_PATH + 32]; ini_path(PAGE[page].mod, f);
    if (!WritePrivateProfileStringA(s->section, s->key, value, f)) { logf_("could not write %s (error %d)", MOD[PAGE[page].mod].ini, (int)GetLastError()); return; }
    g_changed[PAGE[page].mod] = 1; logf_("%s: %s=%s", MOD[PAGE[page].mod].ini, s->key, value);
}
static void (__cdecl *reload_of(int mod))(void) {
    char f[MAX_PATH + 32]; _snprintf(f, sizeof f, "%s%s", g_dir, MOD[mod].dll); f[sizeof f - 1] = 0;
    HMODULE m = GetModuleHandleA(f); return m ? (void (__cdecl *)(void))GetProcAddress(m, MOD[mod].reload) : 0;
}
static void apply(void) {                               // the mods read their settings again
    if (g_changed[DIS]) g_changed[SD] = 1;              // the dive uses one of the slow motion settings
    for (int m = 0; m < N_MOD; m++) if (g_changed[m]) { g_changed[m] = 0; void (__cdecl *go)(void) = reload_of(m); if (go) go(); }
}

// ---- the game's menus ----
static u8 *menu_find(u32 number) {
    u8 **a = (u8 **)P32(ADDR(A_MENUS), 0); int n = (int)P32(ADDR(A_MENU_COUNT), 0);
    if (a && (int)number != -1) for (int i = 0; i < n && i < 8; i++) if (a[i] && P32(a[i], 0x10) == number) return a[i];
    return 0;
}
static u8 *row_find(u8 *menu, int row) { return menu && row >= 0 && row < (int)P32(menu, 0x20) && row < 32 ? (u8 *)P32(menu, 0x24 + row * 4) : 0; }
static int state(void) { return ((int (__cdecl *)(void))ADDR(A_STATE))(); }
static void state_pop(void) { ((void (__cdecl *)(void))ADDR(A_STATE_POP))(); }
static void menu_close(u32 at) { if ((int)P32(ADDR(at), 0) != -1) ((void (__cdecl *)(u32))ADDR(A_MENU_CLOSE))(P32(ADDR(at), 0)); P32(ADDR(at), 0) = 0xFFFFFFFFu; }
typedef void (__cdecl *press_t)(int);
static u32 menu_new(u32 doc, const char *title, press_t act, u32 prefix, int show, int anim) {
    return ((u32 (__cdecl *)(u32, const char *, int, press_t, u32, int, int, int, int))ADDR(A_MENU_NEW))(doc, title, 0, act, prefix, show, -1, anim, 0);
}
static void add_button(u32 menu, const char *label, press_t press) { ((void (__cdecl *)(u32, const char *, press_t, int, int, int))ADDR(A_ADD_BUTTON))(menu, label, press, 1, 0, 0); }
static void hint(u32 menu, int place, int key, const char *name) {
    char text[0x80], pic[0x40]; u8 *m = menu_find(menu); if (!m) return; text[0] = pic[0] = 0;
    void *t = ((void *(__cdecl *)(const char *))ADDR(A_TRANSLATE))(name);
    ((void (__cdecl *)(char *, int, void *))ADDR(A_TO_TEXT))(text, 0x80, t);
    ((void (__cdecl *)(char *, int, int, u32))ADDR(A_HINT_PICTURE))(pic, 0x40, key, P32(ADDR(A_PLAYER_PAD), 0));
    ((void (__attribute__((thiscall)) *)(u8 *, int, int, const char *, const char *))ADDR(A_HINT))(m, place, key, text, pic);
}
static void keys_forget(void) { for (u32 a = A_KEYS_SEEN; a < 0x02BF2161u; a += 0x18) U8(ADDR(a), 0) = 1; P32(ADDR(0x01664B38u), 0) = 0xFFFFFFFFu; }       // what is held down now does nothing until it is let go

// ---- the page of a mod, on the Audio screen ----
static int g_want = -1, g_page = -1, g_sub, g_row, g_rebuild;
static int g_rows, g_turn;                               // rows with a setting; 1 = there is one more, to turn the page
static struct { const Setting *s; int n, now; char *text[MAX_VALUES]; char store[MAX_VALUES][40]; int value[MAX_VALUES]; } g_r[ROWS + 1];
static char g_key_text[40], g_turn_text[24];
static int g_catch = -1, g_catch_step;                   // the row that waits for a key; 0 = waiting, 1 = until it is let go again
static int page_size(int page) { int n = 0; while (PAGE[page].set[n].key) n++; return n; }
static int page_subs(int page) { int n = page_size(page); return n <= ROWS ? 1 : (n + ROWS - 2) / (ROWS - 1); }

static int words_split(const char *t, int row) {         // "a|b|c"
    int n = 0; for (;;) { int l = 0; while (t[l] && t[l] != '|') l++; if (l > 39) l = 39; memcpy(g_r[row].store[n], t, (size_t)l); g_r[row].store[n][l] = 0; n++; while (*t && *t != '|') t++; if (!*t++) return n; }
}
static int files_list(int row) {                        // the sound files next to rfg.exe
    char f[MAX_PATH + 8]; WIN32_FIND_DATAA d; int n = 0; _snprintf(f, sizeof f, "%s*", g_dir); f[sizeof f - 1] = 0;
    HANDLE h = FindFirstFileA(f, &d); if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        int l = lstrlenA(d.cFileName); if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || l < 5 || l > 39) continue;
        if (!lstrcmpiA(d.cFileName + l - 4, ".mp3") || !lstrcmpiA(d.cFileName + l - 4, ".wav") || !lstrcmpiA(d.cFileName + l - 5, ".flac")) lstrcpynA(g_r[row].store[n++], d.cFileName, 40);
    } while (n < 60 && FindNextFileA(h, &d));
    FindClose(h); return n;
}
static void row_fill(int page, int row, const Setting *s) {
    g_r[row].s = s; g_r[row].n = 0; g_r[row].now = 0; char t[40]; int v;
    if (s->kind == KEY || s->kind == KEY0) {
        ini_read(page, s, t); int none = s->kind == KEY0 && !lstrcmpiA(t, "None"), k = key_code(t); if (!k) k = key_code(s->text);
        if (none) lstrcpynA(g_key_text, "None", sizeof g_key_text); else key_text(k, g_key_text);
        g_r[row].n = 1; g_r[row].text[0] = g_key_text; return;
    }
    if (s->kind == WORDS || s->kind == FILES) {
        ini_read(page, s, t); if (!t[0]) lstrcpynA(t, s->text, sizeof t);
        int n = s->kind == FILES ? files_list(row) : words_split(SOUNDS, row), at = -1; for (int i = 0; i < n; i++) if (!lstrcmpiA(t, g_r[row].store[i])) at = i;
        if (at < 0) { lstrcpynA(g_r[row].store[n], t, 40); at = n++; }      // a word of the user's own
        g_r[row].n = n; g_r[row].now = at;
    } else if (s->kind == SW || s->kind == PICK) {
        g_r[row].n = words_split(s->kind == SW ? "Off|On" : s->text, row); v = number_read(page, s); if (s->kind == SW) v = v != 0;
        g_r[row].now = v < 0 ? 0 : v >= g_r[row].n ? g_r[row].n - 1 : v;
        for (int i = 0; i < g_r[row].n; i++) g_r[row].value[i] = i;
    } else {
        v = number_read(page, s); int n = 0, put = 0;
        for (int x = s->low; x <= s->high && n < MAX_VALUES - 1; x += s->step) {
            if (!put && v <= x) { put = 1; g_r[row].now = n; if (v < x) g_r[row].value[n++] = v; }       // a value of the user's own keeps its place between the others
            g_r[row].value[n++] = x;
        }
        if (!put) { g_r[row].now = n; g_r[row].value[n++] = v; }
        g_r[row].n = n;
        for (int i = 0; i < n; i++) { number_text(s, g_r[row].value[i], t); _snprintf(g_r[row].store[i], 40, "%s%s", t, s->text); g_r[row].store[i][39] = 0; }
    }
    for (int i = 0; i < g_r[row].n; i++) g_r[row].text[i] = g_r[row].store[i];
}
static void catch_start(int row);
static void __cdecl on_change(int row, int which) {      // left, right, the arrows with the mouse, or Enter
    if (g_page < 0 || row < 0 || g_catch >= 0) return;
    if (g_turn && row == g_rows) { g_sub = (g_sub + 1) % page_subs(g_page); g_row = row; g_rebuild = 1; return; }
    if (row >= g_rows) return;
    const Setting *s = g_r[row].s; char t[40];
    if (s->kind == KEY || s->kind == KEY0) {
        lstrcpynA(g_key_text, s->kind == KEY0 ? "Press a key, Esc for none" : "Press a key", sizeof g_key_text); catch_start(row); return;
    }
    if (which < 0 || which >= g_r[row].n) return;
    if ((s->kind == NUM || s->kind == PART) && g_r[row].n > 2 && ((g_r[row].now == 0 && which == g_r[row].n - 1) || (which == 0 && g_r[row].now == g_r[row].n - 1))) {    // no jump from the lowest to the highest
        u8 *r = row_find(menu_find(P32(ADDR(A_PAGE_MENU), 0)), row); if (r) P32(r, 0x94) = (u32)g_r[row].now;
        return;
    }
    g_r[row].now = which;
    if (s->kind == WORDS || s->kind == FILES) lstrcpynA(t, g_r[row].store[which], sizeof t); else number_text(s, g_r[row].value[which], t);
    ini_write(g_page, s, t);
}
static u8 __cdecl on_answer(int number, int unused, int button) {
    (void)unused; if ((u32)number != P32(ADDR(A_PAGE_DIALOG), 0)) return 0;
    P32(ADDR(A_PAGE_DIALOG), 0) = 0xFFFFFFFFu;
    if (button == 0 && g_page >= 0) {
        logf_("%s: back to the normal settings", PAGE[g_page].title);
        for (const Setting *s = PAGE[g_page].set; s->key; s++) { char t[40]; if (s->kind == KEY || s->kind == KEY0 || s->kind == WORDS || s->kind == FILES) lstrcpynA(t, s->text, sizeof t); else number_text(s, s->normal, t); ini_write(g_page, s, t); }
        u8 *m = menu_find(P32(ADDR(A_PAGE_MENU), 0)); g_row = m ? (int)P32(m, 0x1C) : 0; g_rebuild = 1;
    }
    return 1;
}
static void __cdecl on_page(int action) {                // 0 Enter, 1 back, 2 normal settings
    if (g_catch >= 0) return;
    if (action == 1) { if (state() == 9) state_pop(); }
    else if (action == 0) { u8 *m = menu_find(P32(ADDR(A_PAGE_MENU), 0)), *r = row_find(m, m ? (int)P32(m, 0x1C) : -1); if (r && P32(r, 0xC) == 1) ((u8 (__attribute__((thiscall)) *)(u8 *, int))ADDR(A_LIST_STEP))(r, 0); }
    else if (action == 2) P32(ADDR(A_PAGE_DIALOG), 0) = ((u32 (__cdecl *)(int, const char *, const char *, void *, int, int, int, int, int))ADDR(A_DIALOG))(1, "MENU_WARNING", "MENU_RESET_DEFAULT_CONFIRM", (void *)on_answer, 0, 0, 0, 0, 0);
}
static void page_build(void) {
    menu_close(A_PAGE_MENU);
    u32 menu = menu_new(P32(ADDR(A_PAGE_DOC), 0), PAGE[g_page].title, on_page, ADDR(A_PAGE_PREFIX), 1, -1); P32(ADDR(A_PAGE_MENU), 0) = menu;
    int all = page_size(g_page), subs = page_subs(g_page), per = subs > 1 ? ROWS - 1 : ROWS; if (g_sub >= subs) g_sub = 0;
    g_turn = subs > 1; g_rows = 0; g_catch = -1; g_rebuild = 0;
    typedef int (__cdecl *list_t)(u32, const char *, char **, int, void (__cdecl *)(int, int), int, int); list_t add = (list_t)ADDR(A_ADD_LIST);
    for (int i = g_sub * per; i < all && g_rows < per; i++, g_rows++) { row_fill(g_page, g_rows, &PAGE[g_page].set[i]); add(menu, g_r[g_rows].s->label, g_r[g_rows].text, g_r[g_rows].n, on_change, g_r[g_rows].now, 1); }
    if (g_turn) { static char *one[1]; one[0] = g_turn_text; _snprintf(g_turn_text, sizeof g_turn_text, "%d / %d", g_sub + 1, subs); add(menu, "Page", one, 1, on_change, 0, 1); }
    hint(menu, 0, 0x49, "MENU_SELECT_WITH_BUTTON"); hint(menu, 1, 0x4A, "MENU_BACK_WITH_BUTTON"); hint(menu, 2, 0x4E, "MENU_DEFAULT_SETTINGS");
    u8 *m = menu_find(menu); int n = g_rows + g_turn;
    if (m) { if (g_turn && g_row >= per) g_row = n - 1; if (g_row >= 0 && g_row < (int)P32(m, 0x20)) P32(m, 0x1C) = (u32)g_row; }
    static int told; if (told < 40) { told++; logf_("page \"%s\" %d: %d rows, menu %d", PAGE[g_page].title, g_sub + 1, m ? (int)P32(m, 0x20) : -1, (int)menu); }
}
static void catch_end(void) { if (g_catch >= 0) U8(ADDR(A_MENU_INPUT), 0) = 1; g_catch = -1; }
static int in_front(void) { DWORD pid = 0; HWND w = GetForegroundWindow(); if (w) GetWindowThreadProcessId(w, &pid); return pid == GetCurrentProcessId(); }
static int key_usable(int k) {                          // keys that people have; not the left and right mouse buttons, and not the codes that some devices report as held all the time
    return (k >= 4 && k <= 6) || k == VK_BACK || k == VK_TAB || k == VK_RETURN || k == VK_PAUSE || k == VK_CAPITAL || k == VK_ESCAPE || (k >= VK_SPACE && k <= VK_DOWN) || k == VK_INSERT || k == VK_DELETE
        || (k >= '0' && k <= '9') || (k >= 'A' && k <= 'Z') || (k >= VK_NUMPAD0 && k <= VK_F1 + 23) || (k >= VK_LSHIFT && k <= VK_RMENU) || (k >= 0xBA && k <= 0xC0) || (k >= 0xDB && k <= 0xDF) || k == 0xE2;
}
static u8 g_was[256]; static DWORD g_catch_at; static int g_caught;
static int key_down(int k) { return (GetAsyncKeyState(k) & 0x8000) != 0; }
static void catch_start(int row) {                       // what is held now (Enter, or a key that hangs) only counts after it was let go
    char t[200]; int n = 0; t[0] = 0;
    for (int k = 1; k < 256; k++) { g_was[k] = (u8)key_down(k); if (g_was[k] && n < 180) n += _snprintf(t + n, 10, " %02X", k); }
    g_catch = row; g_catch_step = 0; g_catch_at = GetTickCount(); U8(ADDR(A_MENU_INPUT), 0) = 0;
    logf_("%s: waiting for a key, held now:%s", g_r[row].s->section, t);
}
static void catch_step(void) {
    U8(ADDR(A_MENU_INPUT), 0) = 0;                      // the menu does not listen meanwhile
    DWORD passed = GetTickCount() - g_catch_at;
    if (g_catch_step == 0) {
        const Setting *s = g_r[g_catch].s; char t[40]; int hit = 0, front = in_front();
        for (int k = 1; k < 256; k++) { u8 now = (u8)key_down(k); if (now && !g_was[k] && !hit && front && key_usable(k)) hit = k; g_was[k] = now; }
        if (hit == VK_LCONTROL && g_was[VK_RMENU]) hit = VK_RMENU;           // AltGr is both at once
        if (!hit && passed < 10000) return;
        if (hit && hit != VK_ESCAPE) { key_text(hit, t); ini_write(g_page, s, t); lstrcpynA(g_key_text, t, sizeof g_key_text); }
        else if (hit && s->kind == KEY0) { ini_write(g_page, s, "None"); lstrcpynA(g_key_text, "None", sizeof g_key_text); }
        else { row_fill(g_page, g_catch, s); logf_("no new key%s", hit ? "" : ", waited 10 seconds"); }
        g_caught = hit; g_catch_step = 1; g_catch_at = GetTickCount(); return;
    }
    if (!g_caught || !key_down(g_caught) || passed > 1000) { catch_end(); keys_forget(); }     // the menu listens again
}

// ---- the list of mods, in place of the Options menu ----
enum { STAY, TO_LIST, TO_HUB };
static int g_list, g_go, g_list_row, g_shown[N_PAGE], g_shown_n;
static void find_pages(void) { g_shown_n = 0; for (int p = 0; p < N_PAGE; p++) if (reload_of(PAGE[p].mod)) g_shown[g_shown_n++] = p; }
static void __cdecl on_list_press(int row) {
    if (row < 0 || row >= g_shown_n) { g_go = TO_HUB; return; }
    g_list_row = row; g_want = g_shown[row]; g_sub = g_row = 0; keys_forget();      // from here on like the game's own buttons
    ((void (__cdecl *)(int, int, int))ADDR(A_STATE_PUSH))(9, 1, 0);
    ((void (__cdecl *)(void))ADDR(A_HUB_CLOSE))();
    U8(ADDR(A_HUB_SHOW), 0) = 1;
}
static void __cdecl on_list(int action) { if (action == 1) g_go = TO_HUB; }
static void __cdecl on_open(int row) { (void)row; g_list_row = 0; g_go = TO_LIST; }
static void __cdecl on_hub_back(int row) { (void)row; ((press_t)ADDR(A_HUB_PRESS))(5); }
static void list_build(void) {
    u32 doc = U8(ADDR(A_IN_GAME), 0) ? P32(ADDR(A_DOC_GAME), 0) : P32(ADDR(A_DOC_TITLE), 0);
    u32 menu = menu_new(doc, "Mod Options", on_list, 0, U8(ADDR(A_HUB_SHOW), 0), (int)P32(ADDR(A_HUB_ANIM), 0)); P32(ADDR(A_HUB_MENU), 0) = menu;
    for (int i = 0; i < g_shown_n; i++) add_button(menu, PAGE[g_shown[i]].title, on_list_press);
    add_button(menu, "MENU_BACK", on_list_press);
    hint(menu, 0, 0x49, "MENU_SELECT_WITH_BUTTON"); hint(menu, 1, 0x4A, "MENU_BACK_WITH_BUTTON");
    u8 *m = menu_find(menu); if (m && g_list_row >= 0 && g_list_row < (int)P32(m, 0x20)) P32(m, 0x1C) = (u32)g_list_row;
    static int told; if (told < 10) { told++; logf_("list of mods: %d, menu %d", g_shown_n, (int)menu); }
}

// ---- the places in the game that are changed ----
static void __cdecl hk_hub(void) {                       // the Options menu is to be made
    catch_end(); g_page = -1; apply(); find_pages();
    if (g_list && g_shown_n) { list_build(); return; }
    ((void (__cdecl *)(void))ADDR(A_HUB_BUILD))(); g_list = 0;
    u32 number = P32(ADDR(A_HUB_MENU), 0); u8 *m = menu_find(number); if (!m || !g_shown_n) return;
    int n = (int)P32(m, 0x20); if (n != 6) { static int told; if (!told++) logf_("the Options menu has %d entries instead of 6 - nothing added", n); return; }
    add_button(number, "Mod Options", on_open); if ((int)P32(m, 0x20) != n + 1) return;
    u32 back = P32(m, 0x24 + 5 * 4), mine = P32(m, 0x24 + 6 * 4);      // Back stays the last one
    P32(m, 0x24 + 5 * 4) = mine; P32(m, 0x24 + 6 * 4) = back; P32(back, 0x94) = (u32)on_hub_back;
    static int told; if (told < 10) { told++; logf_("added to the Options menu, %d pages", g_shown_n); }
}
static void __cdecl hk_hub_enter(void) { g_list = 0; g_go = STAY; hk_hub(); }        // opened anew
static int __cdecl hk_hub_frame(void) {                  // once a frame while it is open, before anything else
    int s = state();
    if (g_go != STAY && s == 7) { g_list = g_go == TO_LIST; g_go = STAY; menu_close(A_HUB_MENU); U8(ADDR(A_HUB_SHOW), 0) = 1; P32(ADDR(A_HUB_ROW), 0) = 5; }
    return s;
}
static void __cdecl hk_hub_mouse_back(void) { if (g_list) g_go = TO_HUB; else state_pop(); }
static u32 __cdecl hk_audio_open(void) { catch_end(); apply(); g_page = g_want; g_want = -1; g_rebuild = 0; return ((u32 (__cdecl *)(void))ADDR(A_AUDIO_VALUES))(); }
static void __cdecl hk_audio_build(void) { if (g_page >= 0) page_build(); else ((void (__cdecl *)(void))ADDR(A_AUDIO_BUILD))(); }
static void __cdecl hk_audio_mouse(void) {
    if (g_page >= 0) { if (g_rebuild) page_build(); if (g_catch >= 0) { catch_step(); return; } }
    ((void (__cdecl *)(void))ADDR(A_AUDIO_MOUSE))();
}
static void __cdecl hk_audio_action(int action) { if (g_page >= 0) on_page(action); else ((press_t)ADDR(A_AUDIO_ACTION))(action); }

// ---- crash record ----
// When the game crashes it only asks whether to send something to its makers. Before that box appears, this writes what
// happened into the folder mod_crash next to rfg.exe: crash.txt, crash.dmp and copies of the mods' logs. Nothing is sent anywhere.
#define A_CRASH_BOX 0x00C0FF20u                          // (exception) the game's own box
static EXCEPTION_POINTERS *g_ep; static DWORD g_crash_thread; static HANDLE g_crash_go, g_crash_done; static char g_text_[24000]; static int g_text_n;
static void note(const char *f, ...) { va_list a; va_start(a, f); int n = _vsnprintf(g_text_ + g_text_n, sizeof g_text_ - (u32)g_text_n - 1, f, a); va_end(a); if (n > 0) g_text_n += n; else g_text_n = (int)strlen(g_text_); }
static int place_name(u32 a, char *out) {                // "rfg.exe+123456"; for rfg.exe also the address without the shift
    HMODULE m = 0; char p[MAX_PATH]; const char *n; out[0] = 0;
    if (!GetModuleHandleExA(6, (const char *)a, &m) || !m) { _snprintf(out, 90, "%08X", a); return 0; }
    DWORD l = GetModuleFileNameA(m, p, MAX_PATH - 1); p[l < MAX_PATH ? l : MAX_PATH - 1] = 0; n = strrchr(p, '\\'); n = n ? n + 1 : p;
    if (m == GetModuleHandleA(0)) _snprintf(out, 90, "%.40s %08X", n, a - g_delta); else _snprintf(out, 90, "%.40s+%X", n, a - (u32)m);
    out[89] = 0; return 1;
}
static int code_at(u32 a) { MEMORY_BASIC_INFORMATION m; return a > 0x10000 && VirtualQuery((void *)a, &m, sizeof m) && m.State == MEM_COMMIT && (m.Protect & 0xF0) && !(m.Protect & PAGE_GUARD); }
static int after_call(u32 a) {                          // is the instruction before a call?
    const u8 *p = (const u8 *)a; if (!code_at(a - 7) || !code_at(a)) return 0;
    if (p[-5] == 0xE8) return 1; for (int k = 2; k <= 7; k++) if (p[-k] == 0xFF && (p[-k + 1] >> 3 & 7) == 2) return 1; return 0;
}
static void crash_text(void) {
    const EXCEPTION_RECORD *e = g_ep->ExceptionRecord; const CONTEXT *c = g_ep->ContextRecord; char t[100]; SYSTEMTIME st; GetLocalTime(&st); g_text_n = 0;
    note("Crash on %04d-%02d-%02d at %02d:%02d:%02d\r\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    place_name((u32)e->ExceptionAddress, t); note("error %08X in %s, thread %u\r\n", (u32)e->ExceptionCode, t, (u32)g_crash_thread);
    if (e->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && e->NumberParameters >= 2) note("tried to %s %08X\r\n", e->ExceptionInformation[0] == 0 ? "read" : e->ExceptionInformation[0] == 1 ? "write" : "run", (u32)e->ExceptionInformation[1]);
    note("eax %08X ebx %08X ecx %08X edx %08X esi %08X edi %08X ebp %08X esp %08X eip %08X\r\n", (u32)c->Eax, (u32)c->Ebx, (u32)c->Ecx, (u32)c->Edx, (u32)c->Esi, (u32)c->Edi, (u32)c->Ebp, (u32)c->Esp, (u32)c->Eip);
    MEMORY_BASIC_INFORMATION m; u32 free_ = 0, big = 0, a = 0x10000; while (VirtualQuery((void *)a, &m, sizeof m) && m.RegionSize) { if (m.State == MEM_FREE) { free_ += (u32)m.RegionSize >> 10; if ((u32)m.RegionSize > big) big = (u32)m.RegionSize; } u32 b = (u32)m.BaseAddress + (u32)m.RegionSize; if (b <= a) break; a = b; }
    note("memory free %u MB, largest piece %u MB\r\ncalled from (newest first; some may be left over):\r\n", free_ >> 10, big >> 20);
    u32 sp = (u32)c->Esp & ~3u; int n = 0;
    if (VirtualQuery((void *)sp, &m, sizeof m) && m.State == MEM_COMMIT) { u32 end = (u32)m.BaseAddress + (u32)m.RegionSize; for (; sp + 4 <= end && n < 120; sp += 4) { u32 v = P32(sp, 0); if (after_call(v) && place_name(v, t)) { note("  %s\r\n", t); n++; } } }
}
static void crash_write(void) {
    char dir[MAX_PATH + 80], f[MAX_PATH + 160], g[MAX_PATH + 64]; SYSTEMTIME st; GetLocalTime(&st); DWORD w;
    _snprintf(dir, sizeof dir, "%smod_crash", g_dir); CreateDirectoryA(dir, 0);
    _snprintf(dir, sizeof dir, "%smod_crash\\%04d-%02d-%02d_%02d-%02d-%02d", g_dir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond); CreateDirectoryA(dir, 0);
    _snprintf(f, sizeof f, "%s\\crash.dmp", dir); HANDLE h = CreateFileA(f, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);     // first the complete one, it needs the least from the game
    if (h != INVALID_HANDLE_VALUE) {
        struct { DWORD thread; EXCEPTION_POINTERS *ep; BOOL client; } __attribute__((packed)) x = { g_crash_thread, g_ep, FALSE };
        HMODULE m = GetModuleHandleA("dbghelp.dll"); typedef BOOL (WINAPI *dump_t)(HANDLE, DWORD, HANDLE, int, void *, void *, void *); dump_t dump = m ? (dump_t)GetProcAddress(m, "MiniDumpWriteDump") : 0;
        if (dump && !dump(GetCurrentProcess(), GetCurrentProcessId(), h, 0x1060, &x, 0, 0)) dump(GetCurrentProcess(), GetCurrentProcessId(), h, 0, &x, 0, 0);
        CloseHandle(h);
    }
    static const char *const logs[] = { "dismemberment", "impact_sounds", "first_person", "shootdodge", "dual_pistols", "ragdoll", "mod_options" };
    for (int i = 0; i < 7; i++) { _snprintf(g, sizeof g, "%s%s.log", g_dir, logs[i]); _snprintf(f, sizeof f, "%s\\%s.log", dir, logs[i]); CopyFileA(g, f, FALSE); }
    crash_text(); _snprintf(f, sizeof f, "%s\\crash.txt", dir); h = CreateFileA(f, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (h != INVALID_HANDLE_VALUE) { WriteFile(h, g_text_, (DWORD)g_text_n, &w, 0); CloseHandle(h); }
}
static DWORD WINAPI crash_thread(void *unused) { (void)unused; WaitForSingleObject(g_crash_go, INFINITE); crash_write(); SetEvent(g_crash_done); return 0; }      // its own thread: the crashed one may have no room left
static void __cdecl hk_crash_box(EXCEPTION_POINTERS *ep) {
    static LONG once; if (ep && g_crash_go && !InterlockedExchange(&once, 1)) { g_ep = ep; g_crash_thread = GetCurrentThreadId(); SetEvent(g_crash_go); WaitForSingleObject(g_crash_done, 20000); }
    ((void (__cdecl *)(EXCEPTION_POINTERS *))ADDR(A_CRASH_BOX))(ep);
}
static void crash_start(void) {
    g_crash_go = CreateEventA(0, FALSE, FALSE, 0); g_crash_done = CreateEventA(0, FALSE, FALSE, 0);
    HANDLE t = g_crash_go && g_crash_done ? CreateThread(0, 0x40000, crash_thread, 0, 0, 0) : 0; if (t) CloseHandle(t); else g_crash_go = 0;
}

static int readable(const void *p, u32 n) {
    MEMORY_BASIC_INFORMATION m;
    if ((u32)p < 0x10000 || !VirtualQuery(p, &m, sizeof m)) return 0;
    if (m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
    return (u32)p + n <= (u32)m.BaseAddress + m.RegionSize;
}
static void redirect(u32 at, u8 op, u32 target) {
    u8 *p = (u8 *)ADDR(at); DWORD old;
    VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
    p[0] = op; *(u32 *)(p + 1) = target - ((u32)p + 5);
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static const struct { u32 at; u8 op; u32 was; void *now; } PLACE[] = {
    { 0x00918C26u, 0xE8, A_HUB_BUILD, (void *)hk_hub }, { 0x008E800Bu, 0xE9, A_HUB_BUILD, (void *)hk_hub_enter }, { 0x008E803Fu, 0xE9, A_HUB_BUILD, (void *)hk_hub_enter },
    { 0x00918BA3u, 0xE8, A_STATE, (void *)hk_hub_frame }, { 0x008E7F91u, 0xE8, A_STATE_POP, (void *)hk_hub_mouse_back },
    { 0x0090F704u, 0xE8, A_AUDIO_VALUES, (void *)hk_audio_open }, { 0x00915EABu, 0xE8, A_AUDIO_BUILD, (void *)hk_audio_build }, { 0x00915ECAu, 0xE8, A_AUDIO_MOUSE, (void *)hk_audio_mouse }, { 0x00901616u, 0xE8, A_AUDIO_ACTION, (void *)hk_audio_action }, { 0x00C10095u, 0xE8, A_CRASH_BOX, (void *)hk_crash_box } };
static const struct { u32 at; u8 mask, b[8]; } START[] = {     // how the functions begin that this mod calls
    { 0x008CBD10u, 0xFF, { 0x53,0x57,0xE8,0x99,0x4C,0xFD,0xFF,0x8B } },
    { 0x008CBE00u, 0x9F, { 0x51,0x8B,0x0D,0xA4,0x76,0x66,0x01,0x53 } },
    { 0x008B8FF0u, 0x9F, { 0x53,0x8B,0x1D,0x9C,0x76,0x66,0x01,0x55 } },
    { 0x008B9260u, 0x9F, { 0x53,0x8B,0x1D,0x9C,0x76,0x66,0x01,0x55 } },
    { 0x008B7DC0u, 0xFF, { 0x83,0xB9,0x9C,0x00,0x00,0x00,0x00,0x74 } },
    { 0x008CBA50u, 0xFF, { 0x81,0xEC,0x2C,0x01,0x00,0x00,0x32,0xC0 } },
    { 0x00704DB0u, 0xFF, { 0x8B,0x44,0x24,0x10,0x83,0xF8,0x01,0x72 } },
    { 0x008DD050u, 0xFF, { 0x8B,0x44,0x24,0x04,0x85,0xC0,0x74,0x33 } },
    { 0x006FB380u, 0xFF, { 0xE9,0xFB,0x9E,0xD6,0xFF,0xCC,0xCC,0xCC } },
    { 0x008F6C70u, 0xFF, { 0x83,0xEC,0x34,0x55,0x57,0x8B,0x3D,0xF8 } },
    { 0x007BFCF0u, 0xE7, { 0xA1,0xCC,0xCB,0x65,0x01,0x83,0xF8,0xFF } },
    { 0x007D87C0u, 0xE7, { 0xA1,0x24,0xE5,0x65,0x01,0x8B,0x0D,0x1C } },
    { 0x007D8870u, 0xE7, { 0xA1,0x24,0xE5,0x65,0x01,0x8B,0x0D,0x1C } },
    { 0x008E7A30u, 0xFF, { 0x81,0xEC,0x8C,0x01,0x00,0x00,0xA1,0x70 } },
    { 0x008E7900u, 0xCF, { 0x53,0xB8,0x49,0x1E,0xBF,0x02,0xBB,0x01 } },
    { 0x008D6F30u, 0xCF, { 0x80,0x3D,0x54,0x37,0xC0,0x02,0x01,0x75 } },
    { 0x009016E0u, 0xFF, { 0x81,0xEC,0x90,0x03,0x00,0x00,0xA1,0x70 } },
    { 0x009015D0u, 0xFF, { 0x55,0x8B,0xEC,0x83,0xE4,0xF0,0x83,0xEC } },
    { 0x009014C0u, 0xFF, { 0x8B,0x44,0x24,0x04,0x83,0xE8,0x00,0x0F } },
};
__declspec(dllexport) int __cdecl InstallHooks(u32 image) {
    static int done; if (done) return done; done = -1;
    g_delta = image - 0x400000u;
    for (u32 i = 0; i < sizeof PLACE / sizeof *PLACE; i++) { u8 *p = (u8 *)ADDR(PLACE[i].at); if (!readable(p, 5) || p[0] != PLACE[i].op || (u32)p + 5 + P32(p, 1) != ADDR(PLACE[i].was)) { logf_("the game's code at %08X is not what this mod expects - no Mod Options menu, game unchanged", PLACE[i].at); return done; } }
    for (u32 i = 0; i < sizeof START / sizeof *START; i++) { const u8 *p = (const u8 *)ADDR(START[i].at); int same = readable(p, 8); for (int k = 0; same && k < 8; k++) if ((START[i].mask >> k & 1) && p[k] != START[i].b[k]) same = 0; if (!same) { logf_("the game's function at %08X is not what this mod expects - no Mod Options menu, game unchanged", START[i].at); return done; } }
    for (u32 i = 0; i < sizeof PLACE / sizeof *PLACE; i++) redirect(PLACE[i].at, PLACE[i].op, (u32)PLACE[i].now);
    return done = 1;
}
__declspec(dllexport) void __cdecl ModOptionsStart(void) {
    static LONG once; if (InterlockedExchange(&once, 1)) return;
    char f[MAX_PATH + 32]; _snprintf(f, sizeof f, "%smod_options.log", g_dir); f[sizeof f - 1] = 0; g_log = fopen(f, "w");
    logf_("Mod options 1.2");
    if (InstallHooks((u32)GetModuleHandleA(0)) == 1) { crash_start(); logf_("ready"); }
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) {
    if (why == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        DWORD n = GetModuleFileNameA(h, g_dir, MAX_PATH);
        while (n && g_dir[n - 1] != '\\') n--;
        g_dir[n] = 0;
    }
    return TRUE;
}
