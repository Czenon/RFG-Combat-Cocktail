// Shootdodge for Red Faction Guerrilla Re-Mars-tered (single-player only).
// A dive in the direction of the movement keys. The leap itself is done by the game's own character physics: it gets a
// low jump and a fixed sideways speed. The body is laid flat by turning the finished skeleton around the hips, while the
// arms and the head keep pointing where the player aims. Nothing on disk is changed.
//
// The file has two roles. As shootdodge.dll it is the mod. When no other mod provides dinput8.dll, a copy with that name
// passes the game's input calls on to Windows and loads the separate mods that are there.
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <xaudio2.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <math.h>
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#define DRFLAC_API static
#include "dr_flac.h"
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#define DRMP3_API static
#include "dr_mp3.h"
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
typedef struct { float x, y, z; } v3;
typedef struct { float m[9]; v3 t; } Mat;             // rows: right, up, forward; then the position. A point p becomes p*m + t

// ---- addresses, for the image base 0x400000 ----
#define A_CALL_MOVE      0x00AE653Du  // player update: picks the movement animation (character in esi)
#define A_MOVE           0x00AD9970u
#define A_CALL_POSES     0x007EDF20u  // main loop: waits until all skeletons of this frame are done
#define A_POSES          0x00A07B70u
#define A_CALL_REQUESTS  0x00AE4C0Fu  // int collect(request*, int max, float dt): what every character wants from the physics
#define A_REQUESTS       0x00A52ED0u
#define A_RAISE_WEAPON   0x00A2EAE0u  // void human_raise_weapon(human*, bool on, int ms)
#define A_RAGDOLL        0x00AC9B00u  // bool human_ragdoll(human*, bool from the network, int who did it); starts with the pose of this moment and the speed at +0x270
#define A_EFFECT_FIND    0x007431F0u  // int effect_find(name)
#define A_EFFECT_PLAY    0x00747910u  // play effect(number, position, orientation, ...)
#define A_EFFECTS        0x02182E60u  // effect records, 0x58 bytes, sounds at +0x48 and +0x4C
#define A_CAM_MODE       0x01DE4B50u
#define A_CAM_RIGHT      0x01DE4BA0u
#define A_CAM_FORWARD    0x01DE4BB8u
#define A_STICK_X        0x01E25764u  // movement keys: right +, left -
#define A_STICK_Z        0x01E2576Cu  // forward +, back -
#define A_PHYSICS        0x02B82284u  // physics world; gravity vector at +0x10
#define A_FRAME_TIME     0x01519560u
#define A_TIME_DIVISOR   0x01519570u
#define A_PLAYER         0x03023874u
#define A_IS_MULTIPLAYER 0x02FEB588u
#define A_ANIM_ARRAY     0x039ACBD0u
#define ANIM_COUNT 356
#define ANIM_SIZE  0x410
#define MAX_BONES  64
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
static int cfg_enabled = 1, cfg_key = VK_XBUTTON2, cfg_lie = 350, cfg_slow = 1, cfg_slide = 450, cfg_lower = 0, cfg_dust = 1, cfg_up = 900, cfg_loud = 70, cfg_slow_sound = 1;
static float cfg_distance = 5, cfg_height = 0.7f;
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

// ---- the landing sound: a file next to rfg.exe, played on a thread of its own ----
static short *read_wav(const u8 *d, u32 size, u32 *ch, u32 *rate, u32 *frames) {    // PCM 8, 16, 24 bit or 32-bit float
    if (size < 44 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) return 0;
    u32 tag = 0, bits = 0; *ch = 0;
    for (u32 at = 12; at + 8 <= size; ) {
        u32 n = *(const u32 *)(d + at + 4), room = size - at - 8; const u8 *b = d + at + 8;
        if (n > room) n = room;                                                 // cut-off file: use what is there
        if (!memcmp(d + at, "fmt ", 4) && n >= 16) {
            tag = *(const uint16_t *)b; *ch = *(const uint16_t *)(b + 2); *rate = *(const u32 *)(b + 4); bits = *(const uint16_t *)(b + 14);
            if (tag == 0xFFFE && n >= 26) tag = *(const uint16_t *)(b + 24);
        } else if (!memcmp(d + at, "data", 4)) {
            u32 w = bits / 8; if (*ch < 1 || *ch > 2 || *rate < 1000 || *rate > 192000 || !((tag == 1 && (w == 1 || w == 2 || w == 3)) || (tag == 3 && w == 4))) return 0;
            u32 count = n / w / *ch * *ch; short *o = count ? malloc(count * 2) : 0; if (!o) return 0;
            for (u32 i = 0; i < count; i++, b += w) {
                if (w == 1) o[i] = (short)((b[0] - 128) * 256);
                else if (w == 2) o[i] = (short)(b[0] | b[1] << 8);
                else if (w == 3) o[i] = (short)(b[1] | b[2] << 8);
                else { float v = *(const float *)b; o[i] = v >= 1 ? 32767 : v <= -1 ? -32768 : (short)(v * 32767); }
            }
            *frames = count / *ch; return o;
        }
        at += 8 + n + (n & 1);
        if (n == room) break;
    }
    return 0;
}

static char g_land_name[100]; static short *g_land; static u32 g_land_frames, g_land_ch, g_land_rate; static HANDLE g_land_now;
static int land_load(void) {
    char f[MAX_PATH + 110]; _snprintf(f, sizeof f, "%s%s", g_dir, g_land_name); f[sizeof f - 1] = 0;
    HANDLE h = CreateFileA(f, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) { logf_("landing sound: %s was not found next to rfg.exe", g_land_name); return 0; }
    DWORD size = GetFileSize(h, 0), got = 0; void *data = size && size < 50000000 ? malloc(size) : 0; u32 ch = 0, rate = 0, n = 0; short *pcm = 0;
    if (data && ReadFile(h, data, size, &got, 0) && got == size) {                       // by content, not by name
        if (size > 4 && !memcmp(data, "RIFF", 4)) pcm = read_wav(data, size, &ch, &rate, &n);
        else if (size > 4 && !memcmp(data, "fLaC", 4)) { drflac_uint64 k = 0; pcm = drflac_open_memory_and_read_pcm_frames_s16(data, size, &ch, &rate, &k, 0); n = (u32)k; }
        else { drmp3_config q; memset(&q, 0, sizeof q); drmp3_uint64 k = 0; pcm = drmp3_open_memory_and_read_pcm_frames_s16(data, size, &q, &k, 0); ch = q.channels; rate = q.sampleRate; n = (u32)k; }
    }
    free(data); CloseHandle(h);
    if (!pcm || !n || ch < 1 || ch > 2 || rate < 8000 || rate > 192000 || n > rate * 30) { logf_("landing sound: cannot use %s (MP3, WAV or FLAC, mono or stereo, under 30 s)", g_land_name); return 0; }
    u32 from = 0, all = n * ch; while (from < all && pcm[from] < 900 && pcm[from] > -900) from++;       // silence before the thud would make it late
    from = from >= all ? 0 : from / ch; u32 lead = rate / 500; from = from > lead ? from - lead : 0;
    if (from) { n -= from; memmove(pcm, pcm + from * ch, n * ch * 2); for (u32 i = 0; i < lead && i < n; i++) for (u32 c = 0; c < ch; c++) pcm[i * ch + c] = (short)(pcm[i * ch + c] * (int)i / (int)lead); }
    g_land = pcm; g_land_frames = n; g_land_ch = ch; g_land_rate = rate; return 1;
}
static float sound_speed(void) { float d = F32(ADDR(A_TIME_DIVISOR), 0); return cfg_slow_sound && d > 1.0f && d <= 100.0f ? 1 / d : 1; }
static DWORD WINAPI land_thread(void *unused) {
    (void)unused; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL); CoInitializeEx(0, COINIT_MULTITHREADED);
    if (!land_load()) return 0;
    typedef HRESULT (WINAPI *create_t)(IXAudio2 **, UINT32, UINT32);
    HMODULE m = LoadLibraryA("xaudio2_9.dll"); if (!m) m = LoadLibraryA("xaudio2_8.dll");
    create_t create = m ? (create_t)GetProcAddress(m, "XAudio2Create") : 0; IXAudio2 *xa = 0; IXAudio2MasteringVoice *master = 0; IXAudio2SourceVoice *v = 0;
    WAVEFORMATEX f; memset(&f, 0, sizeof f); f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = (WORD)g_land_ch; f.nSamplesPerSec = g_land_rate; f.wBitsPerSample = 16; f.nBlockAlign = (WORD)(2 * g_land_ch); f.nAvgBytesPerSec = f.nSamplesPerSec * f.nBlockAlign;
    if (!create || FAILED(create(&xa, 0, 1)) || !xa || FAILED(IXAudio2_CreateMasteringVoice(xa, &master, 0, 0, 0, 0, 0, AudioCategory_GameEffects)) || FAILED(IXAudio2_CreateSourceVoice(xa, &v, &f, 0, 2.0f, 0, 0, 0)) || !v) { logf_("landing sound: XAudio2 is not available"); return 0; }
    IXAudio2SourceVoice_SetVolume(v, (float)cfg_loud * 0.02f, 0);
    logf_("landing sound: %s ready, %.2f s, volume %d", g_land_name, (float)g_land_frames / (float)g_land_rate, cfg_loud);
    float speed = 0; DWORD until = 0;
    for (;;) {
        int hit = WaitForSingleObject(g_land_now, (int)(until - GetTickCount()) > 0 ? 15 : INFINITE) == WAIT_OBJECT_0;
        float now = sound_speed(); if (hit || now != speed) IXAudio2SourceVoice_SetFrequencyRatio(v, speed = now, 0);     // slow motion slows it down as well
        if (!hit || cfg_loud <= 0) continue;
        IXAudio2SourceVoice_SetVolume(v, (float)cfg_loud * 0.02f, 0);
        XAUDIO2_BUFFER b; memset(&b, 0, sizeof b); b.Flags = XAUDIO2_END_OF_STREAM; b.AudioBytes = g_land_frames * g_land_ch * 2; b.pAudioData = (const BYTE *)g_land;
        IXAudio2SourceVoice_Stop(v, 0, 0); IXAudio2SourceVoice_FlushSourceBuffers(v); IXAudio2SourceVoice_SubmitSourceBuffer(v, &b, 0); IXAudio2SourceVoice_Start(v, 0, 0);
        until = GetTickCount() + 3000;
    }
}
static void land_sound(void) { if (g_land_now) SetEvent(g_land_now); }
static void land_start(void) {
    if (!g_land_name[0]) return;
    g_land_now = CreateEventA(0, 0, 0, 0); HANDLE t = g_land_now ? CreateThread(0, 0, land_thread, 0, 0, 0) : 0; if (t) CloseHandle(t);
}

// ---- the dive ----
enum { IDLE, AIR, DOWN, UP };
enum { TIP, STOMACH, SIDE, BACK };                      // ways to get up; TIP: just tilt upright (dive cut short, or an unknown skeleton)
static int g_phase, g_leap; static float g_time, g_total, g_speed, g_gravity, g_flat, g_sink; static u32 g_diver; static int g_rise, g_rise_side; static float g_rise_t, g_up_time = 1, g_keep = 1;   // flat, sink: 0 = upright, 1 = lying
static v3 g_way;                                        // direction of the dive in the world, level
static int g_can_fall, g_fall;                           // the game has the ragdoll function; the dive ended in the air
static int g_held;                                      // this mod switched slow motion on
static v3 vget(const void *p) { v3 v; memcpy(&v, p, 12); return v; }
static float smooth(float t) { return t <= 0 ? 0 : t >= 1 ? 1 : t * t * (3 - 2 * t); }
static int sane(const float *f, int n) { for (int i = 0; i < n; i++) if (!(f[i] > -1000 && f[i] < 1000)) return 0; return 1; }

static u8 *controller(u8 *p) { u8 *c = U8(p, 0xB0) == 1 ? (u8 *)P32(p, 0x9C) : 0; return (u32)c < 0x10000 ? 0 : c; }
static int on_ground(u8 *p) { u8 *c = controller(p); return c && (P32(c, 0x38) & 4); }
static const char *broken(u8 *p) {                      // reasons that also end a dive that is under way
    if (U8(ADDR(A_IS_MULTIPLAYER), 0)) return "multiplayer";
    if (!p || (u32)p < 0x10000 || !P32(p, 0x32C) || !controller(p)) return "no character";
    if (P32(p, 0xAC4) != 0xFFFFFFFFu) return "in a vehicle";
    if (P32(p, 0x2F4) != 0) return "jumping, falling, in cover, on a ladder or dead";
    u32 r = P32(p, 0x33C); if (r != 0 && r != 3) return "knocked down";
    return 0;
}
static const char *refused(u8 *p) {
    const char *why = broken(p); if (why) return why;
    if (P32(ADDR(A_CAM_MODE), 0) != 10) return "another camera is in use";
    if (P32(p, 0xDCC) & 0x88) return "the game has taken the controls";                  // disable_controls, script_controlled
    if (P32(p, 0x304) == 4 || P32(p, 0x304) == 5 || (P32(p, 0xB8) & 0x8000) || (P32(p, 0xB4) & 0x800000) || !on_ground(p)) return "not standing on the ground";
    if (P32(p, 0x2D4) != 0xFFFFFFFFu) return "busy with another movement";
    return 0;
}
static void slow_motion(int on) {
    if ((on && !cfg_slow) || on == g_held) return;
    static int looked; static int (__cdecl *other)(int);                                 // the Dismemberment mod has slow motion with sounds and picture effects
    if (!looked) { looked = 1; char f[MAX_PATH + 16]; _snprintf(f, sizeof f, "%sdinput8.dll", g_dir); f[sizeof f - 1] = 0; HMODULE m = GetModuleHandleA(f); other = m ? (int (__cdecl *)(int))GetProcAddress(m, "SlowMotionHold") : 0; }
    g_held = on;
    if (other && other(on)) return;
    F32(ADDR(A_TIME_DIVISOR), 0) = on ? 1 / 0.35f : 1.0f;
}
static void dive_start(u8 *p) {
    const float *f = (const float *)ADDR(A_CAM_FORWARD), *r = (const float *)ADDR(A_CAM_RIGHT);
    float x = F32(ADDR(A_STICK_X), 0), z = F32(ADDR(A_STICK_Z), 0);
    if (!(x * x + z * z > 0.04f && x * x + z * z < 4)) { x = 0; z = 1; }                 // no direction held: straight ahead
    float fl = sqrtf(f[0] * f[0] + f[2] * f[2]), rl = sqrtf(r[0] * r[0] + r[2] * r[2]); if (!(fl > 0.01f) || !(rl > 0.01f)) return;
    v3 d = { f[0] / fl * z + r[0] / rl * x, 0, f[2] / fl * z + r[2] / rl * x }; float l = sqrtf(d.x * d.x + d.z * d.z); if (!(l > 0.01f)) return;
    g_way.x = d.x / l; g_way.y = 0; g_way.z = d.z / l;
    u8 *w = (u8 *)P32(ADDR(A_PHYSICS), 0); g_gravity = (u32)w > 0x10000 ? -F32(w, 0x14) : 0; if (!(g_gravity > 1 && g_gravity < 60)) g_gravity = 9.8f;
    g_total = 2 * sqrtf(2 * cfg_height / g_gravity); g_speed = cfg_distance / g_total;
    g_phase = AIR; g_leap = 1; g_time = 0; g_diver = (u32)p;
    static int told; if (told < 40) { told++; logf_("dive %s%s%s: %.1f m/s for %.2f s", z > 0.3f ? "forward " : z < -0.3f ? "back " : "", x > 0.3f ? "right " : x < -0.3f ? "left " : "", told == 1 ? "(first)" : "", g_speed, g_total); }
    slow_motion(1);
}
static float fall_speed(float t) { float v = sqrtf(2 * g_gravity * cfg_height) - g_gravity * t; return v < -15 ? -15 : v; }     // up +, down -
static float slide_speed(void) { float k = cfg_slide > 0 ? 1 - g_time * 1000 / (float)cfg_slide : 0; return k > 0 ? g_speed * k : 0; }      // brakes evenly to a stop
static void dust(u8 *p, float ahead, int chips) {       // the puff and the stones of a sledgehammer hitting the ground, without its sound
    static int num[2] = { -2, -2 }; static const char *name[2] = { "wep_hammer_impact_dirt", "char_hammer_rock_chips_a" };
    if (num[0] == -2) { for (int k = 0; k < 2; k++) num[k] = ((int (__cdecl *)(const char *))ADDR(A_EFFECT_FIND))(name[k]); logf_("dust effects: %d %d", num[0], num[1]); }
    v3 at = vget(p + 4); at.x += g_way.x * ahead; at.y += 0.05f; at.z += g_way.z * ahead;
    float up[9] = { -g_way.z, 0, g_way.x, -g_way.x, 0, -g_way.z, 0, 1, 0 };              // these effects spray along "forward": straight up here
    for (int k = 0; k < 1 + chips; k++) {
        if (num[k] < 0) continue;
        u8 *rec = (u8 *)ADDR(A_EFFECTS) + (u32)num[k] * 0x58; u32 a = P32(rec, 0x48), b = P32(rec, 0x4C); P32(rec, 0x48) = P32(rec, 0x4C) = 0xFFFFFFFFu;
        ((u32 (__cdecl *)(int, const v3 *, const float *, int, int, int, int, float, int, int))ADDR(A_EFFECT_PLAY))(num[k], &at, up, 0, -1, -1, -1, 1.0f, 0, 0);
        P32(rec, 0x48) = a; P32(rec, 0x4C) = b;
    }
}
static int rig_ok(u8 *p); static float g_swing[4];     // how far each knee or elbow is swung out of the ground at the moment
static void choose_rise(u8 *p) {
    const float *o = (const float *)(p + 0x10); float x = g_way.x * o[0] + g_way.z * o[2], z = g_way.x * o[6] + g_way.z * o[8];
    g_rise = cfg_up < 200 || !rig_ok(p) ? TIP : z > 0.38f ? STOMACH : z < -0.38f ? BACK : SIDE; g_rise_side = x < 0 ? -1 : 1; memset(g_swing, 0, sizeof g_swing);
    static int told; if (told < 40) { told++; logf_("getting up: %s", g_rise == STOMACH ? "from the stomach" : g_rise == BACK ? "roll backwards" : g_rise == SIDE ? "from the side" : "simple"); }
}
static void dive_step(u8 *p) {                          // once a frame
    static int was_down; static float from_flat, from_sink, up_time, last_y; static int stuck, slid, letting_go; static float lost;
    float dt = F32(ADDR(A_FRAME_TIME), 0); if (!(dt >= 0 && dt < 0.25f)) dt = 0;
    int down = (GetAsyncKeyState(cfg_key) & 0x8000) != 0;
    if (cfg_enabled && down && !was_down && g_phase == IDLE && game_in_front()) { const char *why = refused(p); if (!why) dive_start(p); else { static int told; if (told < 40) { told++; logf_("no dive: %s", why); } } }
    was_down = down;
    if (g_phase == IDLE) return;
    const char *why = (u32)p != g_diver ? "no character" : broken(p);
    if (why && g_phase != UP) { logf_("dive ended: %s", why); from_flat = g_flat; from_sink = g_sink; up_time = 0.25f; g_phase = UP; g_rise = TIP; g_time = 0; slow_motion(0); }
    if ((u32)p != g_diver) { g_phase = IDLE; g_flat = g_sink = 0; return; }
    if (P32(p, 0x33C) == 1) { g_phase = IDLE; g_flat = g_sink = 0; return; }              // a ragdoll now (explosion, ragdoll key): it goes on from the pose he had, nothing to add
    if (!g_leap) g_time += dt;
    float y = F32(p, 8), sank = last_y - y; last_y = y;
    if (g_phase == AIR) {
        // landed: the physics says so, or he should be falling but is not
        if (g_time < 0.5f * g_total) stuck = 0; else if (dt > 0 && fall_speed(g_time) < -1) stuck = sank < 0.25f * -fall_speed(g_time) * dt ? stuck + 1 : 0;
        g_flat = smooth(g_time / (0.45f * g_total)); g_sink = smooth((g_time / g_total - 0.25f) / 0.75f);
        if (g_time > 0.35f * g_total && (on_ground(p) || stuck >= 3)) { static int told; if (told < 40) { told++; logf_("landed after %.2f s%s", g_time, on_ground(p) ? "" : " (stopped falling)"); } g_phase = DOWN; g_time = 0; slid = 0; slow_motion(0); land_sound(); if (cfg_dust) dust(p, 0.3f, 1); }
        else if (g_time > 1.7f * g_total) {
            if (g_can_fall && !g_fall) g_fall = 1;       // after this frame's pose is made: see fall_down
            else { g_fall = 0; logf_("still in the air: the game takes over"); from_flat = g_flat; from_sink = g_sink; up_time = 0.4f; g_phase = UP; g_rise = TIP; g_time = 0; slow_motion(0); }
        }
    } else if (g_phase == DOWN) {
        g_flat += (1 - g_flat) * (1 - expf(-dt * 18)); g_sink += (1 - g_sink) * (1 - expf(-dt * 18));
        if (cfg_dust > 1 && !slid && g_time * 1000 > 0.35f * (float)cfg_slide && cfg_slide > 100) { slid = 1; dust(p, 0, 0); }
        if (g_time * 1000 > (float)(cfg_lie + cfg_slide)) { from_flat = g_flat; from_sink = g_sink; g_phase = UP; g_time = 0; choose_rise(p); up_time = g_up_time = g_rise == TIP ? 0.6f : (float)cfg_up / 1000 * (g_rise == BACK ? 1.15f : 1); lost = 0; letting_go = 0; g_keep = 1; g_rise_t = 0; }
    } else if (g_rise != TIP) {
        // no ground for a while, knocked down, into a car and so on: let go of the pose quickly
        lost = on_ground(p) ? 0 : lost + dt; if (lost > 0.2f || why) letting_go = 1;
        g_rise_t = g_time / up_time; g_flat = g_sink = 1; if (letting_go) g_keep -= dt / 0.2f;
        if (g_rise_t >= 1 || g_keep <= 0) { g_phase = IDLE; g_flat = g_sink = 0; }
    } else {
        float k = smooth(g_time / up_time); g_flat = from_flat * (1 - k); g_sink = from_sink * (1 - smooth(g_time / up_time * 1.25f));
        if (g_time >= up_time) { g_phase = IDLE; g_flat = g_sink = 0; }
    }
}
static int still(void) { return g_phase == AIR || g_phase == DOWN || (g_phase == UP && (g_rise == TIP ? g_flat > 0.45f : g_rise_t < 0.85f && g_keep >= 1)); }      // the keys do not move him
static void __cdecl before_move(void) {
    u8 *p = (u8 *)P32(ADDR(A_PLAYER), 0);
    if (!still() || (u32)p != g_diver || broken(p)) return;
    P32(p, 0x2F8) = 0; F32(p, 0x28C) = 0;               // no running on the spot while lying in the air
    ((void (__cdecl *)(u8 *, int, int))ADDR(A_RAISE_WEAPON))(p, 1, 0);
}
typedef struct { u8 *who; v3 velocity; float jump; u32 flags; } Request;
static int __cdecl my_requests(Request *q, int max, float dt) {
    int n = ((int (__cdecl *)(Request *, int, float))ADDR(A_REQUESTS))(q, max, dt);
    if (!still()) return n;
    for (int i = 0; i < n && i < max; i++) {
        if ((u32)q[i].who != g_diver || !(q[i].flags & 1)) continue;
        if (broken(q[i].who)) break;
        float v = g_phase == AIR ? g_speed : g_phase == DOWN ? slide_speed() : 0, t = g_time + (g_leap ? 0 : dt);
        q[i].velocity.x = g_way.x * v; q[i].velocity.z = g_way.z * v;
        if (g_phase == UP && g_rise == BACK) {              // the hips roll over the shoulders: 1.05 m backwards
            const float *o = (const float *)(q[i].who + 0x10); float k = (g_rise_t - 0.14f) / 0.50f; v = k > 0 && k < 1 ? -1.05f * 6 * k * (1 - k) / (0.50f * g_up_time) : 0;
            q[i].velocity.x = o[6] * v; q[i].velocity.z = o[8] * v;
        }
        // the game's routine takes this speed as it is, up and down included, so the arc is worked out here
        static float drop; if (g_phase == AIR || on_ground(q[i].who)) drop = 0; else drop -= g_gravity * dt;
        q[i].velocity.y = g_phase == AIR ? (g_leap ? 0 : fall_speed(t)) : drop;
        q[i].jump = g_leap ? cfg_height : 0; g_leap = 0;
        q[i].flags = (q[i].flags & ~0x28u) | 4;         // exactly this speed; no falling animation
        break;
    }
    return n;
}

// ---- the pose ----
static const u32 C_PELVIS = 0x64B77A2Fu, C_SPINE2 = 0xB1A2F96Eu, C_NECK = 0x01BE48ABu, C_HEAD = 0x01A64824u, C_ARM[2] = { 0x2C8EA1BDu, 0x2B0EA1BDu },
                 C_THIGH[2] = { 0x35A68F63u, 0x35A68E83u }, C_CALF[2] = { 0x2C8A0B7Du, 0xAC8A0B7Au }, C_FOOT[2] = { 0x2C9EEBAFu, 0xAC9EEBA8u };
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

typedef struct { float m[9]; v3 pivot, moved; } Part;   // a point p becomes (p - pivot)*m + moved
static v3 part_xf(const Part *q, v3 p) { p.x -= q->pivot.x; p.y -= q->pivot.y; p.z -= q->pivot.z; p = xf(p, q->m); p.x += q->moved.x; p.y += q->moved.y; p.z += q->moved.z; return p; }

// ---- getting up ----
// A row of poses between lying and whatever the game's own animation shows. Each is made from the height and tilt of the
// hips and chest and from the places of hands and feet; in between, bones and places are blended along smooth curves.
typedef struct { float x, y, z, w; } Quat;
static const u32 C_SPINE = 0x72c68be5u, C_SPINE1 = 0xb1a2f96du, C_LIMB[4][3] = {      // left arm, right arm, left leg, right leg
    { 0x888ed23bu, 0xfefd378bu, 0x2ca60bffu }, { 0xf08ed23bu, 0x1efd378au, 0xaca60bf8u },
    { 0x35a68f63u, 0x2c8a0b7du, 0x2c9eebafu }, { 0x35a68e83u, 0xac8a0b7au, 0xac9eeba8u } };
typedef struct {
    float t, hips, lift, chest, head, lean;     // moment 0..1, height of the hips, forward tilt of hips, chest and head and sideways lean, degrees
    v3 hand[2], foot[2];                        // left, right; from the point on the ground below the hips
    float toes[2], planted[2], gun;             // foot tilt; 1 = where the animation has that foot; tilt of the hands
} Key;
enum { KEYS = 5 };
static const Key RISE_STOMACH[] = {
    { 0.20f, 0.14f,  88,  74,  45, 0, { { -0.36f, 0.12f, 0.40f }, { 0.36f, 0.15f, 0.40f } }, { { -0.16f, 0.16f, -0.78f }, { 0.16f, 0.16f, -0.72f } }, { 80, 80 }, { 0, 0 }, 0 },     // hands beside the chest
    { 0.40f, 0.49f,  78,  66,  72, 0, { { -0.33f, 0.10f, 0.50f }, { 0.33f, 0.14f, 0.50f } }, { { -0.14f, 0.15f, -0.52f }, { 0.15f, 0.16f, -0.36f } }, { 75, 70 }, { 0, 0 }, 0 },     // on hands and knees
    { 0.58f, 0.64f,  72,  96, 112, 0, { { -0.31f, 0.20f, 0.44f }, { 0.31f, 0.24f, 0.44f } }, { { -0.14f, 0.15f, -0.30f }, { 0.14f, 0.16f,  0.00f } }, { 60,  0 }, { 0, 1 }, 0 },     // hips up, one foot forward
    { 0.77f, 0.81f,  34,  58,  70, 0, { { -0.34f, 0.60f, 0.38f }, { 0.32f, 0.66f, 0.42f } }, { { -0.14f, 0.15f, -0.05f }, { 0.14f, 0.16f,  0.00f } }, {  0,  0 }, { 1, 1 }, 0 } };  // unrolling the back
static const Key RISE_SIDE[] = {               // for a dive to the right; mirrored for the left
    { 0.22f, 0.24f,  18,  24,  18, 58, { { 0.10f, 0.30f, 0.42f }, { 0.55f, 0.13f, 0.22f } }, { { -0.42f, 0.18f, -0.02f }, { -0.36f, 0.13f, -0.22f } }, { 10, 45 }, { 0, 0 }, 0 },    // knees in, hand on the ground
    { 0.42f, 0.48f,  38,  48,  38, 26, { { -0.05f, 0.42f, 0.44f }, { 0.44f, 0.12f, 0.30f } }, { { -0.14f, 0.15f, 0.00f }, { -0.02f, 0.15f, -0.36f } }, { 0, 70 }, { 1, 0 }, 0 },      // on one knee
    { 0.62f, 0.60f,  46,  66,  60,  8, { { -0.24f, 0.52f, 0.46f }, { 0.34f, 0.40f, 0.42f } }, { { -0.14f, 0.15f, 0.00f }, { 0.12f, 0.15f, -0.18f } }, { 0, 35 }, { 1, 0 }, 0 },
    { 0.80f, 0.83f,  24,  38,  36,  0, { { -0.30f, 0.80f, 0.42f }, { 0.32f, 0.80f, 0.42f } }, { { -0.14f, 0.15f, 0.00f }, { 0.14f, 0.15f,  0.00f } }, { 0, 0 }, { 1, 1 }, 0 } };
static const Key RISE_BACK[] = {
    { 0.18f, 0.20f, -118,  -88,  -62, 0, { { -0.30f, 0.42f, -0.30f }, { 0.30f, 0.42f, -0.30f } }, { { -0.12f, 0.66f, 0.22f }, { 0.12f, 0.62f, 0.26f } }, { -70, -70 }, { 0, 0 }, -88 },     // knees to the chest
    { 0.40f, 0.68f, -190, -152, -104, 0, { { -0.36f, 0.12f, -0.34f }, { 0.36f, 0.16f, -0.34f } }, { { -0.12f, 0.72f, -0.52f }, { 0.12f, 0.66f, -0.56f } }, { -170, -170 }, { 0, 0 }, -120 }, // over the shoulders
    { 0.60f, 0.52f, -284, -262, -250, 0, { { -0.33f, 0.12f, 0.46f }, { 0.33f, 0.18f, 0.46f } }, { { -0.14f, 0.15f, 0.00f }, { 0.14f, 0.15f, 0.00f } }, { 0, 0 }, { 1, 1 }, 0 },          // feet down, squatting
    { 0.79f, 0.80f, -326, -304, -296, 0, { { -0.34f, 0.62f, 0.40f }, { 0.32f, 0.66f, 0.42f } }, { { -0.14f, 0.15f, 0.00f }, { 0.14f, 0.15f, 0.00f } }, { 0, 0 }, { 1, 1 }, 0 } };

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
static void tilt(float *m, float forward, float sideways) {            // degrees; first forward, then to the right
    v3 x = { 1, 0, 0 }, z = { 0, 0, -1 }; float a[9], b[9]; turn(a, x, forward * 0.0174533f); turn(b, z, sideways * 0.0174533f); mul(m, a, b);
}
static void frame(float *m, v3 u, v3 h) { v3 w = cross(u, h); memcpy(m, &u, 12); memcpy(m + 3, &h, 12); memcpy(m + 6, &w, 12); }
static void aim_bone(float *out, v3 bu, v3 bh, v3 u, v3 h) {           // the rotation that takes one direction and hinge to another
    float a[9], b[9], t[9]; bh = unit(add(bh, bu, -dot(bh, bu))); h = unit(add(h, u, -dot(h, u))); frame(a, bu, bh); frame(b, u, h); transpose(t, a); mul(out, t, b);
}
static void swing(float *m, v3 from, v3 to) {                          // the smallest turn that takes one direction to another
    v3 a = cross(from, to); float s = len(a), c = dot(from, to);
    if (s < 1e-5f) { memset(m, 0, 36); m[0] = m[4] = m[8] = 1; return; }
    a.x /= s; a.y /= s; a.z /= s; turn(m, a, atan2f(s, c));
}
typedef struct { int up[MAX_BONES], order[MAX_BONES], count, pel, bend[5], limb[4][3]; } Tree;     // bend: spine, spine1, chest, neck, head
static int tree_get(const Anim *a, Tree *t) {
    int at[MAX_BONES]; u8 in[MAX_BONES]; memset(in, 0, sizeof in); for (int r = 0; r < MAX_BONES; r++) at[r] = -1;
    for (int i = 0; i < a->n; i++) { int r = rig_of(a, i); if (r >= 0) at[r] = i; }
    if ((t->pel = find(a, C_PELVIS)) < 0) return 0;
    const u32 b[5] = { C_SPINE, C_SPINE1, C_SPINE2, C_NECK, C_HEAD };
    for (int k = 0; k < 5; k++) if ((t->bend[k] = find(a, b[k])) < 0) return 0;
    for (int k = 0; k < 4; k++) for (int j = 0; j < 3; j++) if ((t->limb[k][j] = find(a, C_LIMB[k][j])) < 0) return 0;
    for (int i = 0; i < a->n; i++) { t->up[i] = -1; int r = rig_of(a, i); if (r < 0) continue; for (int g = 0; g < MAX_BONES && (r = parent(a, r)) >= 0; g++) if (at[r] >= 0) { t->up[i] = at[r]; break; } }
    t->count = 0; t->order[t->count++] = t->pel; in[t->pel] = 1;        // the hips and all that hangs on them, parents first
    for (int k = 0; k < t->count; k++) for (int i = 0; i < a->n; i++) if (!in[i] && t->up[i] == t->order[k]) { in[i] = 1; t->order[t->count++] = i; }
    for (int k = 0; k < 5; k++) if (!in[t->bend[k]]) return 0;
    for (int k = 0; k < 4; k++) for (int j = 0; j < 3; j++) if (!in[t->limb[k][j]]) return 0;
    return 1;
}
static int rig_ok(u8 *p) { Anim a; Tree t; return anim_get(P32(P32(p, 0x32C), 0), &a) && tree_get(&a, &t); }
typedef struct { float t; v3 hips, end[4]; Quat turned[4], q[MAX_BONES]; v3 off[MAX_BONES]; } Pose;   // turned: hands and feet in the world; q: each bone against the one it hangs on
static void pose_from(Pose *o, float t, const Mat *m, const Tree *r) {
    o->t = t; o->hips = m[r->pel].t; for (int k = 0; k < 4; k++) { o->end[k] = m[r->limb[k][2]].t; o->turned[k] = to_quat(m[r->limb[k][2]].m); }
    for (int j = 0; j < r->count; j++) { int i = r->order[j]; float inv[9], l[9]; if (!j) { o->q[i] = to_quat(m[i].m); continue; } transpose(inv, m[r->up[i]].m); mul(l, m[i].m, inv); o->q[i] = to_quat(l); o->off[i] = xf(sub(m[i].t, m[r->up[i]].t), inv); }
}
// puts the bones of the tree in place, from their turns and their distances to the bones they hang on
static void place(Mat *m, const v3 *off, const Tree *r, const float (*local)[9], v3 hips) {
    for (int j = 0; j < r->count; j++) {
        int i = r->order[j], u = r->up[i]; if (!j) { memcpy(m[i].m, local[i], 36); m[i].t = hips; continue; }
        mul(m[i].m, local[i], m[u].m); m[i].t = add(m[u].t, xf(off[i], m[u].m), 1);
    }
}
static void set_world(float (*local)[9], int i, const float *world, const float *above) { float inv[9]; transpose(inv, above); mul(local[i], world, inv); }
static void key_pose(Pose *o, const Key *key, int side, const Mat *was, const Anim *a, const Tree *r) {
    static float local[MAX_BONES][9]; static v3 off[MAX_BONES]; static Mat m[MAX_BONES]; float w[9], prev[9]; Key k = *key;
    if (side < 0) {                                    // mirror
        for (int j = 0; j < 2; j++) { k.hand[j] = key->hand[1 - j]; k.foot[j] = key->foot[1 - j]; k.toes[j] = key->toes[1 - j]; k.planted[j] = key->planted[1 - j]; k.hand[j].x *= -1; k.foot[j].x *= -1; }
        k.lean = -k.lean;
    }
    for (int j = 0; j < r->count; j++) { int i = r->order[j]; float inv[9]; if (!j) { memcpy(local[i], was[i].m, 36); continue; } transpose(inv, was[r->up[i]].m); mul(local[i], was[i].m, inv); off[i] = xf(sub(was[i].t, was[r->up[i]].t), inv); }
    tilt(prev, k.lift, k.lean); memcpy(local[r->pel], prev, 36);
    for (int j = 0; j < 5; j++) {
        float f = j < 3 ? (float)(j + 1) / 3 : 1, h = j < 3 ? k.lift + (k.chest - k.lift) * f : j == 3 ? (k.chest + k.head) / 2 : k.head;
        tilt(w, h, k.lean * (j < 3 ? 1 - 0.25f * f : j == 3 ? 0.6f : 0.4f)); set_world(local, r->bend[j], w, prev); memcpy(prev, w, 36);
    }
    v3 hips = { was[r->pel].t.x, k.hips - (float)cfg_lower * 0.01f * bound(1 - (k.hips - 0.14f) * 4, 0, 1), was[r->pel].t.z }; place(m, off, r, local, hips);
    for (int g = 0; g < 4; g++) {
        int leg = g >= 2, s = g & 1, i0 = r->limb[g][0], i1 = r->limb[g][1], i2 = r->limb[g][2]; float sx = s ? 1.0f : -1.0f;
        v3 goal = add(hips, leg ? k.foot[s] : k.hand[s], 1); goal.y -= hips.y;
        if (leg && k.planted[s] > 0) goal = was[i2].t;
        v3 b0 = bind(a, rig_of(a, i0)), b1 = bind(a, rig_of(a, i1)), b2 = bind(a, rig_of(a, i2)), bu = unit(sub(b1, b0)), bv = unit(sub(b2, b1));
        // knees point to where the hips face, elbows out, back and up
        v3 knee = { sx * 0.25f, 0, 1 }, elbow = { sx * 0.9f, 0.1f, -0.7f }, bp = { 0, 0, leg ? 1.0f : -1.0f }, pole = leg ? xf(knee, m[r->pel].m) : xf(elbow, m[r->bend[2]].m); if (!leg && pole.y < 0) pole.y = 0;
        if (leg && k.planted[s] > 0) { v3 ahead = { sx * 0.25f, 0.5f, 1 }; pole = ahead; }
        v3 bh = unit(cross(bu, bp)), at = m[i0].t, d = sub(goal, at); float l1 = len(sub(was[i1].t, was[i0].t)), l2 = len(sub(was[i2].t, was[i1].t)), l = bound(len(d), fabsf(l1 - l2) + 0.03f, (l1 + l2) * 0.985f); d = unit(d);
        pole = add(pole, d, -dot(pole, d)); if (len(pole) < 0.05f) { v3 f = { 0, 1, 0.3f }; pole = add(f, d, -dot(f, d)); } pole = unit(pole);
        float c = bound((l1 * l1 + l * l - l2 * l2) / (2 * l1 * l), -1, 1), e = sqrtf(1 - c * c); v3 mid = add(add(at, d, l1 * c), pole, l1 * e), end = add(at, d, l), h = unit(cross(d, pole));
        if (leg == 0 && mid.y < 0.08f) mid.y = 0.08f;
        aim_bone(w, bu, bh, unit(sub(mid, at)), h); set_world(local, i0, w, m[r->up[i0]].m); place(m, off, r, local, hips);
        aim_bone(w, bv, bh, unit(sub(end, m[i1].t)), h); set_world(local, i1, w, m[r->up[i1]].m); place(m, off, r, local, hips);
        float x[9]; tilt(x, leg ? k.toes[s] : k.gun, 0); mul(w, was[i2].m, x); set_world(local, i2, w, m[r->up[i2]].m); place(m, off, r, local, hips);
    }
    pose_from(o, k.t, m, r);
}
static void near_quat(Quat *q, const Quat *to) { if (q->x * to->x + q->y * to->y + q->z * to->z + q->w * to->w < 0) { q->x = -q->x; q->y = -q->y; q->z = -q->z; q->w = -q->w; } }
static void rise(Mat *now, const Mat *was, const Anim *a, const Tree *r) {     // now: lying; becomes the pose for this moment
    static Pose key[KEYS + 1]; const Key *set = g_rise == STOMACH ? RISE_STOMACH : g_rise == SIDE ? RISE_SIDE : RISE_BACK; int n = KEYS + 1;
    pose_from(&key[0], 0, now, r); for (int k = 1; k < KEYS; k++) key_pose(&key[k], &set[k - 1], g_rise == SIDE ? g_rise_side : 1, was, a, r); pose_from(&key[KEYS], 1, was, r);
    for (int k = 1; k < n; k++) for (int g = 0; g < 4; g++) near_quat(&key[k].turned[g], &key[k - 1].turned[g]);
    for (int k = 1; k < n; k++) for (int j = 0; j < r->count; j++) near_quat(&key[k].q[r->order[j]], &key[k - 1].q[r->order[j]]);
    float t = bound(g_rise_t, 0, 1); int s = 0; while (s < n - 2 && t > key[s + 1].t) s++;
    const Pose *q[4] = { &key[s ? s - 1 : 0], &key[s], &key[s + 1], &key[s + 2 < n ? s + 2 : n - 1] };
    // a cubic curve through the poses that starts and ends at rest; as weights of the four poses around this moment
    float span = q[2]->t - q[1]->t, u = (t - q[1]->t) / span, u2 = u * u, u3 = u2 * u, c[4] = { 0, 2 * u3 - 3 * u2 + 1, 3 * u2 - 2 * u3, 0 };
    if (s > 0) { float m = 0.8f * (u3 - 2 * u2 + u) * span / (q[2]->t - q[0]->t); c[2] += m; c[0] -= m; }
    if (s + 2 < n) { float m = 0.8f * (u3 - u2) * span / (q[3]->t - q[1]->t); c[3] += m; c[1] -= m; }
    static float local[MAX_BONES][9]; static v3 off[MAX_BONES]; v3 hips = { 0, 0, 0 }, end[4]; memset(end, 0, sizeof end); float go = 1 - smooth(1 - g_keep);
    for (int k = 0; k < 4; k++) { hips = add(hips, q[k]->hips, c[k]); for (int g = 0; g < 4; g++) end[g] = add(end[g], q[k]->end[g], c[k]); }
    hips = add(was[r->pel].t, sub(hips, was[r->pel].t), go);
    for (int j = 0; j < r->count; j++) {
        int i = r->order[j]; float v[4] = { 0, 0, 0, 0 }; for (int k = 0; k < 4; k++) for (int e = 0; e < 4; e++) v[e] += c[k] * (&q[k]->q[i].x)[e];
        const Quat *z = &key[KEYS].q[i]; float same = v[0] * z->x + v[1] * z->y + v[2] * z->z + v[3] * z->w < 0 ? -1.0f : 1.0f; if (go < 1) for (int e = 0; e < 4; e++) v[e] = v[e] * go + (&z->x)[e] * same * (1 - go);
        from_quat(local[i], v);
        if (j) { v3 o = { 0, 0, 0 }; for (int k = 0; k < 4; k++) o = add(o, q[k]->off[i], c[k]); off[i] = add(key[KEYS].off[i], sub(o, key[KEYS].off[i]), go); }
    }
    place(now, off, r, local, hips);
    // nothing may sink into the ground on the way (at both ends the pose stays as it is)
    float care = smooth(t / 0.12f) * smooth((1 - t) / 0.2f) * go, low = 0; const float room[5] = { 0, 0.09f, 0.10f, 0.08f, 0.12f };
    for (int k = 1; k < 5; k++) { float d = room[k] - now[r->bend[k]].t.y; if (d > low) low = d; }
    if (low > 0) { hips.y += low * care; place(now, off, r, local, hips); }
    for (int g = 0; g < 4; g++) {                       // hands and feet to their places
        int i0 = r->limb[g][0], i1 = r->limb[g][1], i2 = r->limb[g][2]; v3 goal = add(was[i2].t, sub(end[g], was[i2].t), go), S = now[i0].t, M = now[i1].t, E = now[i2].t; float keep[9], w[9], x[9], v[4] = { 0, 0, 0, 0 };
        for (int k = 0; k < 4; k++) for (int e = 0; e < 4; e++) v[e] += c[k] * (&q[k]->turned[g].x)[e];
        const Quat *z = &key[KEYS].turned[g]; float same = v[0] * z->x + v[1] * z->y + v[2] * z->z + v[3] * z->w < 0 ? -1.0f : 1.0f; for (int e = 0; e < 4; e++) v[e] = v[e] * go + (&z->x)[e] * same * (1 - go);
        from_quat(keep, v);
        if (g >= 2) { v3 toe = { 0, -0.154f, 0.143f }; toe = xf(toe, keep); float d = 0.01f - toe.y - goal.y; if (d > 0) goal.y += d * care; } else if (goal.y < 0.08f) goal.y += (0.08f - goal.y) * care;
        float l1 = len(sub(M, S)), l2 = len(sub(E, M)), most = (l1 + l2) * 0.997f, had = len(sub(E, S)), l = bound(len(sub(goal, S)), fabsf(l1 - l2) + 0.02f, had > most ? had : most);
        v3 hinge = cross(sub(M, S), sub(E, M)); if (len(hinge) > 0.002f && l1 > 0.05f && l2 > 0.05f) {
            hinge = unit(hinge); float now_a = acosf(bound(dot(unit(sub(M, S)), unit(sub(E, M))), -1, 1)), to_a = acosf(bound((l * l - l1 * l1 - l2 * l2) / (2 * l1 * l2), -1, 1));
            turn(x, hinge, to_a - now_a); mul(w, now[i1].m, x); set_world(local, i1, w, now[r->up[i1]].m); place(now, off, r, local, hips); E = now[i2].t;
        }
        swing(x, unit(sub(E, S)), unit(sub(goal, S))); mul(w, now[i0].m, x); set_world(local, i0, w, now[r->up[i0]].m); place(now, off, r, local, hips);
        // a knee or an elbow under the ground swings out to the side until it is above it
        S = now[i0].t; M = now[i1].t; v3 line = unit(sub(now[i2].t, S)), foot_ = add(S, line, dot(sub(M, S), line)), out = sub(M, foot_), up_ = { 0, 1, 0 }; float R = len(out); up_ = add(up_, line, -line.y);
        float rise_ = len(up_), want = 0.07f - foot_.y, have = M.y - foot_.y, ang = 0, most_ = 10 * bound(F32(ADDR(A_FRAME_TIME), 0), 0, 0.1f);
        if (R > 0.03f && rise_ > 0.1f && have < want) {
            up_ = unit(up_); v3 to = cross(line, up_); float sx = g & 1 ? 1.0f : -1.0f, b = bound((have + (want - have) * care) / (R * rise_), -1, 1), oside = dot(out, to), side_ = fabsf(oside) > 0.02f ? (oside > 0 ? 1.0f : -1.0f) : (to.x * sx > 0 ? 1.0f : -1.0f);
            v3 aim = { up_.x * b + to.x * side_ * sqrtf(1 - b * b), up_.y * b + to.y * side_ * sqrtf(1 - b * b), up_.z * b + to.z * side_ * sqrtf(1 - b * b) };
            ang = atan2f(dot(cross(unit(out), aim), line), dot(unit(out), aim));
        }
        g_swing[g] += bound(ang - g_swing[g], -most_, most_); ang = g_swing[g] * smooth((1 - t) / 0.2f) * go;
        if (fabsf(ang) > 0.001f && R > 0.01f) { turn(x, line, ang); mul(w, now[i0].m, x); set_world(local, i0, w, now[r->up[i0]].m); place(now, off, r, local, hips); }
        set_world(local, i2, keep, now[r->up[i2]].m); place(now, off, r, local, hips);
    }
}

static void lay_down(u8 *p) {
    Anim a; if (!anim_get(P32(P32(p, 0x32C), 0), &a)) return;
    int pel = find(&a, C_PELVIS), chest = find(&a, C_SPINE2), neck = find(&a, C_NECK); if (pel < 0 || chest < 0 || neck < 0) { static int told; if (!told++) logf_("unknown skeleton: the body stays upright"); return; }
    static Mat was[MAX_BONES]; memcpy(was, a.pose, (u32)a.n * 48);
    if (!sane((const float *)was, a.n * 12)) return;
    // the dive direction as the character sees it, and the axis that tips his head that way
    const float *o = (const float *)(p + 0x10); v3 d = { g_way.x * o[0] + g_way.z * o[2], 0, g_way.x * o[6] + g_way.z * o[8] };
    float l = sqrtf(d.x * d.x + d.z * d.z); if (!(l > 0.1f)) return;
    d.x /= l; d.z /= l; v3 axis = { d.z, 0, -d.x }, side = { 1, 0, 0 };
    float w = g_flat * (1.45f + 0.08f * g_sink);          // 83 degrees in the air, 88 on the ground
    Part body, up, arms, head;
    turn(body.m, axis, w); body.pivot = body.moved = was[pel].t;
    float across = d.x < 0 ? -d.x : d.x, back = d.z < 0 ? -d.z : 0, lying = 0.11f + 0.14f * across - (float)cfg_lower * 0.01f; if (body.moved.y > lying) body.moved.y -= (body.moved.y - lying) * g_sink;
    turn(up.m, axis, w * (0.92f + 0.04f * g_sink * (1 - back) - 0.2f * back)); up.pivot = was[chest].t; up.moved = part_xf(&body, up.pivot);       // the chest a little higher
    turn(head.m, axis, w * (0.35f + 0.1f * back)); head.pivot = was[neck].t; head.moved = part_xf(&up, head.pivot);
    turn(arms.m, axis, 0); arms.pivot = was[neck].t; arms.moved = head.moved; arms.moved.y += 0.08f * back * g_flat + (0.11f * (1 - back) - 0.06f * across) * g_sink;                      // arms and gun keep their aim
    int thigh[2], calf[2], foot[2]; for (int k = 0; k < 2; k++) { thigh[k] = find(&a, C_THIGH[k]); calf[k] = find(&a, C_CALF[k]); foot[k] = find(&a, C_FOOT[k]); }
    // legs: from whatever they were doing to nearly straight. Angles in radians: thigh forward +, knee bent +, toes pointed +
    float fwd = d.z, thigh_to[2], knee_to[2], toes = 0.6f;
    if (fwd > -0.3f) { thigh_to[0] = -0.05f; thigh_to[1] = 0.22f; knee_to[0] = 0.15f; knee_to[1] = 0.55f; }
    else { thigh_to[0] = 0.45f; thigh_to[1] = 0.25f; knee_to[0] = 0.55f; knee_to[1] = 0.3f; toes = 0.2f; }
    static Mat now[MAX_BONES]; static u8 done[MAX_BONES]; memset(done, 0, sizeof done); memcpy(now, was, (u32)a.n * 48);
    for (int k = 0; k < 2; k++) {
        if (thigh[k] < 0 || calf[k] < 0 || foot[k] < 0) continue;
        int chain[3] = { thigh[k], calf[k], foot[k] }, above = pel; float bend[3] = { -thigh_to[k], knee_to[k], toes }, above_m[9]; mul(above_m, was[pel].m, body.m); v3 above_t = part_xf(&body, was[pel].t);
        for (int j = 0; j < 3; j++) {
            int i = chain[j]; float inv[9], local[9], want[9]; transpose(inv, was[above].m); mul(local, was[i].m, inv); turn(want, side, bend[j]);
            for (int q = 0; q < 9; q++) local[q] += (want[q] - local[q]) * g_flat;
            straighten(local);
            v3 b1 = bind(&a, rig_of(&a, i)), b0 = bind(&a, rig_of(&a, above)), step = { b1.x - b0.x, b1.y - b0.y, b1.z - b0.z }, s = xf(step, above_m);
            now[i].t.x = above_t.x + s.x; now[i].t.y = above_t.y + s.y; now[i].t.z = above_t.z + s.z; mul(now[i].m, local, above_m); done[i] = 1;
            above = i; memcpy(above_m, now[i].m, 36); above_t = now[i].t;
        }
    }
    static Mat skin_was; Mat head_x = { { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, { 0, 0, 0 } }; int hb = find(&a, C_HEAD);
    for (int i = 0; i < a.n; i++) {
        int r = rig_of(&a, i), q = r; if (r < 0) continue;
        if (!done[i]) {
            const Part *part = 0; int leg = -1;             // which part of the body the bone hangs on
            for (int g = 0; q >= 0 && g < MAX_BONES && !part && leg < 0; g++, q = parent(&a, q)) {
                u32 c = a.crc[q];
                if (c == C_ARM[0] || c == C_ARM[1]) part = &arms; else if (c == C_NECK) part = &head; else if (c == C_SPINE2) part = &up; else if (c == C_PELVIS) part = &body;
                else for (int k = 0; k < 2; k++) if ((c == C_FOOT[k] && foot[k] >= 0 && done[foot[k]]) || (c == C_CALF[k] && calf[k] >= 0 && done[calf[k]]) || (c == C_THIGH[k] && thigh[k] >= 0 && done[thigh[k]])) leg = c == C_FOOT[k] ? foot[k] : c == C_CALF[k] ? calf[k] : thigh[k];
            }
            if (leg >= 0) { float inv[9], x[9]; transpose(inv, was[leg].m); mul(x, inv, now[leg].m); v3 s = { was[i].t.x - was[leg].t.x, was[i].t.y - was[leg].t.y, was[i].t.z - was[leg].t.z }; s = xf(s, x); now[i].t.x = now[leg].t.x + s.x; now[i].t.y = now[leg].t.y + s.y; now[i].t.z = now[leg].t.z + s.z; mul(now[i].m, was[i].m, x); }
            else if (part) { mul(now[i].m, was[i].m, part->m); now[i].t = part_xf(part, was[i].t); }
            else continue;                                 // root, camera and helpers stay
            done[i] = 1;
        }
    }
    Tree tree; if (g_phase == UP && g_rise != TIP && tree_get(&a, &tree)) rise(now, was, &a, &tree);
    for (int i = 0; i < a.n; i++) {
        if (rig_of(&a, i) < 0 || !done[i]) continue;
        // the matrices the renderer uses get the same extra movement
        float inv[9]; Mat x; transpose(inv, was[i].m); mul(x.m, inv, now[i].m); x.t = xf(was[i].t, x.m); x.t.x = now[i].t.x - x.t.x; x.t.y = now[i].t.y - x.t.y; x.t.z = now[i].t.z - x.t.z;
        skin_was = a.skin[i]; mul(a.skin[i].m, skin_was.m, x.m); v3 t = xf(skin_was.t, x.m); a.skin[i].t.x = t.x + x.t.x; a.skin[i].t.y = t.y + x.t.y; a.skin[i].t.z = t.z + x.t.z;
        a.pose[i] = now[i]; if (i == hb) head_x = x;
    }
    // a head that is a model of its own goes along, if it is where the body's head was
    Anim h; u32 hh = P32(p, 0xA8);
    if (hb >= 0 && U8(p, 0xB0) == 1 && hh != P32(P32(p, 0x32C), 0) && anim_get(hh, &h)) {
        int k = find(&h, C_HEAD); if (k < 0) return;
        v3 e = { h.pose[k].t.x - was[hb].t.x, h.pose[k].t.y - was[hb].t.y, h.pose[k].t.z - was[hb].t.z }; if (!(e.x * e.x + e.y * e.y + e.z * e.z < 0.01f)) return;
        for (int i = 0; i < h.n; i++) for (int j = 0; j < 2; j++) { Mat *m = j ? &h.skin[i] : &h.pose[i]; v3 t = xf(m->t, head_x.m); mul(m->m, m->m, head_x.m); m->t.x = t.x + head_x.t.x; m->t.y = t.y + head_x.t.y; m->t.z = t.z + head_x.t.z; }
    }
}
// The dive is over but there is no ground yet: he falls on as a ragdoll, from the pose and with the speed he has. The game
// lets him get up by itself once he has been lying on something for a moment.
static void fall_down(u8 *p) {
    v3 v = { g_way.x * g_speed, fall_speed(g_time), g_way.z * g_speed }, had = vget(p + 0x270); memcpy(p + 0x270, &v, 12);
    int ok = (((int (__cdecl *)(u8 *, int, int))ADDR(A_RAGDOLL))(p, 0, -1) & 0xFF) && P32(p, 0x33C) == 1;
    static int told; if (told < 40) { told++; logf_(ok ? "still in the air after %.2f s: falls on as a ragdoll, %.1f m/s down" : "still in the air after %.2f s: the game refused the ragdoll", g_time, -v.y); }
    if (!ok) { memcpy(p + 0x270, &had, 12); return; }     // g_fall stays set: the next frame tilts him upright instead
    g_fall = 0; g_phase = IDLE; g_flat = g_sink = 0; slow_motion(0);
}
static void __cdecl after_poses(void) {
    u8 *p = (u8 *)P32(ADDR(A_PLAYER), 0);
    if ((u32)p < 0x10000) { if (g_phase) { g_phase = IDLE; g_flat = g_sink = 0; slow_motion(0); } return; }
    dive_step(p);
    if (g_phase != AIR) g_fall = 0;
    if ((g_flat > 0 || g_sink > 0) && (P32(p, 0xB8) & 0x2000000)) lay_down(p);      // otherwise the skeleton was not made anew this frame: it is still lying
    if (g_fall) fall_down(p);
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
    static const u8 RAISE[] = { 0x56,0x8B,0x74,0x24,0x08,0x85,0xF6,0x74 };
    if (!calls(A_CALL_MOVE, A_MOVE) || !calls(A_CALL_POSES, A_POSES) || !calls(A_CALL_REQUESTS, A_REQUESTS) || !starts(A_RAISE_WEAPON, RAISE, sizeof RAISE)) { logf_("this version of the game is not the one this mod was made for - mod disabled, game unchanged"); return done; }
    static const u8 RAG[] = { 0x83,0xEC,0x0C,0x53,0x55,0x56,0x8B,0x74,0x24,0x1C,0x57,0x85,0xF6,0x74 }; g_can_fall = starts(A_RAGDOLL, RAG, sizeof RAG);
    g_pool = VirtualAlloc(0, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!g_pool) return done;
    u32 move = make_around(before_move, ADDR(A_MOVE), 0), poses = make_around(0, ADDR(A_POSES), after_poses);
    redirect(A_CALL_MOVE, 0xE8, move); redirect(A_CALL_POSES, 0xE8, poses); redirect(A_CALL_REQUESTS, 0xE8, (u32)my_requests);
    return done = 1;
}
static float number(const char *f, const char *key, const char *normal, float low, float high) {
    char t[32]; GetPrivateProfileStringA("Shootdodge", key, normal, t, sizeof t, f);
    float v = read_number(t); if (v < 0) v = read_number(normal);
    return v < low ? low : v > high ? high : v;
}
static int settings(char *f, char *t) {                  // f, t: room for a path and a word. Also while the game runs, when Mod Options changed something
    _snprintf(f, MAX_PATH + 32, "%sshootdodge.ini", g_dir); f[MAX_PATH + 31] = 0;
    cfg_enabled = number(f, "Enabled", "1", 0, 1) > 0;
    GetPrivateProfileStringA("Shootdodge", "Key", "Mouse5", t, 40, f); int key = key_code(t); if (key) cfg_key = key;
    cfg_distance = number(f, "Distance", "5", 1, 15); cfg_height = number(f, "Height", "0.7", 0.2f, 3); cfg_lie = (int)number(f, "LieMs", "350", 0, 5000); cfg_slow = number(f, "SlowMotion", "1", 0, 1) > 0;
    cfg_slide = (int)number(f, "SlideMs", "450", 0, 3000); cfg_lower = (int)number(f, "Lower", "0", 0, 40); cfg_dust = (int)number(f, "Dust", "1", 0, 2); cfg_up = (int)number(f, "GetUpMs", "900", 0, 3000);
    cfg_loud = (int)number(f, "LandVolume", "70", 0, 100);
    { char d[MAX_PATH + 32], s[10]; _snprintf(d, sizeof d, "%sdismemberment.ini", g_dir); d[sizeof d - 1] = 0; GetPrivateProfileStringA("SlowMotion", "SlowSounds", "1", s, sizeof s, d); cfg_slow_sound = s[0] != '0'; }
    return key;
}
__declspec(dllexport) void __cdecl ShootdodgeReload(void) { char f[MAX_PATH + 32], t[40]; settings(f, t); logf_("settings read again: enabled=%d, key %s, %.1f m, %.1f m high, slow motion %d", cfg_enabled, t, cfg_distance, cfg_height, cfg_slow); }
__declspec(dllexport) void __cdecl ShootdodgeStart(void) {
    static LONG once; if (InterlockedExchange(&once, 1)) return;
    char f[MAX_PATH + 32], t[40]; int key = settings(f, t);
    GetPrivateProfileStringA("Shootdodge", "LandSound", "land.mp3", g_land_name, sizeof g_land_name, f);
    if (number(f, "Log", "1", 0, 1) > 0) { _snprintf(f, sizeof f, "%sshootdodge.log", g_dir); f[sizeof f - 1] = 0; g_log = fopen(f, "w"); }
    logf_("Shootdodge 1.6, enabled=%d, key %s%s, %.1f m, %.1f m high, slow motion %d", cfg_enabled, key ? t : "Mouse5", key ? "" : " (the key in the .ini was not recognised)", cfg_distance, cfg_height, cfg_slow);
    if (InstallHooks((u32)GetModuleHandleA(0)) == 1) { logf_("ready"); land_start(); }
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
    if (!InterlockedExchange(&once, 1) && !lstrcmpiA(g_file, "dinput8.dll")) { load("impact_sounds.dll", "ImpactStart"); load("first_person.dll", "FirstPersonStart"); load("shootdodge.dll", "ShootdodgeStart"); load("mod_options.dll", "ModOptionsStart"); }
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
