// Impact sounds for Red Faction Guerrilla Re-Mars-tered (single-player only).
// Replaces the sounds of bullets and pellets hitting the ground, buildings, glass and metal with the files in the
// folder "impacts". The game gives every surface its own hit effect, and every effect a sound number: that number is
// taken away here, and a file is played instead, at the same place. Nothing on disk is changed.
//
// The file has two roles. As impact_sounds.dll it is the mod. When no other mod provides dinput8.dll, a copy with that
// name passes the game's input calls on to Windows and loads impact_sounds.dll.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <objbase.h>
#include <xaudio2.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#define DRFLAC_API static
#include "dr_flac.h"
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#define DRMP3_API static
#include "dr_mp3.h"
typedef uint8_t u8; typedef uint32_t u32;

// ---- addresses, for the image base 0x400000 ----
#define A_EFFECT_START   0x007458B0u  // start_effect(record, position, orientation, ...): every effect comes through here
#define A_EFFECTS        0x02182E60u  // effect records, 0x58 bytes: name at +0, sound number at +0x48
#define A_EFFECT_COUNT   0x02182DF0u
#define A_CAM_POS        0x01DE4B7Cu
#define A_CAM_RIGHT      0x01DE4BA0u
#define A_TIME_DIVISOR   0x01519570u  // 1 = normal, 2 = half speed
#define A_IS_MULTIPLAYER 0x02FEB588u
static u32 g_delta;
#define ADDR(a) ((u32)(a) + g_delta)
#define P32(p, o) (*(u32 *)((u8 *)(p) + (o)))
#define F32(p, o) (*(float *)((u8 *)(p) + (o)))
#define U8(p, o)  (*(u8 *)((u8 *)(p) + (o)))

static char g_dir[MAX_PATH], g_file[MAX_PATH];
static FILE *g_log; static int g_log_lines;
static void logf_(const char *f, ...) {
    if (!g_log || g_log_lines > 2000) return;
    g_log_lines++;
    va_list a; va_start(a, f); vfprintf(g_log, f, a); va_end(a);
    fputc('\n', g_log); fflush(g_log);
}

// ---- surfaces: the name in impact_sounds.ini, the word looked for in the file names, and the game's effects ----
#define N_SURF 11
typedef struct { const char *key, *word, *effects[5]; } Surface;
static const Surface SURF[N_SURF] = {
    { "Dirt",        "dirt",      { "wep_bullet_impact_dirt" } },
    { "Sand",        "dirt",      { "wep_bullet_impact_sand" } },
    { "Gravel",      "dirt",      { "wep_bullet_impact_gravel" } },
    { "Stone",       "dirt",      { "wep_bullet_impact_stone" } },
    { "Ice",         "dirt",      { "wep_bullet_impact_ice" } },
    { "Concrete",    "concrete",  { "wep_bullet_impact_concrete" } },
    { "Composite",   "composite", { "wep_bullet_impact_composite", "wep_bullet_impact_carbon" } },
    { "Plastic",     "plastic",   { "wep_bullet_impact_plastic" } },
    { "Glass",       "glass",     { "wep_bullet_impact_glass_a" } },
    { "Metal",       "ricco",     { "wep_bullet_impact_steelthin", "wep_bullet_impact_steelsolid", "wep_bullet_impact_steelfence", "wep_bullet_impact_exit_steelsolid", "wep_bullet_impact_electric" } },
    { "Vehicles",    "ricco",     { "wep_bullet_impact_vehicle_steel" } } };
static int cfg_volume = 60, cfg_distance = 120, cfg_slow = 1, cfg_on = 1;
static char g_words[N_SURF][40]; static volatile LONG g_remap;           // the word for each surface; 1 = they were changed in the game

// ---- the sound files ----
#define MAX_FILES 96
#define VOICES 3
typedef struct { char name[64]; short *pcm; u32 frames, rate; float level; IXAudio2SourceVoice *voice[VOICES]; int next; } Clip;
static Clip g_clip[MAX_FILES]; static int g_clips;
typedef struct { int n, last; short clip[MAX_FILES]; DWORD burst; int in_burst; int told; } Set;
static Set g_set[N_SURF];
static volatile LONG g_ready;                              // sounds loaded: from now on the game's own are replaced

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

static int clip_load(Clip *c, const char *name) {
    char f[MAX_PATH + 100]; _snprintf(f, sizeof f, "%simpacts\\%s", g_dir, name); f[sizeof f - 1] = 0;
    HANDLE h = CreateFileA(f, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD size = GetFileSize(h, 0), got = 0; void *data = size && size < 50000000 ? malloc(size) : 0;
    u32 ch = 0, rate = 0, n = 0; short *pcm = 0;
    if (data && ReadFile(h, data, size, &got, 0) && got == size) {
        u32 l = (u32)strlen(name);
        if (!lstrcmpiA(name + l - 4, ".wav")) pcm = read_wav(data, size, &ch, &rate, &n);
        else if (!lstrcmpiA(name + l - 4, ".mp3")) { drmp3_config q; memset(&q, 0, sizeof q); drmp3_uint64 k = 0; pcm = drmp3_open_memory_and_read_pcm_frames_s16(data, size, &q, &k, 0); ch = q.channels; rate = q.sampleRate; n = (u32)k; }
        else { drflac_uint64 k = 0; pcm = drflac_open_memory_and_read_pcm_frames_s16(data, size, &ch, &rate, &k, 0); n = (u32)k; }
    }
    free(data); CloseHandle(h);
    if (!pcm || !n || n > 48000 * 30 || ch < 1 || ch > 2 || rate < 8000 || rate > 192000) { logf_("cannot use impacts\\%s (FLAC, WAV or MP3, mono or stereo, under 30 s)", name); return 0; }
    if (ch == 2) for (u32 i = 0; i < n; i++) pcm[i] = (short)((pcm[2 * i] + pcm[2 * i + 1]) / 2);      // one channel: it gets its place in the world
    u32 from = 0; while (from < n && pcm[from] < 900 && pcm[from] > -900) from++;                        // silence before the hit would sound late
    u32 lead = rate / 500; from = from == n ? 0 : from > lead ? from - lead : 0;
    if (from) { n -= from; memmove(pcm, pcm + from, n * 2); for (u32 i = 0; i < lead && i < n; i++) pcm[i] = (short)(pcm[i] * (int)i / (int)lead); }
    float best = 0, sum = 0; u32 w = rate / 20;                                                            // loudest twentieth of a second, so all files end up about as loud
    for (u32 i = 0; i < n; i++) { float v = (float)pcm[i] / 32768.0f; sum += v * v; if (i >= w) { float o = (float)pcm[i - w] / 32768.0f; sum -= o * o; } if (sum > best) best = sum; }
    best = __builtin_sqrtf(best / (float)w); float level = best > 0.0001f ? 0.3f / best : 1;
    if (level < 0.4f) level = 0.4f;
    if (level > 1.6f) level = 1.6f;
    c->pcm = pcm; c->frames = n; c->rate = rate; c->level = level; lstrcpynA(c->name, name, sizeof c->name);
    return 1;
}
static int has_word(const char *name, const char *word) {
    u32 n = (u32)strlen(word); if (!n) return 0;
    for (; *name; name++) { u32 i = 0; while (i < n && name[i] && (name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]) == (word[i] >= 'A' && word[i] <= 'Z' ? word[i] + 32 : word[i])) i++; if (i == n) return 1; }
    return 0;
}
static void sets_build(char words[N_SURF][40]);
static void files_load(char words[N_SURF][40]) {      // first those that are in use, then the rest: the surfaces can be changed in the game
  for (int pass = 0; pass < 2; pass++) {
    char f[MAX_PATH + 20]; _snprintf(f, sizeof f, "%simpacts\\*", g_dir); f[sizeof f - 1] = 0;
    WIN32_FIND_DATAA d; HANDLE h = FindFirstFileA(f, &d);
    if (h == INVALID_HANDLE_VALUE) { logf_("the folder \"impacts\" was not found"); return; }
    do {
        u32 l = (u32)strlen(d.cFileName); int wanted = 0;
        if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || l < 6 || l > 60) continue;
        if (lstrcmpiA(d.cFileName + l - 5, ".flac") && lstrcmpiA(d.cFileName + l - 4, ".wav") && lstrcmpiA(d.cFileName + l - 4, ".mp3")) continue;
        for (int s = 0; s < N_SURF; s++) wanted |= has_word(d.cFileName, words[s]);
        if ((wanted == 0) != pass || g_clips >= MAX_FILES || !clip_load(&g_clip[g_clips], d.cFileName)) continue;
        g_clips++;
    } while (FindNextFileA(h, &d));
    FindClose(h);
  }
    sets_build(words);
}
static void sets_build(char words[N_SURF][40]) {
    for (int s = 0; s < N_SURF; s++) { g_set[s].n = 0; for (int i = 0; i < g_clips; i++) if (has_word(g_clip[i].name, words[s])) g_set[s].clip[g_set[s].n++] = (short)i; }
    for (int s = 0; s < N_SURF; s++) { g_set[s].last = -1; if (g_set[s].n) logf_("%-10s %d sounds (\"%s\")", SURF[s].key, g_set[s].n, words[s]); else logf_("%-10s the game's own sound%s%s%s", SURF[s].key, words[s][0] ? " (no file with \"" : "", words[s], words[s][0] ? "\" in its name)" : ""); }
}

// ---- playing, on a thread of its own ----
typedef struct { short clip; float left, right, pitch; } Play;
static Play g_queue[64]; static u32 g_put, g_take;
static CRITICAL_SECTION g_lock; static HANDLE g_wake; static u32 g_channels = 2;
static float game_speed(void) { float d = F32(ADDR(A_TIME_DIVISOR), 0); return cfg_slow && d > 1.0f && d <= 100.0f ? 1 / d : 1; }
static int audio_open(void) {
    typedef HRESULT (WINAPI *create_t)(IXAudio2 **, UINT32, UINT32);
    HMODULE m = LoadLibraryA("xaudio2_9.dll"); if (!m) m = LoadLibraryA("xaudio2_8.dll");
    create_t create = m ? (create_t)GetProcAddress(m, "XAudio2Create") : 0; IXAudio2 *xa = 0; IXAudio2MasteringVoice *master = 0;
    if (!create || FAILED(create(&xa, 0, 1)) || !xa || FAILED(IXAudio2_CreateMasteringVoice(xa, &master, 0, 0, 0, 0, 0, AudioCategory_GameEffects))) return 0;
    XAUDIO2_VOICE_DETAILS v; memset(&v, 0, sizeof v); IXAudio2MasteringVoice_GetVoiceDetails(master, &v);
    g_channels = v.InputChannels >= 1 && v.InputChannels <= 16 ? v.InputChannels : 2;
    for (int i = 0; i < g_clips; i++) for (int k = 0; k < VOICES; k++) {
        WAVEFORMATEX f; memset(&f, 0, sizeof f); f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = 1; f.nSamplesPerSec = g_clip[i].rate; f.wBitsPerSample = 16; f.nBlockAlign = 2; f.nAvgBytesPerSec = f.nSamplesPerSec * 2;
        if (FAILED(IXAudio2_CreateSourceVoice(xa, &g_clip[i].voice[k], &f, 0, 2.0f, 0, 0, 0))) return 0;
    }
    return 1;
}
static DWORD WINAPI sound_thread(void *words) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    CoInitializeEx(0, COINIT_MULTITHREADED);
    files_load((char (*)[40])words);
    if (!g_clips) { logf_("no sounds to play: the game keeps its own"); return 0; }
    if (!audio_open()) { logf_("XAudio2 is not available: the game keeps its own sounds"); return 0; }
    logf_("%d files ready", g_clips);
    InterlockedExchange(&g_ready, 1);
    float speed = 1;
    for (;;) {
        WaitForSingleObject(g_wake, 50);
        float now = game_speed();
        if (now != speed) { speed = now; for (int i = 0; i < g_clips; i++) for (int k = 0; k < VOICES; k++) IXAudio2SourceVoice_SetFrequencyRatio(g_clip[i].voice[k], speed, 0); }      // slow motion switched
        for (;;) {
            Play p; EnterCriticalSection(&g_lock); int any = g_take != g_put; if (any) p = g_queue[g_take++ & 63]; LeaveCriticalSection(&g_lock);
            if (!any) break;
            Clip *c = &g_clip[p.clip]; IXAudio2SourceVoice *v = c->voice[c->next]; c->next = (c->next + 1) % VOICES;
            XAUDIO2_BUFFER b; memset(&b, 0, sizeof b); b.Flags = XAUDIO2_END_OF_STREAM; b.AudioBytes = c->frames * 2; b.pAudioData = (const BYTE *)c->pcm;
            float m[16] = { p.left, p.right }; if (g_channels == 1) m[0] = (p.left + p.right) * 0.7f;
            IXAudio2SourceVoice_Stop(v, 0, 0); IXAudio2SourceVoice_FlushSourceBuffers(v);
            IXAudio2SourceVoice_SetOutputMatrix(v, 0, 1, g_channels, m, 0); IXAudio2SourceVoice_SetFrequencyRatio(v, p.pitch * speed, 0);
            IXAudio2SourceVoice_SubmitSourceBuffer(v, &b, 0); IXAudio2SourceVoice_Start(v, 0, 0);
        }
    }
}

// ---- the game's effects ----
#define MAX_REC 1500
static signed char g_rec_surf[MAX_REC]; static u32 g_rec_sound[MAX_REC]; static u32 g_scanned; static int g_muted;
static void records_scan(void) {                           // which records belong to which surface; runs again if the game adds records
    u32 n = P32(ADDR(A_EFFECT_COUNT), 0); if (n > MAX_REC) n = MAX_REC;
    for (u32 i = g_scanned > n ? 0 : g_scanned; i < n; i++) {
        const char *name = (const char *)ADDR(A_EFFECTS) + i * 0x58; g_rec_surf[i] = -1;
        for (int s = 0; s < N_SURF; s++) for (int k = 0; k < 5 && SURF[s].effects[k]; k++) if (!strcmp(name, SURF[s].effects[k])) g_rec_surf[i] = (signed char)s;
        if (g_rec_surf[i] >= 0) { g_rec_sound[i] = P32(name, 0x48); if (!g_set[g_rec_surf[i]].n) g_rec_surf[i] = -1; else if (g_muted) P32(name, 0x48) = 0xFFFFFFFFu; }
    }
    g_scanned = n;
}
static void records_mute(int on) {
    for (u32 i = 0; i < g_scanned; i++) if (g_rec_surf[i] >= 0) P32(ADDR(A_EFFECTS) + i * 0x58, 0x48) = on ? 0xFFFFFFFFu : g_rec_sound[i];
    g_muted = on;
}
static u32 g_seed = 0x7654321; static u32 rnd(void) { g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5; return g_seed; }
static float fsqrt(float v) { return __builtin_sqrtf(v); }
static void impact(int s, const float *at) {
    Set *q = &g_set[s]; const float *cam = (const float *)ADDR(A_CAM_POS), *right = (const float *)ADDR(A_CAM_RIGHT);
    float x = at[0] - cam[0], y = at[1] - cam[1], z = at[2] - cam[2], d = fsqrt(x * x + y * y + z * z);
    if (!(d < (float)cfg_distance)) return;
    DWORD now = GetTickCount(); if (now - q->burst > 30) { q->burst = now; q->in_burst = 0; }
    if (q->in_burst >= 3) return;                                          // a whole shotgun blast: three are plenty
    int k = (int)(rnd() % (u32)q->n); if (k == q->last && q->n > 1) k = (k + 1 + (int)(rnd() % (u32)(q->n - 1))) % q->n;
    q->last = k; Clip *c = &g_clip[q->clip[k]];
    float near2 = d / 12, fade = 1 - d / (float)cfg_distance, g = (float)cfg_volume * 0.01f * c->level / fsqrt(1 + near2 * near2) * (fade < 0.25f ? fade * 4 : 1);
    if (q->in_burst++) g *= 0.6f;
    float side = d > 0.01f ? (x * right[0] + y * right[1] + z * right[2]) / d : 0; if (side > 1) side = 1;
    if (side < -1) side = -1;
    side *= d < 2 ? d * 0.4f : 0.8f;                                       // never entirely in one ear
    Play p = { q->clip[k], g * fsqrt((1 - side) * 0.5f) * 1.2f, g * fsqrt((1 + side) * 0.5f) * 1.2f, 0.95f + (float)(rnd() & 1023) * 0.0001f };
    EnterCriticalSection(&g_lock); if (g_put - g_take < 64) g_queue[g_put++ & 63] = p; LeaveCriticalSection(&g_lock);
    SetEvent(g_wake);
    if (q->told < 3) { q->told++; logf_("%s hit %.0f m away: %s", SURF[s].key, d, c->name); }
}
static void __cdecl on_effect(u8 *self, u32 *args) {      // args: record, position, orientation ...
    (void)self;
    if (!g_ready) return;
    int on = cfg_on && !U8(ADDR(A_IS_MULTIPLAYER), 0);
    if (InterlockedExchange(&g_remap, 0)) { records_mute(0); sets_build(g_words); g_scanned = 0; }       // the game gets its sounds back, then everything anew
    if (g_scanned != P32(ADDR(A_EFFECT_COUNT), 0)) records_scan();
    if (on != g_muted) records_mute(on);
    u32 off = args[0] - ADDR(A_EFFECTS), i = off / 0x58;
    if (!on || !args[0] || !args[1] || i >= g_scanned || off % 0x58 || g_rec_surf[i] < 0) return;
    u32 *sound = &P32(args[0], 0x48); if (*sound != 0xFFFFFFFFu) { g_rec_sound[i] = *sound; *sound = 0xFFFFFFFFu; }      // the game has loaded its table again
    impact(g_rec_surf[i], (const float *)args[1]);
}

// ---- hook installation ----
static int readable(const void *p, u32 n) {
    MEMORY_BASIC_INFORMATION m;
    if ((u32)p < 0x10000 || !VirtualQuery(p, &m, sizeof m)) return 0;
    if (m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
    return (u32)p + n <= (u32)m.BaseAddress + m.RegionSize;
}


static u8 *g_pool; static u32 g_pool_at;
static u8 *emit(const void *p, u32 n) { u8 *d = g_pool + g_pool_at; memcpy(d, p, n); g_pool_at += n; return d; }
static void emit_rel(u8 op, u32 target) { u8 *d = g_pool + g_pool_at; d[0] = op; *(u32 *)(d + 1) = target - ((u32)d + 5); g_pool_at += 5; }
typedef struct { u32 at; int stolen; const u8 *expect; int n; } Site;
static const u8 E1[] = { 0x83,0xEC,0x20,0x80,0x3D };
static const Site S_EFFECT = { A_EFFECT_START, 10, E1, 5 };
static u32 make_original(const Site *s) {              // run the overwritten instructions, then continue in the game
    u32 e = (u32)g_pool + g_pool_at;
    emit((void *)ADDR(s->at), s->stolen);
    emit_rel(0xE9, ADDR(s->at) + s->stolen);
    return e;
}
static void sse(int restore) {                          // keep xmm0-7: the game's compiler relies on some surviving
    static const u8 down[] = { 0x81, 0xEC, 0x80, 0, 0, 0 }, up[] = { 0x81, 0xC4, 0x80, 0, 0, 0 };
    if (!restore) emit(down, 6);
    for (int i = 0; i < 8; i++) { u8 m[] = { 0x0F, restore ? 0x10 : 0x11, (u8)(0x44 | i << 3), 0x24, (u8)(i * 16) }; emit(m, 5); }
    if (restore) emit(up, 6);
}
static u32 make_observer(const Site *s, void *fn) {    // call fn(ecx, &args), keep every register, then run the original
    u32 e = (u32)g_pool + g_pool_at;
    static const u8 a[] = { 0x9C, 0x60, 0xFC,            // pushfd; pushad; cld
                            0x8D, 0x44, 0x24, 0x28 },    // lea eax,[esp+0x28]  -> first argument
                    b[] = { 0x50, 0x51 };                // push eax; push ecx
    static const u8 y[] = { 0x83, 0xC4, 0x08 }, z[] = { 0x61, 0x9D };
    emit(a, sizeof a); sse(0); emit(b, sizeof b); emit_rel(0xE8, (u32)fn); emit(y, sizeof y); sse(1); emit(z, sizeof z);
    make_original(s);
    return e;
}
static void patch(const Site *s, u32 target) {
    u8 *p = (u8 *)ADDR(s->at); DWORD old;
    VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
    p[0] = 0xE9; *(u32 *)(p + 1) = target - ((u32)p + 5);
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

__declspec(dllexport) int __cdecl InstallHooks(u32 image) {
    static int done; if (done) return done; done = -1;
    g_delta = image - 0x400000u;
    if (!readable((void *)ADDR(A_EFFECT_START), 16) || memcmp((void *)ADDR(A_EFFECT_START), E1, sizeof E1)) { logf_("this version of the game is not the one this mod was made for - mod disabled, game unchanged"); return done; }
    g_pool = VirtualAlloc(0, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!g_pool) return done;
    InitializeCriticalSection(&g_lock);
    patch(&S_EFFECT, make_observer(&S_EFFECT, on_effect));
    return done = 1;
}
static int settings(char *f) {                           // f: room for a path. Also while the game runs, when Mod Options changed something
    static char words[N_SURF][40]; int changed = 0;
    _snprintf(f, MAX_PATH + 32, "%simpact_sounds.ini", g_dir); f[MAX_PATH + 31] = 0;
    cfg_on = (int)GetPrivateProfileIntA("ImpactSounds", "Enabled", 1, f) != 0;
    int v = (int)GetPrivateProfileIntA("ImpactSounds", "Volume", 60, f), d = (int)GetPrivateProfileIntA("ImpactSounds", "Distance", 120, f); cfg_slow = (int)GetPrivateProfileIntA("ImpactSounds", "SlowMotion", 1, f);
    cfg_volume = v > 200 ? 200 : v < 0 ? 0 : v; cfg_distance = d < 5 ? 5 : d;
    for (int s = 0; s < N_SURF; s++) { GetPrivateProfileStringA("Surfaces", SURF[s].key, SURF[s].word, words[s], sizeof words[s], f); if (!lstrcmpiA(words[s], "original")) words[s][0] = 0; if (lstrcmpiA(words[s], g_words[s])) { changed = 1; lstrcpynA(g_words[s], words[s], sizeof g_words[s]); } }
    return changed;
}
__declspec(dllexport) void __cdecl ImpactReload(void) {
    char f[MAX_PATH + 32]; if (settings(f)) InterlockedExchange(&g_remap, 1);
    logf_("settings read again: enabled=%d volume=%d%% distance=%d m", cfg_on, cfg_volume, cfg_distance);
}
__declspec(dllexport) void __cdecl ImpactStart(void) {
    static LONG once; if (InterlockedExchange(&once, 1)) return;
    char f[MAX_PATH + 32]; settings(f);
    if (GetPrivateProfileIntA("ImpactSounds", "Log", 1, f)) { _snprintf(f, sizeof f, "%simpact_sounds.log", g_dir); f[sizeof f - 1] = 0; g_log = fopen(f, "w"); }
    logf_("Impact sounds 1.1, enabled=%d volume=%d%% distance=%d m", cfg_on, cfg_volume, cfg_distance);
    g_seed ^= GetTickCount(); g_wake = CreateEventA(0, FALSE, FALSE, 0);
    if (g_wake && InstallHooks((u32)GetModuleHandleA(0)) == 1) { HANDLE t = CreateThread(0, 0, sound_thread, g_words, 0, 0); if (t) CloseHandle(t); }
}

// ---- the dinput8.dll role ----
static HMODULE real(void) {
    static HMODULE h;
    if (!h) { char p[MAX_PATH + 16]; UINT n = GetSystemDirectoryA(p, MAX_PATH); if (n && n < MAX_PATH) { lstrcatA(p, "\\dinput8.dll"); h = LoadLibraryA(p); } }
    return h;
}
HRESULT WINAPI My_DirectInput8Create(HINSTANCE i, DWORD v, const void *riid, void **out, void *outer) {
    static LONG once;
    if (!InterlockedExchange(&once, 1)) {
        char f[MAX_PATH + 32]; _snprintf(f, sizeof f, "%simpact_sounds.dll", g_dir); f[sizeof f - 1] = 0;
        HMODULE m = lstrcmpiA(g_file, "impact_sounds.dll") ? LoadLibraryA(f) : 0; void (__cdecl *go)(void) = m ? (void (__cdecl *)(void))GetProcAddress(m, "ImpactStart") : 0;
        if (go) go();
        _snprintf(f, sizeof f, "%smod_options.dll", g_dir); f[sizeof f - 1] = 0;
        m = m ? LoadLibraryA(f) : 0; go = m ? (void (__cdecl *)(void))GetProcAddress(m, "ModOptionsStart") : 0;
        if (go) go();
    }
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
