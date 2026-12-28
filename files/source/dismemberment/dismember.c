// Dismemberment for Red Faction Guerrilla Re-Mars-tered (single-player only).
// Also plays hit and kill sounds when the player shoots EDF soldiers.
// Also toggles slow motion with a key, through the time scale the engine already has.
// Also throws a real 3D casing out of the pistol, the assault rifle, the shotgun and the Peacekeeper with every shot, with a sound when it lands.
// Loaded as dinput8.dll. The game's real dinput8.dll is loaded and used for input.
//
// How it works: when a hit kills a soldier, the limb that was hit is remembered. From then on, the bone
// matrices the game hands to its renderer are copied, and the lost limb's bones are shrunk into the joint.
// The lost limb is drawn again on its own, through the game's own character drawing code, and is a real
// rigid body in the game's own physics world, on the same collision layer as the game's corpses.
// Nothing on disk and none of the game's own animation or physics data is changed.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <mmsystem.h>
#include <objbase.h>
#include <xaudio2.h>
#include <d3d11.h>
#include <d3dcompiler.h>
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

typedef struct { float x, y, z; } v3;
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;

// ---- addresses, for the image base 0x400000 ----
#define A_APPLY_DAMAGE   0x00ACED70u  // float human_apply_damage(hp, attacker, dmg, type, weapon_info, obj, bool, ?)
#define A_BULLET_HIT     0x00AD37B0u  // human::bullet_hit(attacker, dmg, hit_info, ...)
#define A_MELEE_HIT      0x00AD2A10u  // human::melee_hit(attacker, dmg, dir, hit_pos, ...)
#define A_GRINDER_HIT    0x00AD7650u  // grinder disc collision, ecx = disc
#define A_GET_SKIN       0x00C925D0u  // matrix43* get_skin_matrices(anim_handle), used by the renderer
#define A_DRAW_BODY      0x0080B9A0u  // character_instance::render(pos, orient, bbox_min, bbox_max, lod, skip_bones)
#define A_CI_DESTROY     0x007FBA30u  // character_instance_destroy(ci)
#define A_PLAYER_FRAME   0x00AD5A80u  // player::do_frame, once per simulated frame
#define A_RI_CREATE      0x00550D30u  // new skinned renderable, joins the scene by itself
#define A_RI_ALLOC       0x004D14B0u  // renderable::allocate_bones(n)
#define A_RI_BOUNDS      0x004E94E0u  // renderable::update_bounds
#define A_RI_POOL_FREE   0x015162E4u  // renderables left in the pool
#define A_BODY_INIT      0x008168F0u  // rigid body create info: defaults
#define A_BODY_CREATE    0x0083DBA0u  // int havok_body_create(info), -1 on failure
#define A_BODY_DESTROY   0x00823110u  // havok_body_destroy(handle, wake_neighbours, remove_from_world, 0)
#define A_BODY_GET       0x00829530u  // havok_body_get_pos_orient(handle, pos, orient)
#define A_BODY_LINVEL    0x008237E0u  // havok_body_set_linear_velocity(handle, vec)
#define A_BODY_ANGVEL    0x00823910u  // havok_body_set_angular_velocity(handle, vec)
#define A_BODY_TABLE     0x0276E980u  // body handle -> rigid body; linear velocity at +0x1B0
#define A_TRACE          0x00835A30u  // bool trace(query, results): the first thing between two points
#define A_TRACE_FREE     0x006758A0u  // ecx = results
#define A_TRACE_LAYER    0x0165FE84u
#define A_NOT_HUMAN      0x007439E0u  // the filter the game's own splatter uses: passes through people
#define A_DECAL_NEW      0x004BCBD0u  // ecx = 128 bytes: an empty decal
#define A_DECAL_KIND     0x007FBE00u  // (decal, kind)
#define A_DECAL_PUT      0x00748A60u  // (object, decal, 0.0, part, surface, -1)
#define A_BLOOD_CLOSE    0x02182828u  // kinds and how many: the splat with a pool in it
#define A_BLOOD_MEDIUM   0x02182830u  // the fine spray
#define A_BLOOD_ALLOWED  0x01663169u
#define A_MATERIAL_GET   0x004E9220u  // material *(number)
#define A_MATERIAL_NEW   0x004E8C90u  // an empty material
#define A_MATERIAL_DATA  0x004C2B50u  // (data), ecx = material
#define A_MATERIAL_ADD   0x00527BB0u  // number(material), -1 on failure
#define A_TEXTURE_GET    0x004F1E50u  // (&texture, number)
#define A_TEXTURE_ADD    0x0050DEC0u  // ecx = 16 bytes: a texture made while the game runs, gets a number
#define A_TEXTURE_VT     0x012C0A70u
#define A_BLOOD_SPLAT    0x0074B940u  // splatter(victim, attacker, pos, direction, always, damage_type): finds the surface itself
#define A_RAGDOLL_FILTER 0x0165FE28u  // collision layer of the game's ragdolls
#define A_PHYS_WORLD     0x02B82284u
#define A_PHYS_STEPPING  0x02B8220Au
#define A_HEAD_TABLE     0x030299D8u  // separate head models, 0x14 bytes each
#define A_TIMER_FRAME    0x005AD200u  // timer_frame(bool, float, float): measures the frame, then divides it by the time scale
#define A_TIME_DIVISOR   0x01519570u  // 1 = normal, 2 = half speed
#define A_FRAME_TIME     0x01519560u  // seconds, after scaling
#define A_CLOCK_MS       0x01CE8718u  // game clock in whole milliseconds, after scaling
#define A_CLOCK_STOPPED  0x01CE8734u
#define A_END_FRAME      0x00C70320u  // graphics::endFrame(system): clears all graphics state, then presents
#define A_PITCH_UPDATE   0x00C38A91u  // movss xmm0,[ecx+0x14]: speed of a playing sound, sent to XAudio2 on every update
#define A_PITCH_START    0x00C38CBDu  // movss xmm0,[esp+0x50]: speed of a sound that is about to start
#define A_AUDIO_TICK     0x00C39D70u  // sound_system_update(system, seconds): the seconds only drive fades
#define A_WEAPON_FIRE    0x00BEB270u  // weapon::fire(aim), once per shot; ecx = weapon
#define A_MESH_LOAD      0x00809710u  // static_mesh *(name, model data, size, vertex data, size): sets up a model from memory
#define A_MI_CREATE      0x0054BD80u  // new static model instance, joins the scene by itself
#define A_MI_POOL_FREE   0x01514E38u  // static model instances left in the pool
#define A_MOVED          0x007C28F0u  // tells the scene that an instance has moved
#define A_FX_LOAD        0x00CB87D0u  // effect_definition::load(data, ...), once per effect
#define A_FX_LIST        0x03A23C64u  // -> all loaded effects: array at +0x34, count at +0x3C, their data at +0x10
#define A_OBJ_FIND       0x0093C050u  // object *(handle), ecx = object list; 0 when it no longer exists
#define A_OBJ_LIST       0x02F98490u
#define A_EFFECT_FIND    0x007431F0u  // int effect_find(name)
#define A_EFFECT_PLAY    0x00747910u  // play effect at a position
#define A_ANIM_ARRAY     0x039ACBD0u  // animation instances, 356 of 0x410 bytes
#define A_PLAYER         0x03023874u
#define A_IS_MULTIPLAYER 0x02FEB588u
#define ANIM_COUNT 356
#define ANIM_SIZE  0x410
#define MAX_BONES  64

static u32 g_delta;
#define ADDR(a) ((u32)(a) + g_delta)
#define P32(p, o) (*(u32 *)((u8 *)(p) + (o)))
#define F32(p, o) (*(float *)((u8 *)(p) + (o)))
#define U8(p, o)  (*(u8 *)((u8 *)(p) + (o)))

// ---- settings (dismemberment.ini) ----
static int cfg_enabled = 1, cfg_all_humans = 0, cfg_oneshot = 80, cfg_blood = 1, cfg_explosions = 1, cfg_keep_upper = 1, cfg_log = 1, cfg_fly = 1, cfg_force = 100, cfg_splat = 1, cfg_star = 1, cfg_star_size = 100, cfg_star_light = 80;

static char g_dir[MAX_PATH];
static FILE *g_log;
static int g_log_lines;
static void logf_(const char *f, ...) {
    if (!g_log || g_log_lines > 4000) return;
    g_log_lines++;
    va_list a; va_start(a, f); vfprintf(g_log, f, a); va_end(a);
    fputc('\n', g_log); fflush(g_log);
}

// ---- hit and kill sounds ----
static int cfg_hits = 1, cfg_hit_vol = 60, cfg_kill_vol = 70, cfg_melee_hits = 0, cfg_dis_vol = 70, cfg_dis_chance = 100, cfg_slow_vol = 70;
static int cfg_slow = 1, cfg_slow_sounds = 1;
static volatile float g_audio_speed = 1.0f;       // 1 = normal; follows slow motion
static volatile LONG g_retune;
typedef struct { const char *name; short *pcm; u32 frames, channels, rate; IXAudio2SourceVoice *voice[12]; int next, voices; u8 *wav; } Sound;
#define N_KIND 3                                        // kinds of casings: .45, 5.56, 12 gauge
#define N_MORE  96                                      // kill2.wav, kill3.wav, dismembered2.wav ...: found in the folder
#define N_SHELL 19                                      // their sounds: 5 + 5 + 9
enum { S_HIT, S_KILL, S_CUT, S_SLOW_ON, S_SLOW_OFF, S_SHELL, S_MORE = S_SHELL + N_SHELL, S_COUNT = S_MORE + N_MORE };
#define IS_CUE(k) ((k) == S_SLOW_ON || (k) == S_SLOW_OFF)
static Sound g_snd[S_COUNT] = { { "hitsounds\\hit.flac" }, { "hitsounds\\kill.flac" }, { "hitsounds\\dismembered.flac" }, { "Slow_Motion_Start.wav" }, { "Slow_Motion_End.wav" },
    { "shells\\casing_eject_45acp_01.flac" }, { "shells\\casing_eject_45acp_02.flac" }, { "shells\\casing_eject_45acp_03.flac" }, { "shells\\casing_eject_45acp_04.flac" }, { "shells\\casing_eject_45acp_05.flac" },
    { "shells\\casing_eject_556_01.flac" }, { "shells\\casing_eject_556_02.flac" }, { "shells\\casing_eject_556_03.flac" }, { "shells\\casing_eject_556_04.flac" }, { "shells\\casing_eject_556_05.flac" },
    { "shells\\DSSHELL1.mp3" }, { "shells\\DSSHELL2.mp3" }, { "shells\\DSSHELL3.mp3" }, { "shells\\DSSHELL4.mp3" }, { "shells\\DSSHELL5.mp3" }, { "shells\\DSSHELL6.mp3" }, { "shells\\DSSHELL7.mp3" }, { "shells\\DSSHELL8.mp3" }, { "shells\\DSSHELL9.mp3" } };
static int cfg_even = 1;
static int cfg_shells = 1, cfg_shell_secs = 10, cfg_shell_vol = 50, cfg_shell_size = 130, cfg_shell_npc = 1, cfg_shell_rifle = 1, cfg_shell_shotgun = 1, cfg_shell_peace = 1, cfg_shell_pump = 470;
static volatile LONG g_want[S_MORE];                 // set by the game, taken by the sound thread
static HANDLE g_wake;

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
static float loudest(const Sound *s, float *top) {     // loudness of the loudest twentieth of a second
    u32 w = s->rate / 20 * s->channels, n = s->frames * s->channels; float sum = 0, best = 0, t = 0;
    for (u32 i = 0; i < n; i++) {
        float v = (float)s->pcm[i] / 32768; sum += v * v; if (v > t) t = v; if (-v > t) t = -v;
        if (i >= w) { float o = (float)s->pcm[i - w] / 32768; sum -= o * o; }
        if (sum > best) best = sum;
    }
    if (top) *top = t;
    return w ? __builtin_sqrtf(best / (float)w) : 0;
}
static int sound_load(Sound *s, int volume, float *like) {
    char f[MAX_PATH + 40]; _snprintf(f, sizeof f, "%s%s", g_dir, s->name); f[sizeof f - 1] = 0;
    HANDLE h = CreateFileA(f, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) { logf_("sound: cannot open %s", s->name); return 0; }
    DWORD size = GetFileSize(h, 0), got = 0;
    if (size && size < 50000000) {
        void *data = malloc(size);
        if (data && ReadFile(h, data, size, &got, 0) && got == size) {
            u32 ch = 0, rate = 0, wn = 0; drflac_uint64 n = 0;
            short *pcm = read_wav(data, size, &ch, &rate, &wn);
            if (pcm) n = wn; else { ch = rate = 0; pcm = drflac_open_memory_and_read_pcm_frames_s16(data, size, &ch, &rate, &n, 0); }
            u32 dot3 = (u32)strlen(s->name);
            if (!pcm && dot3 > 4 && !lstrcmpiA(s->name + dot3 - 4, ".mp3")) { drmp3_config c; memset(&c, 0, sizeof c); drmp3_uint64 mn = 0; pcm = drmp3_open_memory_and_read_pcm_frames_s16(data, size, &c, &mn, 0); ch = c.channels; rate = c.sampleRate; n = mn; }
            if (pcm && n && n < 48000 * 30 && ch >= 1 && ch <= 2) { s->pcm = pcm; s->frames = (u32)n; s->channels = ch; s->rate = rate; }
        }
        free(data);
    }
    CloseHandle(h);
    if (!s->pcm) { logf_("sound: %s is not a usable FLAC or WAV file (mono or stereo, under 30 s)", s->name); return 0; }
    if (volume < 0) volume = 0;
    if (volume > 100) volume = 100;
    float level = loudest(s, 0), gain = (float)volume * 0.01f;
    if (like && !*like) *like = level;                                          // the first of its kind sets the loudness for the others
    else if (like) {
        u32 c = s->channels, from = 0; while (from < s->frames * c && s->pcm[from] < 600 && s->pcm[from] > -600) from++;    // silence before it would make it late
        from /= c; u32 lead = s->rate / 500; from = from == s->frames || from < lead ? 0 : from - lead;
        if (from) { s->frames -= from; memmove(s->pcm, s->pcm + from * c, s->frames * c * 2); }
        if (cfg_even && level > 0.001f) { float g = *like / level, top = 0; loudest(s, &top); if (g > 4) g = 4; if (g < 0.25f) g = 0.25f; if (gain * g * top > 1) g = 1 / (gain * top); gain *= g; }
    }
    if (like) for (u32 i = 0; i < s->frames * s->channels; i++) s->pcm[i] = (short)((float)s->pcm[i] * gain);
    else for (u32 i = 0; i < s->frames * s->channels; i++) s->pcm[i] = (short)(s->pcm[i] * volume / 100);
    logf_("sound: %s ready, %d Hz, %d channels, %d ms", s->name, (int)s->rate, (int)s->channels, (int)(s->frames * 1000.0 / s->rate));
    return 1;
}
static void sound_format(const Sound *s, WAVEFORMATEX *f) {
    memset(f, 0, sizeof *f); f->wFormatTag = WAVE_FORMAT_PCM; f->nChannels = (WORD)s->channels; f->nSamplesPerSec = s->rate; f->wBitsPerSample = 16;
    f->nBlockAlign = (WORD)(s->channels * 2); f->nAvgBytesPerSec = s->rate * f->nBlockAlign;
}
static int sound_open(void) {                   // XAudio2: low delay, overlapping sounds
    typedef HRESULT (WINAPI *create_t)(IXAudio2 **, UINT32, XAUDIO2_PROCESSOR);
    HMODULE m = LoadLibraryA("xaudio2_9.dll"); if (!m) m = LoadLibraryA("xaudio2_8.dll");
    create_t create = m ? (create_t)GetProcAddress(m, "XAudio2Create") : 0;
    IXAudio2 *xa = 0; IXAudio2MasteringVoice *master = 0;
    if (!create || FAILED(create(&xa, 0, 1)) || !xa) return 0;
    if (FAILED(IXAudio2_CreateMasteringVoice(xa, &master, 0, 0, 0, 0, 0, AudioCategory_GameEffects))) return 0;
    for (int k = 0; k < S_COUNT; k++) for (int i = 0; g_snd[k].pcm && i < (k < S_MORE ? 12 : 3); i++) {
        WAVEFORMATEX f; sound_format(&g_snd[k], &f);
        if (FAILED(IXAudio2_CreateSourceVoice(xa, &g_snd[k].voice[i], &f, 0, 1.0f, 0, 0, 0))) return 0;
        g_snd[k].voices = i + 1;
    }
    return 1;
}
static void sound_wav(Sound *s) {               // plain Windows playback, if XAudio2 is missing
    u32 bytes = s->frames * s->channels * 2; u8 *w = malloc(44 + bytes); if (!w) return;
    WAVEFORMATEX f; sound_format(s, &f);
    memcpy(w, "RIFF", 4); *(u32 *)(w + 4) = 36 + bytes; memcpy(w + 8, "WAVEfmt ", 8); *(u32 *)(w + 16) = 16; memcpy(w + 20, &f, 16);
    memcpy(w + 36, "data", 4); *(u32 *)(w + 40) = bytes; memcpy(w + 44, s->pcm, bytes); s->wav = w;
}
static void sound_play(Sound *s) {
    IXAudio2SourceVoice *v = s->voice[s->next]; s->next = s->voices ? (s->next + 1) % s->voices : 0;
    if (v) {
        XAUDIO2_BUFFER b; memset(&b, 0, sizeof b);
        b.Flags = XAUDIO2_END_OF_STREAM; b.AudioBytes = s->frames * s->channels * 2; b.pAudioData = (const BYTE *)s->pcm;
        IXAudio2SourceVoice_Stop(v, 0, 0); IXAudio2SourceVoice_FlushSourceBuffers(v);
        if (!IS_CUE(s - g_snd)) IXAudio2SourceVoice_SetFrequencyRatio(v, g_audio_speed, 0);     // the two slow motion cues stay at normal speed
        IXAudio2SourceVoice_SubmitSourceBuffer(v, &b, 0); IXAudio2SourceVoice_Start(v, 0, 0);
    } else if (s->wav) PlaySoundA((const char *)s->wav, 0, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}
static void sound_stop(Sound *s) { for (int i = 0; i < 12; i++) if (s->voice[i]) { IXAudio2SourceVoice_Stop(s->voice[i], 0, 0); IXAudio2SourceVoice_FlushSourceBuffers(s->voice[i]); } }
// ---- several sounds for the same thing: played in random order, each one once before any comes again ----
static int start_volume(int v) { return v <= 0 ? 60 : v > 100 ? 100 : v; }       // what the sound data is made with; later changes are made while it plays
static int g_cue_loaded = 100;
static void sound_set(Sound *s, int volume, int loaded) { if (volume < 0) volume = 0; if (volume > 100) volume = 100; if (s && s->voice[s->next]) IXAudio2SourceVoice_SetVolume(s->voice[s->next], (float)volume / (float)loaded, 0); }
static int group_volume(int k) { return k == 0 ? cfg_hit_vol : k == 1 ? cfg_kill_vol : cfg_dis_vol; }
typedef struct { const char *word; int loaded, n, left, last; short snd[N_MORE + 1], bag[N_MORE + 1]; } Group;
static Group g_group[3] = { { "hit" }, { "kill" }, { "dismembered" } };
static u32 g_dice;
static void group_load(int k, int volume) {             // hit.flac, then every hit2, hit3 ... in the folder; FLAC, WAV or MP3
    static int more; static char names[N_MORE][64]; Group *g = &g_group[k]; float like = 0; u32 l = (u32)strlen(g->word); g->last = -1;
    if (sound_load(&g_snd[k], volume, &like)) g->snd[g->n++] = (short)k;
    char f[MAX_PATH + 40]; _snprintf(f, sizeof f, "%shitsounds\\%s*", g_dir, g->word); f[sizeof f - 1] = 0;
    WIN32_FIND_DATAA d; HANDLE h = FindFirstFileA(f, &d); if (h == INVALID_HANDLE_VALUE) return;
    do {
        const char *c = d.cFileName + l; u32 n = (u32)strlen(d.cFileName);
        if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || n < l + 4 || n > 50 || more >= N_MORE) continue;
        while ((*c >= '0' && *c <= '9') || *c == ' ' || *c == '_' || *c == '-' || *c == '(' || *c == ')') c++;
        if (lstrcmpiA(c, ".flac") && lstrcmpiA(c, ".wav") && lstrcmpiA(c, ".mp3")) continue;
        _snprintf(names[more], sizeof names[more], "hitsounds\\%s", d.cFileName);
        if (!lstrcmpiA(names[more], g_snd[k].name)) continue;       // that one is loaded already
        Sound *s = &g_snd[S_MORE + more]; s->name = names[more];
        if (sound_load(s, volume, &like)) g->snd[g->n++] = (short)(S_MORE + more++);
    } while (FindNextFileA(h, &d));
    FindClose(h);
    logf_("sound: %d for \"%s\"", g->n, g->word);
}
static Sound *group_pick(int k) {
    Group *g = &g_group[k]; if (!g->n) return 0;
    if (!g->left) { memcpy(g->bag, g->snd, sizeof g->bag); g->left = g->n; }
    g_dice = g_dice * 1664525u + 1013904223u; int i = (int)((g_dice >> 12) % (u32)g->left);
    if (g->bag[i] == g->last && g->left > 1) i = (i + 1) % g->left;
    g->last = g->bag[i]; g->bag[i] = g->bag[--g->left];
    static int told; if (g->n > 1 && told < 60) { told++; logf_("sound: %s", g_snd[g->last].name); }
    return &g_snd[g->last];
}
static void group_play(int k) { Sound *s = group_volume(k) > 0 ? group_pick(k) : 0; if (s) { sound_set(s, group_volume(k), g_group[k].loaded); sound_play(s); } }
static DWORD WINAPI sound_thread(void *unused) {
    (void)unused;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    CoInitializeEx(0, COINIT_MULTITHREADED);
    int any = 0;
    g_dice = GetTickCount();
    {
        for (int k = 0; k < 3; k++) g_group[k].loaded = start_volume(group_volume(k));
        group_load(S_HIT, g_group[0].loaded); group_load(S_KILL, g_group[1].loaded); group_load(S_CUT, g_group[2].loaded);
        any |= g_group[0].n || g_group[1].n || g_group[2].n;
    }
    g_cue_loaded = start_volume(cfg_slow_vol); any |= sound_load(&g_snd[S_SLOW_ON], g_cue_loaded, 0) | sound_load(&g_snd[S_SLOW_OFF], g_cue_loaded, 0);
    for (int k = 0; k < N_SHELL; k++) any |= sound_load(&g_snd[S_SHELL + k], 100, 0);
    if (!any) return 0;
    if (sound_open()) logf_("sound: using XAudio2");
    else { for (int k = 0; k < S_COUNT; k++) { memset(g_snd[k].voice, 0, sizeof g_snd[k].voice); if (g_snd[k].pcm) sound_wav(&g_snd[k]); } logf_("sound: XAudio2 not available, using basic playback"); }
    DWORD last_hit = GetTickCount() - 1000;
    while (WaitForSingleObject(g_wake, INFINITE) == WAIT_OBJECT_0) {
        Sleep(5);                               // let the rest of a shotgun blast arrive: one shot, one sound
        LONG hit = InterlockedExchange(&g_want[0], 0), kill = InterlockedExchange(&g_want[1], 0), cut = InterlockedExchange(&g_want[2], 0), son = InterlockedExchange(&g_want[3], 0), soff = InterlockedExchange(&g_want[4], 0);
        DWORD now = GetTickCount();
        if (InterlockedExchange(&g_retune, 0)) for (int k = 0; k < S_COUNT; k++) for (int i = 0; i < 12; i++) if (!IS_CUE(k) && g_snd[k].voice[i]) IXAudio2SourceVoice_SetFrequencyRatio(g_snd[k].voice[i], g_audio_speed, 0);
        if (son || soff) { sound_stop(&g_snd[S_SLOW_ON]); sound_stop(&g_snd[S_SLOW_OFF]); Sound *cue = &g_snd[son ? S_SLOW_ON : S_SLOW_OFF]; if (cue->pcm) { sound_set(cue, cfg_slow_vol, g_cue_loaded); sound_play(cue); } }
        for (int k = 0; k < N_SHELL; k++) {                                   // a casing landed: the value is how loud, 1000 = full
            LONG loud = InterlockedExchange(&g_want[S_SHELL + k], 0); Sound *s = &g_snd[S_SHELL + k];
            if (loud > 0 && s->pcm && s->voice[s->next]) { IXAudio2SourceVoice_SetVolume(s->voice[s->next], (float)loud * 0.001f, 0); sound_play(s); }
        }
        if (cut && g_group[2].n) group_play(2);         // together with the kill sound
        if (kill && g_group[1].n) { group_play(1); last_hit = now; }
        else if ((hit || kill) && g_group[0].n && now - last_hit >= 55) { group_play(0); last_hit = now; }
    }
    return 0;
}
static void sound_start(void) {
    g_wake = CreateEventA(0, FALSE, FALSE, 0);
    HANDLE t = g_wake ? CreateThread(0, 0, sound_thread, 0, 0, 0) : 0;
    if (t) CloseHandle(t);
}
static void sound_loud(int which, float v) { InterlockedExchange(&g_want[which], (LONG)(v * 1000)); if (g_wake) SetEvent(g_wake); }
static void sound_want(int which) { InterlockedExchange(&g_want[which], 1); if (g_wake) SetEvent(g_wake); }

// ---- slow motion ----
static int cfg_slow_key = 'X';
static float cfg_slow_speed = 0.3f;
static volatile LONG g_player_frames;           // counts frames of actual play: stands still in menus and while loading
typedef void (__cdecl *timer_t_)(u32, u32, u32);
static timer_t_ o_timer;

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
static float read_number(const char *t) {       // accepts 0.3 and 0,3
    float v = 0, f = 0.1f; int any = 0;
    while (*t == ' ') t++;
    for (; *t >= '0' && *t <= '9'; t++) { v = v * 10 + (float)(*t - '0'); any = 1; }
    if (*t == '.' || *t == ',') for (t++; *t >= '0' && *t <= '9'; t++, f *= 0.1f) { v += f * (float)(*t - '0'); any = 1; }
    return any ? v : -1;
}
static int game_in_front(void) { DWORD pid = 0; HWND w = GetForegroundWindow(); if (w) GetWindowThreadProcessId(w, &pid); return pid == GetCurrentProcessId(); }

// ---- picture effect for slow motion: sepia tone, and a blink to black when it is switched ----
static int cfg_sepia = 60, cfg_flash = 100;     // percent, milliseconds
static volatile LONG g_fx_on, g_fx_flash, g_fx_flash_at;
static u32 clock_ms(void) { static LARGE_INTEGER f; LARGE_INTEGER n; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&n); return (u32)(n.QuadPart * 1000 / f.QuadPart); }

static const char g_hlsl[] =
"Texture2D pic : register(t0);\n"
"cbuffer c : register(b0) { float sepia; float light; float2 unused; };\n"
"float4 vs_main(uint id : SV_VertexID) : SV_Position { return float4(id == 1 ? 3.0 : -1.0, id == 2 ? -3.0 : 1.0, 0.0, 1.0); }\n"
"float4 ps_main(float4 at : SV_Position) : SV_Target {\n"
"  float3 c = pow(saturate(pic.Load(int3(at.xy, 0)).rgb), 1.0 / 2.2);\n"
"  float l = dot(c, float3(0.30, 0.59, 0.11));\n"
"  l = lerp(l, l * l * (3.0 - 2.0 * l), 0.35);\n"                          // a touch more contrast
"  float3 tone = saturate(l * float3(1.17, 0.94, 0.70));\n"
"  return float4(pow(lerp(c, tone, sepia) * light, 2.2), 1.0);\n"
"}\n";
static struct { int state; ID3D11VertexShader *vs; ID3D11PixelShader *ps; ID3D11Buffer *cb; ID3D11RasterizerState *rs; ID3D11Texture2D *copy; ID3D11ShaderResourceView *srv; D3D11_TEXTURE2D_DESC desc; } g_fx;
static const GUID iid_tex2d = { 0x6f15aaf2, 0xd208, 0x4e89, { 0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c } };

static int fx_fail(const char *what, HRESULT hr) { logf_("picture effect: %s failed (%08X), effect turned off", what, (u32)hr); g_fx.state = -1; return 0; }
static int fx_setup(ID3D11Device *dev) {
    typedef HRESULT (WINAPI *compile_t)(const void *, SIZE_T, const char *, const void *, void *, const char *, const char *, UINT, UINT, ID3DBlob **, ID3DBlob **);
    HMODULE m = GetModuleHandleA("D3DCOMPILER_43.dll"); if (!m) m = LoadLibraryA("d3dcompiler_47.dll");
    compile_t compile = m ? (compile_t)GetProcAddress(m, "D3DCompile") : 0;
    if (!compile) return fx_fail("finding the shader compiler", 0);
    ID3DBlob *v = 0, *p = 0, *err = 0; HRESULT hr;
    if (FAILED(hr = compile(g_hlsl, sizeof g_hlsl - 1, 0, 0, 0, "vs_main", "vs_4_0", 0, 0, &v, &err)) || !v) { if (err) logf_("%s", (char *)ID3D10Blob_GetBufferPointer(err)); return fx_fail("vertex shader", hr); }
    if (FAILED(hr = compile(g_hlsl, sizeof g_hlsl - 1, 0, 0, 0, "ps_main", "ps_4_0", 0, 0, &p, &err)) || !p) { if (err) logf_("%s", (char *)ID3D10Blob_GetBufferPointer(err)); return fx_fail("pixel shader", hr); }
    if (FAILED(hr = ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(v), ID3D10Blob_GetBufferSize(v), 0, &g_fx.vs))) return fx_fail("creating the vertex shader", hr);
    if (FAILED(hr = ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(p), ID3D10Blob_GetBufferSize(p), 0, &g_fx.ps))) return fx_fail("creating the pixel shader", hr);
    ID3D10Blob_Release(v); ID3D10Blob_Release(p);
    D3D11_BUFFER_DESC b; memset(&b, 0, sizeof b); b.ByteWidth = 16; b.Usage = D3D11_USAGE_DEFAULT; b.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(hr = ID3D11Device_CreateBuffer(dev, &b, 0, &g_fx.cb))) return fx_fail("creating the buffer", hr);
    D3D11_RASTERIZER_DESC rd; memset(&rd, 0, sizeof rd); rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
    if (FAILED(hr = ID3D11Device_CreateRasterizerState(dev, &rd, &g_fx.rs))) return fx_fail("creating the state", hr);
    logf_("picture effect: ready, sepia %d%%, blink %d ms", cfg_sepia, cfg_flash);
    return g_fx.state = 1;
}
static int fx_copy_target(ID3D11Device *dev, const D3D11_TEXTURE2D_DESC *d) {     // our own copy of the picture, remade when the size changes
    if (g_fx.copy && d->Width == g_fx.desc.Width && d->Height == g_fx.desc.Height && d->Format == g_fx.desc.Format) return 1;
    if (g_fx.srv) ID3D11ShaderResourceView_Release(g_fx.srv);
    if (g_fx.copy) ID3D11Texture2D_Release(g_fx.copy);
    g_fx.srv = 0; g_fx.copy = 0; g_fx.desc = *d;
    D3D11_TEXTURE2D_DESC n = *d; n.Usage = D3D11_USAGE_DEFAULT; n.BindFlags = D3D11_BIND_SHADER_RESOURCE; n.CPUAccessFlags = 0; n.MiscFlags = 0; n.MipLevels = 1; n.ArraySize = 1;
    HRESULT hr = ID3D11Device_CreateTexture2D(dev, &n, 0, &g_fx.copy);
    if (FAILED(hr)) return fx_fail("creating the picture copy", hr);
    hr = ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)g_fx.copy, 0, &g_fx.srv);
    return FAILED(hr) ? fx_fail("reading the picture copy", hr) : 1;
}
// ---- the blood pictures (blood\blood1.dds to blood4.dds, with _n for the bumps) ----
#define N_PIC 4
typedef struct { ID3D11ShaderResourceView *view[2]; u32 number; } Pic;      // picture and bumps; the number of the finished material
static Pic g_pic[N_PIC];
static volatile LONG g_pic_step;                         // 0 nothing yet, 1 wanted, 2 pictures loaded, 3 ready, -1 not possible
static int g_pic_srgb;
static ID3D11ShaderResourceView *pic_load(ID3D11Device *dev, const char *name) {
    char f[MAX_PATH + 40]; _snprintf(f, sizeof f, "%sblood\\%s", g_dir, name); f[sizeof f - 1] = 0;
    HANDLE h = CreateFileA(f, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD n = GetFileSize(h, 0), got = 0; u8 *b = n >= 136 && n < 64u << 20 ? malloc(n) : 0; ID3D11ShaderResourceView *v = 0;
    if (b && ReadFile(h, b, n, &got, 0) && got == n && P32(b, 0) == 0x20534444u && P32(b, 4) == 124 && (P32(b, 84) == 0x31545844u || P32(b, 84) == 0x35545844u)) {
        u32 tall = P32(b, 12), wide = P32(b, 16), levels = P32(b, 28), size = P32(b, 84) == 0x31545844u ? 8 : 16, at = 128; D3D11_SUBRESOURCE_DATA d[14]; if (!levels) levels = 1;
        int ok = levels <= 14 && wide >= 4 && tall >= 4 && wide <= 8192 && tall <= 8192 && !(wide & 3) && !(tall & 3);
        for (u32 i = 0; ok && i < levels; i++) {
            u32 w = wide >> i, t = tall >> i, row; if (!w) w = 1; if (!t) t = 1; row = (w + 3) / 4 * size;
            d[i].pSysMem = b + at; d[i].SysMemPitch = row; d[i].SysMemSlicePitch = 0; at += row * ((t + 3) / 4); if (at > n) ok = 0;
        }
        if (ok) {
            D3D11_TEXTURE2D_DESC t; memset(&t, 0, sizeof t); t.Width = wide; t.Height = tall; t.MipLevels = levels; t.ArraySize = 1; t.SampleDesc.Count = 1; t.Usage = D3D11_USAGE_IMMUTABLE; t.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            t.Format = size == 8 ? (g_pic_srgb & 2 ? DXGI_FORMAT_BC1_UNORM_SRGB : DXGI_FORMAT_BC1_UNORM) : g_pic_srgb & 1 ? DXGI_FORMAT_BC3_UNORM_SRGB : DXGI_FORMAT_BC3_UNORM;
            ID3D11Texture2D *x = 0; if (SUCCEEDED(ID3D11Device_CreateTexture2D(dev, &t, d, &x)) && x) { if (FAILED(ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)x, 0, &v))) v = 0; ID3D11Texture2D_Release(x); }
        }
    }
    free(b); CloseHandle(h); return v;
}
static void pics_load(ID3D11Device *dev) {
    int n = 0; for (int i = 0; i < N_PIC; i++) { char a[24]; _snprintf(a, sizeof a, "blood%d.dds", i + 1); g_pic[i].view[0] = pic_load(dev, a); _snprintf(a, sizeof a, "blood%d_n.dds", i + 1); g_pic[i].view[1] = pic_load(dev, a); n += g_pic[i].view[0] && g_pic[i].view[1]; }
    logf_("blood pictures: %d of %d loaded", n, N_PIC); InterlockedExchange(&g_pic_step, n ? 2 : -1);
}
static void __cdecl on_end_frame(u8 *self, u32 *args) {
    (void)self;
    u8 *gs = (u8 *)args[0];
    if (g_pic_step == 1 && gs && !U8(gs, 0x268) && P32(gs, 0x258)) pics_load((ID3D11Device *)P32(gs, 0x258));
    if (!cfg_slow || (cfg_sepia <= 0 && cfg_flash <= 0)) return;
    if (g_fx.state < 0 || !gs || U8(gs, 0x268)) return;                       // window already closed
    ID3D11Device *dev = (ID3D11Device *)P32(gs, 0x258); ID3D11DeviceContext *ctx = (ID3D11DeviceContext *)P32(gs, 0x2C8); u8 *chain = (u8 *)P32(gs, 0x20348);
    if (!dev || !ctx || !chain) return;
    if (!g_fx.state && !fx_setup(dev)) return;                                  // prepared on the first frame, so nothing stutters later
    float k[4] = { g_fx_on ? (float)cfg_sepia * 0.01f : 0, 1, 0, 0 };
    if (g_fx_flash) {
        u32 t = clock_ms() - (u32)g_fx_flash_at;
        if (t >= (u32)cfg_flash) InterlockedExchange(&g_fx_flash, 0);
        else { float x = (float)t / (float)cfg_flash; k[1] = x < 0.5f ? 0 : (x - 0.5f) * 2; }   // half the time black, then quickly back
    }
    if (k[0] <= 0 && k[1] >= 1) return;                                        // nothing to do: costs nothing
    IDXGISwapChain *sc = (IDXGISwapChain *)P32(chain, 0x13C); if (!sc) return;
    ID3D11Texture2D *back = 0; ID3D11RenderTargetView *rtv = 0; D3D11_TEXTURE2D_DESC d;
    if (FAILED(IDXGISwapChain_GetBuffer(sc, 0, &iid_tex2d, (void **)&back)) || !back) return;
    ID3D11Texture2D_GetDesc(back, &d);
    if (d.SampleDesc.Count == 1 && fx_copy_target(dev, &d) && SUCCEEDED(ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)back, 0, &rtv)) && rtv) {
        D3D11_VIEWPORT vp = { 0, 0, (float)d.Width, (float)d.Height, 0, 1 };
        ID3D11DeviceContext_ClearState(ctx);                                   // the game does the same right after this
        ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)g_fx.copy, (ID3D11Resource *)back);
        ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)g_fx.cb, 0, 0, k, 0, 0);
        ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtv, 0);
        ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp);
        ID3D11DeviceContext_RSSetState(ctx, g_fx.rs);
        ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11DeviceContext_VSSetShader(ctx, g_fx.vs, 0, 0);
        ID3D11DeviceContext_PSSetShader(ctx, g_fx.ps, 0, 0);
        ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &g_fx.cb);
        ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &g_fx.srv);
        ID3D11DeviceContext_Draw(ctx, 3, 0);
        ID3D11DeviceContext_ClearState(ctx);                                   // lets go of the picture, so the window can be resized
    }
    if (rtv) ID3D11RenderTargetView_Release(rtv);
    ID3D11Texture2D_Release(back);
}

static void __cdecl on_audio_tick(u8 *self, u32 *args) { (void)self; F32(args, 4) *= g_audio_speed; }
static volatile LONG g_slow_hold; static int g_slow_ready;
__declspec(dllexport) int __cdecl SlowMotionHold(int on) {      // for other mods: slow motion as long as they want it, with its sounds and picture. 0 = not available
    if (!cfg_slow || !g_slow_ready) return 0;
    InterlockedExchange(&g_slow_hold, on != 0); return 1;
}
static void __cdecl hk_timer(u32 a, u32 b, u32 c) {
    static LONG seen; static int idle = 100, key_on, on, was_down, scaled; g_slow_ready = 1; static double rest;
    LONG now = g_player_frames;
    if (now != seen) { seen = now; idle = 0; } else if (idle < 100) idle++;
    int playing = idle < 3 && !U8(ADDR(A_IS_MULTIPLAYER), 0);
    int down = (GetAsyncKeyState(cfg_slow_key) & 0x8000) != 0;
    if (down && !was_down && playing && game_in_front()) key_on = !key_on;
    if (!cfg_slow) { key_on = 0; InterlockedExchange(&g_slow_hold, 0); }       // may be switched off in the menu
    if (U8(ADDR(A_IS_MULTIPLAYER), 0)) { key_on = on = 0; InterlockedExchange(&g_slow_hold, 0); }
    if (playing && (key_on || g_slow_hold) != on) {
        on = !on; logf_("slow motion %s", on ? "on" : "off");
        if (cfg_slow_vol > 0) sound_want(on ? S_SLOW_ON : S_SLOW_OFF);
        if (cfg_flash > 0) { InterlockedExchange(&g_fx_flash_at, (LONG)clock_ms()); InterlockedExchange(&g_fx_flash, 1); }
    }
    was_down = down;
    int want = on && playing;                   // menus and loading screens run at normal speed
    if (want) F32(ADDR(A_TIME_DIVISOR), 0) = 1.0f / cfg_slow_speed;
    else if (scaled) F32(ADDR(A_TIME_DIVISOR), 0) = 1.0f;
    if (want && !scaled) rest = 0;
    scaled = want;
    if (g_fx_on != want) {
        InterlockedExchange(&g_fx_on, want);
        if (cfg_slow_sounds) { g_audio_speed = want ? cfg_slow_speed : 1.0f; InterlockedExchange(&g_retune, 1); if (g_wake) SetEvent(g_wake); }
    }
    u32 before = P32(ADDR(A_CLOCK_MS), 0);
    o_timer(a, b, c);
    // The game rounds every frame to a whole millisecond. With very short frames that makes its clock run at the
    // wrong speed, or stop, so the fractions are carried over here.
    if (want && !P32(ADDR(A_CLOCK_STOPPED), 0) && P32(ADDR(A_CLOCK_MS), 0) - before < 1000) {
        double ms = F32(ADDR(A_FRAME_TIME), 0) * 1000.0 + rest; u32 whole = (u32)ms;
        rest = ms - whole; P32(ADDR(A_CLOCK_MS), 0) = before + whole;
    }
}

// ---- body regions ----
enum { R_NONE = -1, R_TORSO, R_HEAD, R_LARM, R_RARM, R_LFOREARM, R_RFOREARM, R_LLEG, R_RLEG, R_LSHIN, R_RSHIN, R_WAIST, R_COUNT };
static const char *R_NAME[] = { "torso", "head", "left arm", "right arm", "left forearm", "right forearm", "left leg", "right leg", "left shin", "right shin", "waist" };
// name fingerprints of the bone each cut starts at (same on every human skeleton in the game)
static const u32 R_BONE[] = { 0, 0x01A64824, 0x888ED23B, 0xF08ED23B, 0xFEFD378B, 0x1EFD378A, 0x35A68F63, 0x35A68E83, 0x2C8A0B7D, 0xAC8A0B7A, 0 };
#define B_PELVIS 0x64B77A2Fu
#define B_SPINE  0x72C68BE5u
#define B_NECK   0x01BE48ABu

typedef struct { u32 handle; u64 mask[4]; int joint[4]; int cuts; int whole; } Cut;
static Cut g_cut[ANIM_COUNT];
static volatile LONG g_active[ANIM_COUNT];
static float g_copy[ANIM_COUNT][MAX_BONES][12];

static int readable(const void *p, u32 n) {
    MEMORY_BASIC_INFORMATION m;
    if ((u32)p < 0x10000 || !VirtualQuery(p, &m, sizeof m)) return 0;
    if (m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
    return (u32)p + n <= (u32)m.BaseAddress + m.RegionSize;
}

// ---- animation instance access ----
typedef struct { u8 *inst, *skin, *pose, *rig, *used, *bones; u32 *crc; int n, rig_n; } Anim;
static int anim_get(u32 handle, Anim *a) {
    if ((int)handle < 0) return 0;
    a->inst = (u8 *)ADDR(A_ANIM_ARRAY) + (handle % ANIM_COUNT) * ANIM_SIZE;
    a->skin = (u8 *)P32(a->inst, 0);
    a->pose = (u8 *)P32(a->inst, 4);
    a->rig = (u8 *)P32(a->inst, 0x18);
    a->used = (u8 *)P32(a->inst, 0x124);
    if (!a->skin || !a->pose || !a->rig || !a->used) return 0;
    a->n = (int)P32(a->used, 4);
    a->rig_n = (int)P32(a->rig, 0x24);
    a->crc = (u32 *)P32(a->rig, 0x34);
    a->bones = (u8 *)P32(a->rig, 0x38);
    if (a->n <= 0 || a->n > MAX_BONES || a->rig_n <= 0 || a->rig_n > MAX_BONES || !a->crc || !a->bones) return 0;
    return 1;
}
static int rig_index(const Anim *a, int i) { int r = *(signed char *)(a->used + 0xC + i); return r >= 0 && r < a->rig_n ? r : -1; }
static int rig_parent(const Anim *a, int r) { int p = (int)P32(a->bones, r * 36 + 0x1C); return p >= 0 && p < a->rig_n ? p : -1; }
static int rig_find(const Anim *a, u32 crc) { for (int r = 0; r < a->rig_n; r++) if (a->crc[r] == crc) return r; return -1; }
static int inst_index(const Anim *a, int rig) { for (int i = 0; i < a->n; i++) if (rig_index(a, i) == rig) return i; return -1; }
static u64 subtree(const Anim *a, int root) {
    u64 m = 0;
    for (int r = 0; r < a->rig_n; r++) {
        int p = r;
        for (int guard = 0; p >= 0 && guard < MAX_BONES; guard++) { if (p == root) { m |= 1ull << r; break; } p = rig_parent(a, p); }
    }
    return m;
}

static u32 rnd(void);
static CRITICAL_SECTION g_lock;
static const u8 *g_draw_skin; static u32 g_draw_handle;    // set while a flying limb is being drawn

// ---- renderer hook: hand out an edited copy for soldiers that lost something ----
static u8 *__cdecl hk_get_skin(u32 handle) {
    if ((int)handle < 0) return 0;
    if (g_draw_skin && handle == g_draw_handle) return (u8 *)g_draw_skin;
    u32 slot = handle % ANIM_COUNT;
    u8 *skin = (u8 *)P32(ADDR(A_ANIM_ARRAY) + slot * ANIM_SIZE, 0);
    if (!skin || !g_active[slot]) return skin;
    const Cut *c = &g_cut[slot];
    if (c->handle != handle) return skin;                 // the slot now belongs to someone else
    Anim a;
    if (!anim_get(handle, &a)) return skin;
    float (*out)[12] = g_copy[slot];
    memcpy(out, a.skin, a.n * 48);
    const float eps = 0.0005f;                            // not exactly zero, so surface normals stay valid
    for (int i = 0; i < a.n; i++) {
        int r = rig_index(&a, i);
        if (r < 0) continue;
        for (int k = 0; k < c->cuts; k++) {
            if (!c->whole && !(c->mask[k] >> r & 1)) continue;
            int j = c->joint[k] < a.n ? c->joint[k] : 0;
            const float *J = (const float *)(a.pose + j * 48 + 36);
            const float *R = (const float *)(a.pose + i * 48);
            const float *inv = (const float *)(a.bones + r * 36 + 4);
            for (int q = 0; q < 9; q++) out[i][q] = R[q] * eps;
            for (int q = 0; q < 3; q++) out[i][9 + q] = J[q] + inv[0] * out[i][q] + inv[1] * out[i][3 + q] + inv[2] * out[i][6 + q];
            break;
        }
    }
    return (u8 *)out;
}

// ---- which body part is at a world position ----
static v3 to_world(const u8 *hp, const float *p) {
    const float *m = (const float *)(hp + 0x10), *o = (const float *)(hp + 4);
    v3 r = { o[0] + p[0]*m[0] + p[1]*m[3] + p[2]*m[6], o[1] + p[0]*m[1] + p[1]*m[4] + p[2]*m[7], o[2] + p[0]*m[2] + p[1]*m[5] + p[2]*m[8] };
    return r;
}
static float seg_dist2(v3 p, v3 a, v3 b) {
    float dx = b.x-a.x, dy = b.y-a.y, dz = b.z-a.z, l = dx*dx+dy*dy+dz*dz, t = l > 1e-8f ? ((p.x-a.x)*dx+(p.y-a.y)*dy+(p.z-a.z)*dz)/l : 0;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    dx = a.x+t*dx-p.x; dy = a.y+t*dy-p.y; dz = a.z+t*dz-p.z;
    return dx*dx+dy*dy+dz*dz;
}
static float fsqrt(float v) { return __builtin_sqrtf(v); }
static int region_of(const Anim *a, int r) {
    // walk towards the pelvis; the first cut bone met names the region
    for (int guard = 0; r >= 0 && guard < MAX_BONES; guard++) {
        u32 c = a->crc[r];
        for (int k = R_HEAD; k <= R_RSHIN; k++) if (R_BONE[k] == c) return k;
        if (c == B_NECK) return R_HEAD;
        r = rig_parent(a, r);
    }
    return R_TORSO;
}
static int region_at(const u8 *hp, const Anim *a, v3 at, float *dist) {
    static const float radius[R_COUNT] = { 0.17f, 0.12f, 0.06f, 0.06f, 0.05f, 0.05f, 0.09f, 0.09f, 0.06f, 0.06f, 0 };
    float best = 1e9f; int region = R_NONE;
    for (int i = 0; i < a->n; i++) {
        int r = rig_index(a, i); if (r < 0) continue;
        int p = rig_parent(a, r), pi = p >= 0 ? inst_index(a, p) : -1;
        v3 b = to_world(hp, (const float *)(a->pose + i * 48 + 36));
        int g = region_of(a, r);
        float e = fsqrt(seg_dist2(at, b, b)) - radius[g];
        if (e < best) { best = e; region = g; }
        if (pi >= 0 && a->crc[p] != 0x01CEEBB4u) {         // the stretch between parent and child belongs to the parent
            v3 q = to_world(hp, (const float *)(a->pose + pi * 48 + 36));
            int gp = region_of(a, p);
            e = fsqrt(seg_dist2(at, q, b)) - radius[gp];
            if (e < best) { best = e; region = gp; }
        }
    }
    *dist = best;
    return region;
}

// ---- blood at the stump ----
typedef int (__cdecl *effect_find_t)(const char *);
typedef u32 (__cdecl *effect_play_t)(int, const v3 *, const float *, int, int, int, int, float, int, int);
static void blood(const u8 *hp, v3 at, int big) {
    if (!cfg_blood) return;
    static int e_burst = -2, e_gibs = -2;
    if (e_burst == -2) {
        e_burst = ((effect_find_t)ADDR(A_EFFECT_FIND))("wep_hammer_impact_flesh");
        e_gibs = ((effect_find_t)ADDR(A_EFFECT_FIND))("char_blood_gibs_a");
        logf_("effects: burst=%d gibs=%d", e_burst, e_gibs);
    }
    float rot[9]; memcpy(rot, hp + 0x10, 36);
    if (e_burst >= 0) ((effect_play_t)ADDR(A_EFFECT_PLAY))(e_burst, &at, rot, 0, -1, -1, -1, 1.0f, 0, 0);
    if (big && e_gibs >= 0) ((effect_play_t)ADDR(A_EFFECT_PLAY))(e_gibs, &at, rot, 0, -1, -1, -1, 1.0f, 0, 0);
}

// ---- flying limbs ----
typedef struct { u8 *mesh, *ri, *src_ri; u32 handle; int n; float skin[MAX_BONES][12]; } Part;
typedef struct {
    int used, body, reported; u32 born; DWORD made;
    const u8 *hp; v3 was; int moving, splats, settled; float calm; DWORD splat_time;   // for blood on impact
    const u8 *ci; Part part[2]; int parts;
    v3 pos, start, vel, spin, half;        // half: middle of the limb to its end, in the limb's own space
    float radius, mass, orient[9];
} Limb;
#define MAX_LIMBS 24
static Limb g_limb[MAX_LIMBS];
static u32 g_limb_serial, g_frame, g_drawn;
static v3 V(float x, float y, float z) { v3 r = { x, y, z }; return r; }
static v3 add(v3 a, v3 b) { return V(a.x+b.x, a.y+b.y, a.z+b.z); }
static v3 sub(v3 a, v3 b) { return V(a.x-b.x, a.y-b.y, a.z-b.z); }
static v3 mul(v3 a, float k) { return V(a.x*k, a.y*k, a.z*k); }
static float dot(v3 a, v3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static float len(v3 a) { return fsqrt(dot(a, a)); }
static v3 unit(v3 a, v3 other) { float l = len(a); return l > 1e-5f ? mul(a, 1 / l) : other; }
static float frand(void) { return (float)(rnd() & 0xFFFF) / 32768.0f - 1.0f; }

// ---- physics bodies ----
static int g_doomed[64], g_doomed_n;
static void body_destroy(int h) { if (h != -1) ((void (__cdecl *)(int, int, int, int))ADDR(A_BODY_DESTROY))(h, 1, 1, 0); }
static int body_create(const Limb *l) {
    static u8 info[0x120] __attribute__((aligned(16)));
    memset(info, 0, sizeof info);
    ((void (__attribute__((thiscall)) *)(void *))ADDR(A_BODY_INIT))(info);
    float L = len(l->half), keep = L > l->radius * 0.6f + 0.02f ? (L - l->radius * 0.6f) / L : 0.02f / L;   // the round ends reach past the joints
    v3 e = mul(l->half, keep), u = unit(l->half, V(0, 1, 0));
    P32(info, 0x00) = P32(ADDR(A_RAGDOLL_FILTER), 0);
    memcpy(info + 4, &l->pos, 12); memcpy(info + 0x10, l->orient, 36);
    v3 e2 = mul(e, -1); memcpy(info + 0x40, &e, 12); memcpy(info + 0x4C, &e2, 12); F32(info, 0x58) = l->radius;
    F32(info, 0x5C) = 1.5f;  F32(info, 0x60) = 0.05f;                    // angular, linear damping: a round limb must stop rolling
    F32(info, 0x64) = 16.0f; F32(info, 0x68) = 40.0f;                    // highest spin and speed
    F32(info, 0x6C) = l->mass; F32(info, 0x70) = 0.8f; F32(info, 0x74) = 0.15f;
    float across = l->mass * (4 * L * L / 12 + l->radius * l->radius / 4) * 1.3f, along = l->mass * l->radius * l->radius * 0.5f * 1.3f;
    if (along < across * 0.25f) along = across * 0.25f;                  // very thin bodies make the solver nervous
    const float *d = &u.x;
    for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) F32(info, 0x7C + 12 * i + 4 * k) = (i == k ? across : 0) + (along - across) * d[i] * d[k];
    P32(info, 0xAC) |= 1;                                                // use the inertia given here
    P32(info, 0xE4) = 6;                                                 // same collision quality as ragdolls
    P32(info, 0xFC) = 2;                                                 // capsule
    int h = ((int (__cdecl *)(void *))ADDR(A_BODY_CREATE))(info);
    if (h == -1) return -1;
    ((void (__cdecl *)(int, const v3 *))ADDR(A_BODY_LINVEL))(h, &l->vel);
    ((void (__cdecl *)(int, const v3 *))ADDR(A_BODY_ANGVEL))(h, &l->spin);
    return h;
}

static void limb_remove(Limb *l, int now) {              // now = 0: called while damage is dealt, leave physics alone until the next frame
    if (now) body_destroy(l->body); else if (l->body != -1 && g_doomed_n < 64) g_doomed[g_doomed_n++] = l->body;
    l->body = -1;
    for (int i = 0; i < l->parts; i++) if (l->part[i].ri) {
        u8 *ri = l->part[i].ri; l->part[i].ri = 0;
        ((void (__attribute__((thiscall)) *)(void *))P32(P32(ri, 0), 4))(ri);          // same call the game uses for its own
    }
    l->used = 0;
}
// Copy the bones of one model: those in the limb keep their pose, everything else shrinks into the cut.
static void limb_part(Part *p, const Anim *a, u32 handle, u8 *mesh, u8 *src_ri, u64 mask, int whole, const float *J, v3 c, const Cut *gone) {
    p->mesh = mesh; p->src_ri = src_ri; p->handle = handle; p->n = a->n; p->ri = 0;
    for (int i = 0; i < a->n; i++) {
        int r = rig_index(a, i); const float *R = (const float *)(a->pose + i * 48), *j = J; float *o = p->skin[i];
        int keep = whole || (r >= 0 && (mask >> r & 1));
        for (int k = 0; gone && keep && k < gone->cuts; k++) if (r >= 0 && (gone->mask[k] >> r & 1)) { keep = 0; j = (const float *)(a->pose + gone->joint[k] * 48 + 36); }
        if (keep) memcpy(o, a->skin + i * 48, 48);
        else {
            static const float none[3]; const float *inv = r >= 0 ? (const float *)(a->bones + r * 36 + 4) : none;
            for (int q = 0; q < 9; q++) o[q] = R[q] * 0.0005f;
            for (int q = 0; q < 3; q++) o[9 + q] = j[q] + inv[0] * o[q] + inv[1] * o[3 + q] + inv[2] * o[6 + q];
        }
        o[9] -= c.x; o[10] -= c.y; o[11] -= c.z;                                       // turn around the limb's middle
    }
}
static v3 joint_of(const Anim *a, u32 crc, v3 fallback) {
    int r = rig_find(a, crc), i = r >= 0 ? inst_index(a, r) : -1;
    return i >= 0 ? *(const v3 *)(a->pose + i * 48 + 36) : fallback;
}
static void limb_spawn(const u8 *hp, const Anim *a, u32 handle, int region, u64 mask, int ji, const Cut *gone, v3 push) {
    static const float radius[R_COUNT] = { 0.1f, 0.11f, 0.06f, 0.06f, 0.05f, 0.05f, 0.08f, 0.08f, 0.07f, 0.07f, 0.15f },
                       mass[R_COUNT] = { 10, 6, 5, 5, 3, 3, 14, 14, 6, 6, 35 };
    if (!cfg_fly) return;
    const u8 *ci = (const u8 *)P32(hp, 0x32C);
    u8 *mesh = (u8 *)P32(ci, 0x2C), *ri = (u8 *)P32(ci, 0x30);
    if (U8(ci, 0x34) != 1 || !readable(mesh, 0x60) || !readable(ri, 0x130)) return;
    Limb *l = &g_limb[0];
    for (int i = 0; i < MAX_LIMBS; i++) { if (!g_limb[i].used) { l = &g_limb[i]; break; } if (g_limb[i].born < l->born) l = &g_limb[i]; }
    if (l->used) limb_remove(l, 0);
    memset(l, 0, sizeof *l); l->body = -1;
    const float *J = (const float *)(a->pose + ji * 48 + 36);
    v3 A = *(const v3 *)J, B = A;
    if (region == R_HEAD) { v3 neck = joint_of(a, B_NECK, V(A.x, A.y - 1, A.z)); B = add(A, mul(unit(sub(A, neck), V(0, 1, 0)), 0.2f)); }
    else if (region == R_WAIST) { v3 k1 = joint_of(a, R_BONE[R_LSHIN], A), k2 = joint_of(a, R_BONE[R_RSHIN], A); B = add(A, mul(sub(mul(add(k1, k2), 0.5f), A), 1.7f)); }
    else for (int i = 0; i < a->n; i++) {
        int r = rig_index(a, i); if (r < 0 || !(mask >> r & 1)) continue;
        v3 p = *(const v3 *)(a->pose + i * 48 + 36);
        if (dot(sub(p, A), sub(p, A)) > dot(sub(B, A), sub(B, A))) B = p;
    }
    if (len(sub(B, A)) < 0.1f) B = add(A, V(0, -0.1f, 0));
    v3 c = mul(add(A, B), 0.5f);
    limb_part(&l->part[l->parts++], a, handle, mesh, ri, mask, 0, J, c, gone);
    if (region == R_HEAD && U8(hp, 0xB0) == 1) {                                       // a head that is a model of its own
        u32 hh = P32(hp, 0xA8), idx = P32(hp, 0xAC); u8 *hri = (u8 *)P32(hp, 0xA4); Anim h;
        if (hh != handle && (int)idx >= 0 && idx < 4096 && readable(hri, 0x130) && anim_get(hh, &h)) {
            u8 *hm = (u8 *)P32(ADDR(A_HEAD_TABLE) + idx * 0x14, 0xC);
            if (readable(hm, 0x60)) limb_part(&l->part[l->parts++], &h, hh, hm, hri, 0, 1, J, c, 0);
        }
    }
    l->hp = hp; l->ci = ci; l->radius = radius[region]; l->mass = mass[region]; l->half = mul(sub(B, A), 0.5f);
    memcpy(l->orient, hp + 0x10, 36);
    l->pos = l->start = to_world(hp, &c.x);
    l->vel = add(push, V(frand() * 0.8f, 1.6f + frand() * 0.6f, frand() * 0.8f)); l->spin = mul(V(frand(), frand(), frand()), region == R_WAIST ? 2.5f : 9.0f);
    if (region == R_WAIST) l->vel = mul(l->vel, 0.45f);
    l->born = ++g_limb_serial; l->used = 1; l->made = GetTickCount();
    logf_("  limb %d: %s flying, parts=%d, length %.2f, pool=%d", (int)l->born, R_NAME[region], l->parts, len(l->half) * 2, (int)P32(ADDR(A_RI_POOL_FREE), 0));
}
// Blood where a limb hits something. A body in free flight only speeds up downwards; a sudden change of velocity
// means a hit, and the change points away from the surface.
#define MAX_SPLATS 8
static void splat(Limb *l, v3 normal, int big) {
    v3 end = l->half; const float *o = l->orient;
    v3 e = V(end.x * o[0] + end.y * o[3] + end.z * o[6], end.x * o[1] + end.y * o[4] + end.z * o[7], end.x * o[2] + end.y * o[5] + end.z * o[8]);
    float side = dot(unit(e, normal), normal);
    v3 from = l->pos;                                                    // lying flat: the middle; otherwise the end that hit
    if (side > 0.25f) from = sub(from, mul(e, 0.8f)); else if (side < -0.25f) from = add(from, mul(e, 0.8f));
    from = add(from, mul(normal, dot(sub(l->pos, from), normal) + 0.05f));    // level with the middle, so never inside the surface
    v3 into = mul(normal, -1);
    ((void (__cdecl *)(const u8 *, const u8 *, const v3 *, const v3 *, int, int))ADDR(A_BLOOD_SPLAT))(l->hp, (const u8 *)P32(ADDR(A_PLAYER), 0), &from, &into, 1, big ? 5 : 3);
    l->splats++; l->splat_time = GetTickCount();
}
static void limb_impacts(Limb *l) {
    const u8 *body = (const u8 *)P32(ADDR(A_BODY_TABLE), l->body * 4);
    if (!body || !readable(l->hp, 0x340) || U8(l->hp, 0x7E) != 0 || P32(l->hp, 0x32C) != (u32)l->ci) return;
    v3 v = *(const v3 *)(body + 0x1B0), d = sub(v, l->was); float hit = len(d);
    l->was = v;
    if (!l->moving) { l->moving = 1; return; }
    if (!(hit < 1000)) return;
    if (hit > 1.5f && l->splats < MAX_SPLATS && GetTickCount() - l->splat_time > 120) { splat(l, mul(d, 1 / hit), hit > 4.5f || l->mass > 30); l->calm = 0; }
    if (dot(v, v) < 0.09f) { if ((l->calm += F32(ADDR(A_FRAME_TIME), 0)) > 0.5f && !l->settled) { l->settled = 1; splat(l, V(0, 1, 0), 0); } } else l->calm = 0;   // and one where it comes to rest
}

// ---- a star of blood around someone the player takes apart: drops fly out of the body and leave a streak where they land ----
#define MAX_DROPS 192
#define MAX_STARS 8
typedef struct { int used, tip, splash; v3 pos, vel; float wide, length, age; } Drop;    // splash: 1 + which one it belongs to, 0 = the old rays
static Drop g_drop[MAX_DROPS];
static struct { int want; const u8 *hp; v3 at; } g_star[MAX_STARS];
static int g_star_ok;
static float part(void) { return (frand() + 1) * 0.5f; }
static void turn(float a, float *s, float *c) {           // sine and cosine without the C library
    while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f;
    float q = a * 0.25f, z = q * q, sn = q * (1 - z / 6 * (1 - z / 20 * (1 - z / 42))), cs = 1 - z / 2 * (1 - z / 12 * (1 - z / 30));
    for (int i = 0; i < 2; i++) { float t = 2 * sn * cs; cs = 1 - 2 * sn * sn; sn = t; }
    *s = sn; *c = cs;
}
typedef struct { v3 at, normal; u32 object, part, surface; float share; } Touch;
static int trace(v3 a, v3 b, Touch *t) {
    struct { v3 a, b; float r; u32 skip, filter, layer, x, y; } q = { a, b, 0, P32(ADDR(A_PLAYER), 0), ADDR(A_NOT_HUMAN), P32(ADDR(A_TRACE_LAYER), 0), 0, 0 };
    u32 res[3] = { 0, 0, 0x80000000u };
    int hit = ((u32 (__cdecl *)(void *, void *))ADDR(A_TRACE))(&q, res) & 0xFF;
    if (hit) { const u8 *h = (const u8 *)res[0]; if (h && res[1]) { t->at = *(const v3 *)h; t->normal = *(const v3 *)(h + 0x18); t->share = F32(h, 0x24); t->object = P32(h, 0x28); t->part = P32(h, 0x2C); t->surface = P32(h, 0x30); } else hit = 0; }
    ((void (__attribute__((thiscall)) *)(void *))ADDR(A_TRACE_FREE))(res);
    return hit;
}
static u32 g_material; static float g_deep;             // for the next mark: another material and depth; 0 = as the game has them
static int blood_mark(const Touch *t, v3 along, float wide, float length, int spray) {
    u32 table = spray ? A_BLOOD_MEDIUM : A_BLOOD_CLOSE; int n = (int)P32(ADDR(table), 4); const u32 *kinds = (const u32 *)P32(ADDR(table), 0);
    if (n <= 0 || n > 64 || !readable(kinds, (u32)n * 4)) return 0;
    u8 *o = ((u8 *(__attribute__((thiscall)) *)(void *, u32))ADDR(A_OBJ_FIND))((void *)ADDR(A_OBJ_LIST), t->object);
    if (!o) return 0;
    v3 nrm = unit(t->normal, V(0, 1, 0)), out = sub(along, mul(nrm, dot(along, nrm)));
    out = unit(out, V(0, 0, 0)); if (dot(out, out) < 0.5f) { v3 any = nrm.y > 0.9f || nrm.y < -0.9f ? V(1, 0, 0) : V(0, 1, 0); out = unit(sub(any, mul(nrm, dot(any, nrm))), V(1, 0, 0)); }
    v3 side = V(out.y * nrm.z - out.z * nrm.y, out.z * nrm.x - out.x * nrm.z, out.x * nrm.y - out.y * nrm.x);
    u32 dec[40]; memset(dec, 0, sizeof dec);
    ((void (__attribute__((thiscall)) *)(void *))ADDR(A_DECAL_NEW))(dec);
    ((void (__cdecl *)(void *, u32))ADDR(A_DECAL_KIND))(dec, kinds[rnd() % (u32)n]);
    u8 *d = (u8 *)dec;
    *(v3 *)(d + 4) = t->at; *(v3 *)(d + 0x10) = side; *(v3 *)(d + 0x1C) = out; *(v3 *)(d + 0x28) = nrm;
    F32(d, 0x5C) = wide; F32(d, 0x60) = length; if (g_material) P32(d, 0x7C) = g_material; if (g_deep > 0) F32(d, 0x68) = g_deep;
    u32 surface = ((u32 (__attribute__((thiscall)) *)(void *, u32))P32(P32(o, 0), 0x7C))(o, t->surface);
    ((int (__cdecl *)(void *, void *, float, u32, u32, int))ADDR(A_DECAL_PUT))(o, dec, 0.0f, t->part, surface, -1);
    return 1;
}
static u8 *aligned_block(u32 n) { u8 *p = malloc(n + 32); if (!p) return 0; memset(p, 0, n + 32); return (u8 *)(((u32)p + 15) & ~15u); }
static float fabsf_(float v) { return v < 0 ? -v : v; }
// ---- a copy of the game's blood material with a picture of our own; the game's own is not touched ----
static u8 *tex_of(u32 number) { u8 *t = 0; ((void (__cdecl *)(u8 **, u32))ADDR(A_TEXTURE_GET))(&t, number); return t; }
static u32 tex_add(ID3D11ShaderResourceView *v) {        // the game only reads the view out of it
    u32 *tex = calloc(1, 0x100), *o = calloc(1, 32); if (!tex || !o) return 0xFFFFFFFFu;
    tex[6] = (u32)v; ((void *(__attribute__((thiscall)) *)(void *))ADDR(A_TEXTURE_ADD))(o);
    if (o[2] >> 24 != 1 && !(o[2] & 0x1000000u && o[2] != 0xFFFFFFFFu)) return 0xFFFFFFFFu;
    o[0] = ADDR(A_TEXTURE_VT); o[1] = 0xFFFFFFFFu; o[3] = (u32)tex; return tex_of(o[2]) == (u8 *)tex ? o[2] : 0xFFFFFFFFu;
}
static const u8 *blood_material(void) {                  // the one of the fine spray, as the game has it loaded
    int n = (int)P32(ADDR(A_BLOOD_MEDIUM), 4); const u32 *kinds = (const u32 *)P32(ADDR(A_BLOOD_MEDIUM), 0); if (n <= 0 || n > 64 || !readable(kinds, 4)) return 0;
    u32 dec[40]; memset(dec, 0, sizeof dec); ((void (__attribute__((thiscall)) *)(void *))ADDR(A_DECAL_NEW))(dec); ((void (__cdecl *)(void *, u32))ADDR(A_DECAL_KIND))(dec, kinds[0]);
    return ((const u8 *(__cdecl *)(u32))ADDR(A_MATERIAL_GET))(dec[0x7C / 4]);
}
static const u32 H_BUMPS = 0x2808EB90u, H_PICTURE = 0xB27648DCu;
static const u8 *mat_check(const u8 *m, const u8 **tex, const u8 **par) {
    const u8 *d = readable(m, 0x1C) ? (const u8 *)P32(m, 0x18) : 0; if (!readable(d, 0x1C)) return 0;
    int nt = *(const uint16_t *)(d + 0xC), np = U8(d, 0xE); *tex = d + 0x10 + (int)P32(d, 0x10); *par = d + 0x18 + (int)P32(d, 0x18);
    if (nt < 2 || nt > 8 || np < 1 || np > 64 || !readable(*tex, (u32)nt * 12) || !readable(*par, (u32)np * 16)) return 0;
    int got = 0; for (int i = 0; i < nt; i++) { if (P32(*tex, i * 12 + 4) == H_BUMPS) got |= 1; if (P32(*tex, i * 12 + 4) == H_PICTURE) got |= 2; }
    return got == 3 ? d : 0;
}
static u32 mat_make(const u8 *m, const Pic *p) {
    const u8 *tex, *par, *d = mat_check(m, &tex, &par); if (!d) return 0xFFFFFFFFu;
    int nt = *(const uint16_t *)(d + 0xC), np = U8(d, 0xE), room = U8(d, 0xF) > np && U8(d, 0xF) <= 64 ? U8(d, 0xF) : np;
    u8 *n = aligned_block(0x20 + 8 * 12 + 16 + 65 * 16); if (!n) return 0xFFFFFFFFu;
    u8 *D = n + 4, *T = n + 0x20, *C = n + 0x90;
    memcpy(D, d, 0x1C); memcpy(T, tex, (u32)nt * 12); memcpy(C, par, (u32)np * 16); U8(D, 0xF) = (u8)room;
    P32(D, 0x10) = (u32)(T - (D + 0x10)); P32(D, 0x18) = (u32)(C - (D + 0x18)); if (P32(d, 0x14) && P32(d, 0x14) != 0xFFFFFFFFu) P32(D, 0x14) = (u32)(d + 0x14 + (int)P32(d, 0x14) - (D + 0x14));
    for (int i = 0; i < nt; i++) { int bumps = P32(T, i * 12 + 4) == H_BUMPS; if (bumps || P32(T, i * 12 + 4) == H_PICTURE) { u32 x = tex_add(p->view[bumps]); if (x == 0xFFFFFFFFu) return x; P32(T, i * 12) = x; } }
    int tinted = 0; float b = (float)cfg_star_light * 0.0022f;      // at 80 % as dark as the game's own blood, which is tinted to 30 % of a darker picture
    for (int i = 0; i < np; i++) { float *c = (float *)(C + i * 16); if (c[0] > 0.28f && c[0] < 0.32f && c[1] > 0.08f && c[1] < 0.12f && c[2] > 0.08f && c[2] < 0.12f) { c[0] = c[1] = c[2] = b; tinted++; } }    // the game darkens its picture, ours has the final colours
    u8 *o = ((u8 *(__cdecl *)(void))ADDR(A_MATERIAL_NEW))(); if (!o) return 0xFFFFFFFFu;
    ((void (__attribute__((thiscall)) *)(void *, void *))ADDR(A_MATERIAL_DATA))(o, D);
    P32(o, 0x10) = P32(m, 0x10); P32(o, 0x14) = P32(m, 0x14); P32(o, 0xC) |= P32(m, 0xC) & ~3u;
    static int told; if (!told++) logf_("blood material: %d pictures, %d values, colour %s, state %d %d %x", nt, np, tinted ? "set" : "not found", (int)P32(m, 0x10), (int)P32(m, 0x14), P32(m, 0xC));
    return ((u32 (__cdecl *)(void *))ADDR(A_MATERIAL_ADD))(o);
}
static void pics_step(void) {
    if (cfg_star != 1 || !g_star_ok) return;
    if (g_pic_step == 0) {
        static int tries; if (++tries < 60) return;       // let a level settle first
        const u8 *tex, *par, *m = blood_material(), *d = m ? mat_check(m, &tex, &par) : 0; if (!d) { if (tries == 1200) { logf_("blood pictures: the game's blood material looks different, the old marks are used"); InterlockedExchange(&g_pic_step, -1); } return; }
        int nt = *(const uint16_t *)(d + 0xC), srgb = 0;
        for (int i = 0; i < nt; i++) {
            u32 h = P32(tex, i * 12 + 4); if (h != H_BUMPS && h != H_PICTURE) continue;
            u8 *t = tex_of(P32(tex, i * 12)); ID3D11ShaderResourceView *v = readable(t, 0x1C) ? (ID3D11ShaderResourceView *)P32(t, 0x18) : 0; if (!v || !readable(v, 4)) return;   // not loaded yet
            D3D11_SHADER_RESOURCE_VIEW_DESC vd; ID3D11ShaderResourceView_GetDesc(v, &vd);
            if (vd.Format == DXGI_FORMAT_BC1_UNORM_SRGB || vd.Format == DXGI_FORMAT_BC2_UNORM_SRGB || vd.Format == DXGI_FORMAT_BC3_UNORM_SRGB) srgb |= h == H_BUMPS ? 2 : 1;
            logf_("the game's blood picture: format %d%s", (int)vd.Format, h == H_BUMPS ? " (bumps)" : "");
        }
        g_pic_srgb = srgb; InterlockedExchange(&g_pic_step, 1);
    } else if (g_pic_step == 2) {
        const u8 *m = blood_material(); int n = 0; if (!m) return;
        for (int i = 0; i < N_PIC; i++) { g_pic[i].number = g_pic[i].view[0] && g_pic[i].view[1] ? mat_make(m, &g_pic[i]) : 0xFFFFFFFFu; if (g_pic[i].number != 0xFFFFFFFFu) g_pic[n++] = g_pic[i]; }
        for (int i = n; i < N_PIC; i++) g_pic[i].number = 0;
        logf_("blood pictures: %d ready", n); InterlockedExchange(&g_pic_step, n ? 3 : -1);
    }
}
static u32 pic_number(u32 i) { int n = 0; while (n < N_PIC && g_pic[n].number) n++; return n ? g_pic[i % (u32)n].number : 0; }

// ---- the splash on the ground: grows in three steps, over everything that lies there ----
#define MAX_UNDER 6
typedef struct { int used, step, n; float age, size; v3 at, normal, out; u32 pic; Touch under[MAX_UNDER]; } Splash;
static Splash g_splash[MAX_STARS];
static void splash_under(Splash *p, const Touch *t) {
    if (dot(t->normal, p->normal) < 0.6f || fabsf_(dot(sub(t->at, p->at), p->normal)) > 0.45f) return;
    for (int i = 0; i < p->n; i++) if (p->under[i].object == t->object && p->under[i].part == t->part) return;
    if (p->n < MAX_UNDER) { p->under[p->n] = *t; p->under[p->n].at = p->at; p->under[p->n].normal = p->normal; p->n++; }      // one splash, continued on the next thing
}
static int splash_start(v3 at, const Touch *ground, float size) {
    int k = 0; for (int i = 0; i < MAX_STARS; i++) { if (!g_splash[i].used) { k = i; break; } if (g_splash[i].age > g_splash[k].age) k = i; }
    Splash *p = &g_splash[k]; memset(p, 0, sizeof *p); p->used = 1; p->at = ground->at; p->normal = unit(ground->normal, V(0, 1, 0)); p->size = 4.2f * size * (0.88f + 0.27f * part()); p->pic = rnd() >> 8;
    float s, c; turn(frand() * 3.1415926f, &s, &c); v3 out = V(s, 0, c); p->out = unit(sub(out, mul(p->normal, dot(out, p->normal))), V(1, 0, 0));
    p->under[0] = *ground; p->n = 1;
    v3 side = V(p->out.y * p->normal.z - p->out.z * p->normal.y, p->out.z * p->normal.x - p->out.x * p->normal.z, p->out.x * p->normal.y - p->out.y * p->normal.x), top = add(p->at, mul(p->normal, 0.4f));
    for (int i = 0; i < 12; i++) {
        float r = p->size * (i & 1 ? 0.2f : 0.38f); turn((float)i * 0.5235988f, &s, &c); v3 to = add(p->at, add(mul(side, s * r), mul(p->out, c * r))); Touch t;
        if (!trace(top, add(to, mul(p->normal, 0.4f)), &t) && trace(add(to, mul(p->normal, 0.4f)), sub(to, mul(p->normal, 0.45f)), &t)) splash_under(p, &t);      // not through walls
    }
    (void)at; return k;
}
static void splash_frame(Splash *p, float dt) {
    static const float WHEN[3] = { 0.05f, 0.16f, 0.30f }, SIZE[3] = { 0.40f, 0.70f, 1.0f };
    p->age += dt;
    while (p->step < 3 && p->age >= WHEN[p->step]) {
        float s, c; turn(1.9f * (float)p->step, &s, &c); v3 n = p->normal, o = p->out, side = V(o.y * n.z - o.z * n.y, o.z * n.x - o.x * n.z, o.x * n.y - o.y * n.x), out = add(mul(o, c), mul(side, s));
        g_material = pic_number(p->pic + (u32)p->step); g_deep = 1.1f;
        for (int i = 0; i < p->n; i++) blood_mark(&p->under[i], out, p->size * SIZE[p->step], p->size * SIZE[p->step], 1);
        g_material = 0; g_deep = 0; p->step++;
    }
    if (p->age > 3) p->used = 0;
}
static void star_want(const u8 *hp, v3 at) {
    if (!cfg_star || !g_star_ok || !U8(ADDR(A_BLOOD_ALLOWED), 0) || (P32(hp, 0xB4) & 0x20)) return;
    for (int i = 0; i < MAX_STARS; i++) if (!g_star[i].want) { g_star[i].want = 1; g_star[i].hp = hp; g_star[i].at = at; return; }
}
static void star_start(v3 at) {
    static DWORD last; static int crowd, told; DWORD now = GetTickCount(); crowd = now - last < 1000 ? crowd + 1 : 0; last = now;
    float size = (float)cfg_star_size * 0.01f, high = 1.2f; Touch t;
    int down = trace(at, add(at, V(0, -5, 0)), &t); if (down) high = 5 * t.share;
    if (high < 0.15f) high = 0.15f;
    if (g_pic_step == 3) {                               // our own pictures: a splash on the ground, and drops for the walls and things around
        int own = down && high < 3 ? splash_start(at, &t, size) + 1 : MAX_STARS + 1, made = 0;
        int spray = cfg_blood ? ((effect_find_t)ADDR(A_EFFECT_FIND))("wep_hammer_impact_flesh") : -1; float turn0 = part() * 6.2831853f;
        for (int i = 0; i < 16; i++) {
            float a = turn0 + ((float)i + frand() * 0.4f) * 0.3926991f, s, c; turn(a, &s, &c);
            if (spray >= 0 && !(i & 1) && (!crowd || i < 6)) {
                float m[9] = { c, 0, -s, -s * 0.5f, 0.8660254f, -c * 0.5f, s * 0.8660254f, 0.5f, c * 0.8660254f }; v3 from = add(at, mul(V(s, 0.35f, c), 0.22f));
                ((effect_play_t)ADDR(A_EFFECT_PLAY))(spray, &from, m, 0, -1, -1, -1, 1.0f, 0, 0);
            }
            Drop *d = 0; for (int j = 0; j < MAX_DROPS && !d; j++) if (!g_drop[j].used) d = &g_drop[j];
            if (!d) break;
            float quick = (3.0f + 3.0f * part()) * (size > 1.5f ? 1.5f : size), up = 0.3f + 2.4f * part();
            memset(d, 0, sizeof *d); d->used = 1; d->splash = own; d->pos = at; d->vel = V(s * quick, up, c * quick); d->wide = d->length = (0.6f + 0.7f * part()) * size; made++;
        }
        if (told < 12) { told++; logf_("  blood splash: %.1f m wide, on %d thing(s), %.2f m above the ground, %d drops", own <= MAX_STARS ? g_splash[own - 1].size : 0, own <= MAX_STARS ? g_splash[own - 1].n : 0, high, made); }
        return;
    }
    if (down && high < 3) { float s, c; turn(frand() * 3.1415926f, &s, &c); blood_mark(&t, V(s, 0, c), 1.5f * size, 1.5f * size, 0); }
    int rays = 8 + (int)(rnd() % 3), each = crowd > 2 ? 2 : 3, made = 0; float first = part() * 6.2831853f;     // many at once: fewer drops, the game keeps 256 marks in all
    int burst = cfg_blood ? ((effect_find_t)ADDR(A_EFFECT_FIND))("wep_hammer_impact_flesh") : -1;
    for (int i = 0; i < rays; i++) {
        float a = first + ((float)i + frand() * 0.22f) * 6.2831853f / (float)rays, reach = (1.7f + part() * 0.9f) * (i & 1 ? 0.72f : 1.0f) * size, s, c;
        turn(a, &s, &c);
        if (burst >= 0 && (crowd ? i < 3 : 1)) {           // the spray itself, away from the body
            float m[9] = { c, 0, -s, -s * 0.5f, 0.8660254f, -c * 0.5f, s * 0.8660254f, 0.5f, c * 0.8660254f }; v3 from = add(at, mul(V(s, 0.35f, c), 0.22f));
            ((effect_play_t)ADDR(A_EFFECT_PLAY))(burst, &from, m, 0, -1, -1, -1, 1.0f, 0, 0);
        }
        for (int k = 3 - each; k < 3; k++) {
            static const float FAR_[3] = { 0.36f, 0.68f, 1.0f }, WIDE[3] = { 0.50f, 0.34f, 0.42f }, LONG[3] = { 1.15f, 1.05f, 1.0f };
            Drop *d = 0; for (int j = 0; j < MAX_DROPS && !d; j++) if (!g_drop[j].used) d = &g_drop[j];
            if (!d) break;
            float up = -0.7f + 3.1f * FAR_[k] + part() * 0.3f, fall = (up + fsqrt(up * up + 2 * 9.81f * high)) / 9.81f, speed = reach * FAR_[k] / fall; turn(a + frand() * 0.035f, &s, &c);
            memset(d, 0, sizeof *d); d->used = 1; d->tip = k == 2; d->pos = at; d->vel = V(s * speed, up, c * speed);
            d->wide = WIDE[k] * size * (0.85f + 0.3f * part()); d->length = LONG[k] * (0.85f + 0.3f * part()) * reach / 2.1f; made++;
        }
    }
    if (told < 12) { told++; logf_("  blood star: %d rays, %d drops, %.2f m above the ground", rays, made, high); }
}
static void star_frame(void) {
    pics_step();
    for (int i = 0; i < MAX_STARS; i++) if (g_star[i].want) { g_star[i].want = 0; star_start(g_star[i].at); }
    float dt = F32(ADDR(A_FRAME_TIME), 0); if (!(dt > 0)) return; if (dt > 0.1f) dt = 0.1f;
    for (int i = 0; i < MAX_STARS; i++) if (g_splash[i].used) splash_frame(&g_splash[i], dt);
    static int landed, told;
    for (int i = 0; i < MAX_DROPS; i++) {
        Drop *d = &g_drop[i]; if (!d->used) continue;
        v3 to = add(d->pos, V(d->vel.x * dt, d->vel.y * dt - 0.5f * 9.81f * dt * dt, d->vel.z * dt)); Touch t;
        if (trace(d->pos, to, &t)) {
            d->used = 0; v3 along = d->vel; if (t.normal.y > 0.5f) along.y = 0;
            if (d->splash) {
                Splash *p = d->splash <= MAX_STARS && g_splash[d->splash - 1].used ? &g_splash[d->splash - 1] : 0; v3 off = p ? sub(t.at, p->at) : V(0, 0, 0);
                if (p && dot(t.normal, p->normal) > 0.6f && fabsf_(dot(off, p->normal)) < 0.4f) continue;        // the ground has its splash already
                g_material = pic_number(rnd() >> 8); g_deep = 0.4f; blood_mark(&t, along, d->wide, d->wide * (1.0f + 0.35f * part()), 1); g_material = 0; g_deep = 0; continue;
            }
            if (blood_mark(&t, along, d->wide, d->length, d->tip) && ++landed && told < 3) { told++; logf_("  blood star: a drop landed after %.2f s", d->age); }
            continue;
        }
        d->pos = to; d->vel.y -= 9.81f * dt; if ((d->age += dt) > 3) d->used = 0;
    }
}
static int same(u32 at, const char *bytes, int n) { return readable((const void *)ADDR(at), (u32)n) && !memcmp((const void *)ADDR(at), bytes, (size_t)n); }
static void star_check(void) {
    g_star_ok = same(A_TRACE, "\x55\x8B\xEC\x83\xE4\xF0\x81\xEC\x14", 9) && same(A_TRACE_FREE, "\x56\x8B\xF1\x8B\x46\x08\xC7\x46\x04", 9) && same(A_NOT_HUMAN, "\x8B\x44\x24\x04\x80\x78\x7E\x00", 8)
        && same(A_DECAL_NEW, "\x83\xEC\x10\xF3\x0F\x7E\x05", 7) && same(A_DECAL_KIND, "\x8B\x44\x24\x08\x83\xF8\xFF", 7) && same(A_DECAL_PUT, "\x81\xEC\x28\x01\x00\x00\x80\x3D", 8);
    if (g_star_ok && !(same(A_MATERIAL_GET, "\x8B\x4C\x24\x04\x8B\xC1\x25", 7) && same(A_MATERIAL_NEW, "\x6A\x1C\xE8", 3) && same(A_MATERIAL_DATA, "\x8B\x44\x24\x04\x89\x41\x18\x85", 8) && same(A_MATERIAL_ADD, "\x51\x56\x57\x8B\x7C\x24\x10", 7)
        && same(A_TEXTURE_GET, "\x8B\x54\x24\x08\x83\xFA\xFF", 7) && same(A_TEXTURE_ADD, "\x56\x8B\xF1\x6A\x00\xB9", 6))) InterlockedExchange(&g_pic_step, -1);
    if (cfg_star) logf_("blood star: %s, size %d%%", g_star_ok ? "on" : "not possible with this version of the game", cfg_star_size);
}

// ---- casings: a small brass model built here, moved by the game's physics, drawn by the game's renderer ----
#define MAX_SHELLS 120
#define SEG 16
#define MAX_BANDS 12
typedef struct { float z0, r0, z1, r1, nz, nr; } Band;   // a ring of the model, from the back to the mouth; thousandths of a metre
typedef struct {
    const char *name, *label; float len, r;              // whole length and thickest radius, in metres
    int bands, metal; Band band[MAX_BANDS];              // how many rings, and how many of them are brass: the rest is plastic
    int snd, snds; float gain;                           // its sounds: first, how many, how much louder than recorded
} Kind;
static const Kind KIND[N_KIND] = {
    { "pistol_casing", ".45", 0.0228f, 0.0060f, 10, 10, {        // .45 ACP
        { 0.1f, 0.0f, 0.1f, 2.5f, -1, 0 }, { 0.0f, 2.5f, 0.0f, 6.0f, -1, 0 }, { 0.0f, 6.0f, 1.2f, 6.0f, 0, 1 }, { 1.2f, 6.0f, 1.2f, 5.0f, 1, 0 }, { 1.2f, 5.0f, 2.3f, 5.0f, 0, 1 },
        { 2.3f, 5.0f, 3.3f, 6.0f, -0.707f, 0.707f }, { 3.3f, 6.0f, 22.8f, 6.0f, 0, 1 }, { 22.8f, 6.0f, 22.8f, 5.3f, 1, 0 }, { 22.8f, 5.3f, 4.0f, 5.3f, 0, -1 }, { 4.0f, 5.3f, 4.0f, 0.0f, 1, 0 } }, 0, 5, 1 },
    { "rifle_casing", "5.56", 0.0447f, 0.0048f, 12, 12, {       // 5.56x45: tapered body, shoulder, narrow neck
        { 0.1f, 0.0f, 0.1f, 2.2f, -1, 0 }, { 0.0f, 2.2f, 0.0f, 4.8f, -1, 0 }, { 0.0f, 4.8f, 1.1f, 4.8f, 0, 1 }, { 1.1f, 4.8f, 1.1f, 4.2f, 1, 0 }, { 1.1f, 4.2f, 2.0f, 4.2f, 0, 1 },
        { 2.0f, 4.2f, 3.1f, 4.79f, -0.473f, 0.881f }, { 3.1f, 4.79f, 36.5f, 4.5f, 0.009f, 1 }, { 36.5f, 4.5f, 39.6f, 3.21f, 0.384f, 0.923f }, { 39.6f, 3.21f, 44.7f, 3.21f, 0, 1 },
        { 44.7f, 3.21f, 44.7f, 2.85f, 1, 0 }, { 44.7f, 2.85f, 14.0f, 2.85f, 0, -1 }, { 14.0f, 2.85f, 14.0f, 0.0f, 1, 0 } }, 5, 5, 1 },
    { "shotgun_shell", "12 gauge", 0.0700f, 0.0112f, 12, 7, {   // 12 gauge, 2 3/4", fired: brass head, red plastic hull, open mouth
        { 0.1f, 0.0f, 0.1f, 3.0f, -1, 0 }, { 0.0f, 3.0f, 0.0f, 11.2f, -1, 0 }, { 0.0f, 11.2f, 1.8f, 11.2f, 0, 1 }, { 1.8f, 11.2f, 1.8f, 10.3f, 1, 0 }, { 1.8f, 10.3f, 13.2f, 10.3f, 0, 1 },
        { 13.2f, 10.3f, 14.0f, 10.0f, 0.351f, 0.936f }, { 14.0f, 10.0f, 14.0f, 9.8f, 1, 0 },
        { 14.0f, 9.9f, 63.0f, 9.9f, 0, 1 }, { 63.0f, 9.9f, 70.0f, 9.5f, 0.057f, 0.998f }, { 70.0f, 9.5f, 70.0f, 8.8f, 1, 0 }, { 70.0f, 8.8f, 17.0f, 8.8f, 0, -1 }, { 17.0f, 8.8f, 17.0f, 0.0f, 1, 0 } }, 10, 9, 3 } };
typedef struct {
    int weapon, kind; const char *label; const int *on;  // weapon number in the game's tables, what it throws, its setting
    float eject[3], out;                                 // used when the gun has no ejection point of its own; extra distance to the right of the point
    float right, up, fwd;                                // how it is thrown, metres per second
    int sideways, pump;                                  // the ejection point is turned: it looks out of the side of the gun; let go when pumped
} Gun;
static const Gun GUN[] = {
    { 5,  0, "pistol",      &cfg_shells,        { 0.026f, 0.096f, 0.167f }, 0,      1.8f, 1.8f, -0.3f, 0, 0 },     // edf_pistol
    { 6,  1, "rifle",       &cfg_shell_rifle,   { 0.0f, 0.132f, 0.265f },   0.025f, 2.5f, 1.5f, -0.2f, 0, 0 },     // m16
    { 20, 2, "shotgun",     &cfg_shell_shotgun, { 0.021f, 0.122f, 0.106f }, 0,      2.0f, 1.4f, -0.5f, 1, 1 },     // shotgun
    { 7,  2, "Peacekeeper", &cfg_shell_peace,   { 0.0f, 0.056f, -0.119f },  0.035f, 2.4f, 1.5f, -0.3f, 0, 0 } };   // autoblaster
#define N_GUN ((int)(sizeof GUN / sizeof *GUN))
typedef struct { const u8 *gun; int used, kind, body, sounds; const void *rigid; u8 *mi; u32 born, serial, last_hit; v3 pos, vel, spin, was; float orient[9]; } Shell;
static Shell g_shell[MAX_SHELLS];
static u32 g_shell_serial;
static u8 *g_shell_mesh[N_KIND]; static int g_shell_state[N_KIND];      // 0 = not built yet, 1 = ready, -1 = failed
static v3 g_player_was, g_player_vel;

static void put(u8 *b, u32 at, const u32 *v, int n) { memcpy(b + at, v, n * 4); }
static u8 norm8(float v) { return (u8)(127.5f + 127.0f * v); }
static int shell_model(int kind) {                       // the same layout as the game's own model files, made in memory
    const Kind *K = &KIND[kind]; const Band *band = K->band;
    const u32 nm = K->metal < K->bands ? 2 : 1;            // materials
    const u32 NV = (u32)K->bands * (SEG + 1) * 2, NI = NV + ((u32)K->bands - nm) * 2, VAT = (16 + NI * 2 + 15) & ~15u, GSIZE = VAT + NV * 24 + 4;
    const u32 MESH = 0x74 + 20 * (nm - 1), MAP = (0x80 + MESH + 15) & ~15u, TAB = (MAP + 8 + 4 * nm + 15) & ~15u, MAT0 = TAB + 16, MAT1 = MAT0 + 0x190, NAMES = MAT1 + (nm - 1) * 0x1E0, CSIZE = NAMES + 0x58;
    const u32 HASH = 0xCA5E0045u; float k = (float)cfg_shell_size * 0.01f, reach = 0.15f;
    u8 *c = aligned_block(CSIZE), *g = aligned_block(GSIZE); if (!c || !g) return 0;
    uint16_t *ix = (uint16_t *)(g + 16); int n = 0;
    for (int b = 0; b < K->bands; b++) for (int i = 0; i <= SEG; i++) for (int e = 0; e < 2; e++) {
        int v = (b * (SEG + 1) + i) * 2 + e; u8 *o = g + VAT + v * 24;
        static const float cs[5] = { 1, 0.92388f, 0.70711f, 0.38268f, 0 };
        int q = i & 15, t = q & 3; float cx = cs[t], sx = cs[4 - t], x, y;     // sixteen steps around
        switch (q >> 2) { case 0: x = cx; y = sx; break; case 1: x = -sx; y = cx; break; case 2: x = -cx; y = -sx; break; default: x = sx; y = -cx; }
        float R = (e ? band[b].r0 : band[b].r1) * 0.001f * k, z = ((e ? band[b].z0 : band[b].z1) * 0.001f - K->len / 2) * k;
        F32(o, 0) = x * R; F32(o, 4) = y * R; F32(o, 8) = z;
        o[12] = norm8(x * band[b].nr); o[13] = norm8(y * band[b].nr); o[14] = norm8(band[b].nz); o[15] = 127;
        o[16] = norm8(-y); o[17] = norm8(x); o[18] = 127; o[19] = 255;
        *(short *)(o + 20) = 512; *(short *)(o + 22) = 512;
        if (b && b != K->metal && !i && !e) { ix[n] = ix[n - 1]; n++; ix[n++] = (uint16_t)v; }    // jump to the next band
        ix[n++] = (uint16_t)v;
    }
    P32(g, 0) = HASH; P32(g, GSIZE - 4) = HASH;
    const u32 head[] = { 0xC0FFEE11u, 5, 0x80, 0, MAP, 0, TAB, 0, nm, 0, NAMES, 0, 1, 0, NAMES + 0x50, 0, NAMES + 0x54, 0, 0, 0, 0, 0, 0xFFFFFFFFu, 0 };
    const u32 mesh[] = { 6, HASH, MESH, GSIZE, 1, 0, NV, 0x00012118u, 0, NI, 0, 0x00000002u | nm << 16 };
    const u32 v1 = (u32)K->metal * (SEG + 1) * 2, i1 = v1 + ((u32)K->metal - 1) * 2;      // where the brass ends
    const u32 part[] = { 0, 0, i1, 0, v1 - 1, 1, i1, NI - i1, v1, NV - 1 }, map[] = { 0x10, nm };
    const u32 mat[] = { 0x190, 0x3BB22538u /* rfg-metal */, 0xCA5E0046u, 0, 0x12080003u, 0, 0, 0,
        0, 0x2808EB90u /* normal map */, 0, 19, 0xE848C9CAu /* specular */, 1, 19, 0x69B48F91u /* diffuse */, 2,
        0x08CC10EFu, 0xC51059A6u, 0x73A62825u, 0x57AF8C9Fu, 0xFEC96B43u, 0xF8A8CC6Du, 0x61A19DD7u, 0x03E0B860u };
    const u32 mat2[] = { 0x1E0, 0x10D45A88u /* rfg-nodecal */, 0xCA5E0047u, 0, 0x160C0003u, 0, 0, 0,
        19, 0x69B48F91u, 0, 0, 0x2808EB90u, 1, 19, 0xE848C9CAu, 2,
        0x08CC10EFu, 0x39E923FEu, 0xA0E07244u, 0xC51059A6u, 0x73A62825u, 0x9F9A4F60u, 0x436006F2u, 0xDA695748u, 0x57AF8C9Fu, 0xF8A8CC6Du, 0x61A19DD7u, 0x03E0B860u };
    static const float par2[12][4] = { { 25 }, { 1 }, { 1 }, { 1, 1, 1, 1 }, { 0.45f }, { 0 }, { 1 }, { 1 }, { 1 }, { 1 }, { 1 }, { 0.62f, 0.035f, 0.03f, 1 } };   // slightly glossy red
    static const float par[8][4] = { { 60 }, { 1.0f, 0.86f, 0.55f, 1 }, { 2.0f }, { 1 }, { 4.0f }, { 1 }, { 1 }, { 0.80f, 0.56f, 0.22f, 1 } };
        // shine width, shine colour, shine strength, bumps, metal shine, tiling, tiling, brass
    put(c, 0, head, 24); put(c, 0x80, mesh, 12); P32(c, 0xB0) = nm;
    for (int i = 0; i < 3; i++) { F32(c, 0xC0 + 4 * i) = -reach; F32(c, 0xCC + 4 * i) = reach; }     // generous, so it is not skipped as too small
    put(c, 0xDC, part, 5 * (int)nm); P32(c, 0x80 + MESH - 4) = HASH; put(c, MAP, map, 2); P32(c, TAB) = MAT0; put(c, MAT0, mat, 25); memcpy(c + MAT0 + 0x70, par, sizeof par);
    if (nm > 1) { P32(c, TAB + 8) = MAT1; put(c, MAT1, mat2, 29); memcpy(c + MAT1 + 0x80, par2, sizeof par2); }
    memcpy(c + NAMES, "flat-normalmap.tga\0misc-white.tga", 34);
    g_shell_mesh[kind] = ((u8 *(__cdecl *)(const char *, void *, u32, void *, u32))ADDR(A_MESH_LOAD))(K->name, c, CSIZE, g, GSIZE);   // the blocks stay: the game keeps using them
    return g_shell_mesh[kind] != 0;
}
static void shell_remove(Shell *s) {
    if (s->body != -1 && (const void *)P32(ADDR(A_BODY_TABLE), s->body * 4) == s->rigid) body_destroy(s->body);
    if (s->mi) ((void (__attribute__((thiscall)) *)(void *))P32(P32(s->mi, 0), 4))(s->mi);
    s->body = -1; s->mi = 0; s->used = 0;
}
static float shell_ball(const Shell *s) { float r = KIND[s->kind].r * (float)cfg_shell_size * 0.01f; return r < 0.012f ? 0.012f : r; }   // very thin things slip through the ground
static int shell_start(Shell *s) {
    const Kind *K = &KIND[s->kind]; int *state = &g_shell_state[s->kind];
    if (!*state) { *state = shell_model(s->kind) ? 1 : -1; logf_("casings: %s model %s", K->label, *state > 0 ? "ready" : "was refused by the game, turned off"); }
    if (*state < 0 || (int)P32(ADDR(A_MI_POOL_FREE), 0) < 40) return 0;
    static u8 info[0x120] __attribute__((aligned(16)));
    memset(info, 0, sizeof info);
    ((void (__attribute__((thiscall)) *)(void *))ADDR(A_BODY_INIT))(info);
    float half = K->len * 0.5f * (float)cfg_shell_size * 0.01f;
    if (half > 0.02f) half -= shell_ball(s) - 0.004f;                                     // the round ends reach past the model
    P32(info, 0x00) = P32(ADDR(A_RAGDOLL_FILTER), 0);
    memcpy(info + 4, &s->pos, 12); memcpy(info + 0x10, s->orient, 36);
    F32(info, 0x48) = half; F32(info, 0x54) = -half; F32(info, 0x58) = shell_ball(s);
    F32(info, 0x5C) = 2.0f; F32(info, 0x60) = 0.05f; F32(info, 0x64) = 40.0f; F32(info, 0x68) = 40.0f;
    F32(info, 0x6C) = 0.5f; F32(info, 0x70) = 0.6f; F32(info, 0x74) = 0.35f;
    for (int i = 0; i < 3; i++) F32(info, 0x7C + 16 * i) = 2e-4f;
    P32(info, 0xAC) |= 1; P32(info, 0xE4) = 6; P32(info, 0xFC) = 2;
    s->body = ((int (__cdecl *)(void *))ADDR(A_BODY_CREATE))(info);
    if (s->body == -1) return 0;
    s->rigid = (const void *)P32(ADDR(A_BODY_TABLE), s->body * 4);
    ((void (__cdecl *)(int, const v3 *))ADDR(A_BODY_LINVEL))(s->body, &s->vel);
    ((void (__cdecl *)(int, const v3 *))ADDR(A_BODY_ANGVEL))(s->body, &s->spin);
    s->was = s->vel;
    u8 *mi = ((u8 *(__cdecl *)(void))ADDR(A_MI_CREATE))(); if (!mi) return 0;
    s->mi = mi;
    ((u32 (__attribute__((thiscall)) *)(void *, u32, u32, u32))P32(P32(mi, 0), 0x58))(mi, P32(g_shell_mesh[s->kind], 8), P32(g_shell_mesh[s->kind], 0x10), 0);
    *(uint16_t *)(mi + 0x40) &= (uint16_t)~0x140;                        // too small to need shadows
    memcpy(mi + 0x2C, &s->pos, 12); memcpy(mi + 8, s->orient, 36);
    ((void (__attribute__((thiscall)) *)(void *))ADDR(A_RI_BOUNDS))(mi);
    return 1;
}
static void shell_sound(Shell *s, float hit) {
    static int last = -1; v3 d = sub(s->pos, *(const v3 *)(P32(ADDR(A_PLAYER), 0) + 4)); float far2 = dot(d, d);
    if (cfg_shell_vol <= 0 || !(far2 < 25 * 25)) return;
    float loud = hit > 2.5f ? 1 : 0.25f + 0.3f * hit; if (s->sounds) loud *= 0.5f;
    const Kind *K = &KIND[s->kind]; int k = K->snd + (int)(rnd() % (u32)K->snds); if (k == last) k = K->snd + (k - K->snd + 1) % K->snds;
    last = k; s->sounds++; s->last_hit = P32(ADDR(A_CLOCK_MS), 0);
    sound_loud(S_SHELL + k, (float)cfg_shell_vol * 0.01f * K->gain * loud / (1 + far2 / 30));
}
static void shell_retire(u32 now, u32 life) {            // let the oldest one go at the next frame
    Shell *old = 0;
    for (int i = 0; i < MAX_SHELLS; i++) if (g_shell[i].used && now - g_shell[i].born < life && (!old || g_shell[i].serial < old->serial)) old = &g_shell[i];
    if (old) old->born = now - life;
}
// The rifle's muzzle flash also draws flat casings: the last of its ten parts. With real ones they are left out.
static int fx_trim(u8 *v) {
    #define AT(o) ((const char *)(P32(v, o) < 0x10000 ? (u32)v + P32(v, o) : P32(v, o)))      // offsets become addresses once loaded
    if (P32(v, 0) != 0x57423137u || P32(v, 0x50) != 10 || strncmp(AT(0x18), "wep_edf_rifle_muzzle_flash_a", 28)) return 0;
    u32 part = (u32)AT(0x58) + 9 * 0x3C8 - (u32)v;
    if (strcmp(AT(part), "p_bullet_casings_01")) return 0;
    #undef AT
    P32(v, 0x50) = 9; logf_("casings: the rifle's flat ones are left out");
    return 1;
}
static void __cdecl on_fx_load(u8 *self, u32 *args) { (void)self; if (args[0] && cfg_shells && cfg_shell_rifle) fx_trim((u8 *)args[0]); }
static int g_fx_checked;
static void fx_trim_loaded(void) {                       // in case the effects were loaded before this mod
    const u8 *list = (const u8 *)P32(ADDR(A_FX_LIST), 0); if (!readable(list, 0x40)) return;
    const u32 *a = (const u32 *)P32(list, 0x34); int n = (int)P32(list, 0x3C); if (n <= 0 || n > 20000 || !readable(a, (u32)n * 4)) return;
    for (int i = 0; i < n; i++) if (readable((void *)a[i], 0x20)) { u8 *v = (u8 *)P32(a[i], 0x10); if (readable(v, 0x100) && fx_trim(v)) return; }
}
static void shell_throw(u8 *w, int which, int mine);
typedef struct { u8 *gun; u32 handle, fired; int which, mine; } Pump;       // shots whose casing comes out a moment later
static Pump g_pump[16];
static void pumps_frame(u32 now) {
    for (int i = 0; i < 16; i++) {
        Pump *q = &g_pump[i]; if (!q->gun) continue;
        u32 age = now - q->fired; if (age < (u32)cfg_shell_pump) continue;
        u8 *gun = q->gun; q->gun = 0;
        if (age < (u32)cfg_shell_pump + 2000 && ((void *(__attribute__((thiscall)) *)(void *, u32))ADDR(A_OBJ_FIND))((void *)ADDR(A_OBJ_LIST), q->handle) == gun) shell_throw(gun, q->which, q->mine);
    }
}
static void shells_frame(const u8 *player) {             // with g_lock held, physics not running
    u32 now = P32(ADDR(A_CLOCK_MS), 0), life = (u32)cfg_shell_secs * 1000;
    float dt = F32(ADDR(A_FRAME_TIME), 0); v3 at = *(const v3 *)(player + 4), mv = sub(at, g_player_was);
    g_player_vel = dt > 0.0005f && dot(mv, mv) < 25 ? mul(mv, 1 / dt) : V(0, 0, 0); g_player_was = at;
    if (dot(g_player_vel, g_player_vel) > 30 * 30) g_player_vel = V(0, 0, 0);
    pumps_frame(now);
    if ((int)P32(ADDR(A_MI_POOL_FREE), 0) < 44) shell_retire(now, life);     // a busy place: make room for the next one
    for (int i = 0; i < MAX_SHELLS; i++) {
        Shell *s = &g_shell[i]; if (!s->used) continue;
        u32 age = now - s->born;
        if (age >= life) { shell_remove(s); continue; }                    // also when the clock was set back by loading a game
        if (s->body == -1) { if (!shell_start(s)) { static int told; if (!told++) logf_("casings: the game refused one"); shell_remove(s); } continue; }
        const u8 *body = (const u8 *)P32(ADDR(A_BODY_TABLE), s->body * 4);
        if (!body || body != s->rigid) { shell_remove(s); continue; }      // the game cleared its physics world
        ((void (__cdecl *)(int, v3 *, float *))ADDR(A_BODY_GET))(s->body, &s->pos, s->orient);
        v3 d = sub(s->pos, at); if (!(dot(d, d) < 1e4f)) { shell_remove(s); continue; }
        v3 v = *(const v3 *)(body + 0x1B0), jump = sub(v, s->was); float hit = len(jump); s->was = v;
        if (hit > 0.8f && hit < 100 && age > 60 && s->sounds < 2 && (!s->sounds || now - s->last_hit > 90)) {
            shell_sound(s, hit);
            static int told[N_KIND]; if (told[s->kind] < 3) { told[s->kind]++; logf_("casing %d: landed after %d ms, %.1f m from the player, %+.2f m", (int)s->serial, (int)age, len(d), d.y); }
        }
        float left = (float)(life - age), shrink = left < 250 ? left / 250 : 1; float *m = (float *)(s->mi + 8);
        v3 p = s->pos; p.y -= shell_ball(s) - KIND[s->kind].r * (float)cfg_shell_size * 0.01f;         // the physics shape is a little thicker than the model
        memcpy(s->mi + 0x2C, &p, 12); for (int q = 0; q < 9; q++) m[q] = s->orient[q] * shrink;
        *(uint16_t *)(s->mi + 0x40) = (uint16_t)((*(uint16_t *)(s->mi + 0x40) & ~0x10) | 1);
        ((void (__cdecl *)(void *))ADDR(A_MOVED))(s->mi);
    }
}
static void shell_throw(u8 *w, int which, int mine) {
    const Gun *K = &GUN[which]; v3 gun = *(const v3 *)(w + 4);
    v3 at; float m[9]; int from_tag = 0;
    if (U8(w, 0xB8)) {                                                   // all of these guns have a point for this
        u32 *vt = (u32 *)P32(w, 0); int tag = ((int (__attribute__((thiscall)) *)(void *, const char *))vt[0x34 / 4])(w, "shell_eject");
        if (tag >= 0) {
            ((u32 (__attribute__((thiscall)) *)(void *, int, v3 *, float *, u32, u32))vt[0x38 / 4])(w, tag, &at, m, 0, 0);
            v3 d = sub(at, gun); from_tag = dot(d, d) < 4;
        }
    }
    if (from_tag && K->sideways) { float t[9]; memcpy(t, m, 36); for (int q = 0; q < 3; q++) { m[q] = t[6 + q]; m[6 + q] = -t[q]; } }
    if (!from_tag) { memcpy(m, w + 0x10, 36); at = to_world(w, K->eject); }
    at = add(at, mul(V(m[0], m[1], m[2]), K->out));
    EnterCriticalSection(&g_lock);
    Shell *s = 0; int busy = 0; u32 now = P32(ADDR(A_CLOCK_MS), 0);
    for (int i = 0; i < MAX_SHELLS; i++) if (g_shell[i].used) { busy++; if (g_shell[i].gun == w && now - g_shell[i].born < 40) { LeaveCriticalSection(&g_lock); return; } } else if (!s) s = &g_shell[i];   // one shot, one casing
    if (busy > MAX_SHELLS - 6) shell_retire(now, (u32)cfg_shell_secs * 1000);
    if (s) {
        memset(s, 0, sizeof *s); s->body = -1; s->used = 1; s->gun = w; s->kind = K->kind; s->serial = ++g_shell_serial; s->born = now;
        v3 right = V(m[0], m[1], m[2]), up = V(m[3], m[4], m[5]), fwd = V(m[6], m[7], m[8]);
        s->pos = at; memcpy(s->orient, m, 36);
        s->vel = add(add(mul(right, K->right + frand() * 0.4f), mul(up, K->up + frand() * 0.3f)), mul(fwd, K->fwd + frand() * 0.25f));
        if (mine) s->vel = add(s->vel, g_player_vel);
        s->spin = add(add(mul(up, 14 + frand() * 6), mul(right, frand() * 8)), mul(fwd, frand() * 4));
        static int told[8]; if (told[which] < 3) { told[which]++; logf_("casing %d: %s %s shot, %s", (int)s->serial, mine ? "player's" : "someone else's", K->label, from_tag ? "from the gun's ejection point" : "from a guessed point"); }
    }
    LeaveCriticalSection(&g_lock);
}

static void __cdecl on_weapon_fire(u8 *w, u32 *args) {
    (void)args;
    const u8 *info = (const u8 *)P32(w, 0x148), *player = (const u8 *)P32(ADDR(A_PLAYER), 0);
    if (!info || !player || U8(ADDR(A_IS_MULTIPLAYER), 0)) return;
    u32 id = P32(info, 8) == 151 ? 5 : P32(info, 8);    // 151: the dual pistols mod's weapon; its left pistol fires from its own place
    int which = -1; for (int k = 0; k < N_GUN; k++) if (id == (u32)GUN[k].weapon) which = k;
    if (which < 0 || !cfg_shells || !*GUN[which].on || g_shell_state[GUN[which].kind] < 0) return;
    int mine = P32(w, 0x13C) == P32(player, 0x6C); v3 off = sub(*(const v3 *)(w + 4), *(const v3 *)(player + 4));
    if (!mine && (!cfg_shell_npc || !(dot(off, off) < 30 * 30))) return;
    if (!GUN[which].pump || cfg_shell_pump <= 0) { shell_throw(w, which, mine); return; }
    EnterCriticalSection(&g_lock);                                        // the shotgun lets go of its shell when it is pumped
    Pump *q = 0; int known = 0;
    for (int i = 0; i < 16; i++) if (!g_pump[i].gun) { if (!q) q = &g_pump[i]; } else if (g_pump[i].gun == w) known = 1;
    if (q && !known) { q->gun = w; q->handle = P32(w, 0x6C); q->fired = P32(ADDR(A_CLOCK_MS), 0); q->which = which; q->mine = mine; }
    LeaveCriticalSection(&g_lock);
}

static void __cdecl on_player_frame(u8 *self, u32 *args) {
    (void)self; (void)args;
    InterlockedIncrement(&g_player_frames);
    EnterCriticalSection(&g_lock);
    g_frame++;
    if (P32(ADDR(A_PHYS_WORLD), 0) && !U8(ADDR(A_PHYS_STEPPING), 0)) {
        if (!g_fx_checked) { g_fx_checked = 1; if (cfg_shells && cfg_shell_rifle) fx_trim_loaded(); }
        static int shells; shells |= cfg_shells;         // switched off in the game: those on the ground still go their way
        if (shells && P32(ADDR(A_PLAYER), 0)) shells_frame((const u8 *)P32(ADDR(A_PLAYER), 0));
        if (cfg_star && g_star_ok && P32(ADDR(A_PLAYER), 0)) star_frame();
        while (g_doomed_n) body_destroy(g_doomed[--g_doomed_n]);
        for (int i = 0; i < MAX_LIMBS; i++) {
            Limb *l = &g_limb[i]; if (!l->used) continue;
            if (l->body == -1) {
                l->body = body_create(l);
                if (l->body == -1) { logf_("  limb %d: the game refused a physics body, dropped", (int)l->born); limb_remove(l, 1); }
                continue;
            }
            ((void (__cdecl *)(int, v3 *, float *))ADDR(A_BODY_GET))(l->body, &l->pos, l->orient);
            v3 d = sub(l->pos, l->start);
            if (cfg_splat && dot(d, d) < 1e6f) limb_impacts(l);
            if (!l->reported && GetTickCount() - l->made > 4000) { l->reported = 1; logf_("  limb %d: after 4 s it is %.1f m away, height %+.2f m, %d blood splatters", (int)l->born, fsqrt(d.x * d.x + d.z * d.z), d.y, l->splats); }
            if (!(d.y > -80 && dot(d, d) < 1e6f)) { logf_("  limb %d: left the world (height %+.1f m), removed", (int)l->born, d.y); limb_remove(l, 1); }   // also catches NaN
        }
    }
    LeaveCriticalSection(&g_lock);
}
static int limb_make_ri(Part *p) {
    if ((int)P32(ADDR(A_RI_POOL_FREE), 0) < 24) return 0;                                 // leave plenty for the game itself
    u8 *ri = ((u8 *(__cdecl *)(void))ADDR(A_RI_CREATE))();
    if (!ri) return 0;
    ((void (__attribute__((thiscall)) *)(void *, u32, u32, u32))P32(P32(ri, 0), 0x58))(ri, P32(p->src_ri, 0xEC), P32(p->src_ri, 0x110), P32(p->src_ri, 0x114));
    p->ri = ri;
    if (!(((u32 (__attribute__((thiscall)) *)(void *, int))ADDR(A_RI_ALLOC))(ri, p->n) & 0xFF)) return 0;
    memcpy(ri + 0xD0, p->src_ri + 0xD0, 28);                                              // shader parameters and tint
    *(uint16_t *)(ri + 0x42) = *(uint16_t *)(p->src_ri + 0x42); F32(ri, 0x44) = F32(p->src_ri, 0x44);
    ((void (__attribute__((thiscall)) *)(void *))ADDR(A_RI_BOUNDS))(ri);
    return 1;
}
typedef void (__attribute__((thiscall)) *draw_t)(void *, const v3 *, const float *, const v3 *, const v3 *, int, int);
static draw_t o_draw;
static void __cdecl on_draw(u8 *self, u32 *args) {      // before any character is drawn: draw this frame's limbs first
    (void)self; (void)args;
    if (g_drawn == g_frame) return;
    EnterCriticalSection(&g_lock);
    g_drawn = g_frame;
    for (int i = 0; i < MAX_LIMBS; i++) {
        Limb *l = &g_limb[i]; if (!l->used) continue;
        for (int k = 0; k < l->parts; k++) {
            Part *p = &l->part[k];
            if (!p->ri && !limb_make_ri(p)) { logf_("  no renderable for a limb, dropped"); limb_remove(l, 1); break; }
            u32 fake[16] = { 0 }; fake[0] = p->handle; fake[0x2C / 4] = (u32)p->mesh; fake[0x30 / 4] = (u32)p->ri; ((u8 *)fake)[0x34] = 1;
            float e = len(l->half) + 0.35f; v3 lo = V(-e, -e, -e), hi = V(e, e, e);
            g_draw_handle = p->handle; g_draw_skin = (const u8 *)p->skin;
            o_draw(fake, &l->pos, l->orient, &lo, &hi, 0, 0);
            g_draw_skin = 0;
        }
    }
    LeaveCriticalSection(&g_lock);
}
static void __cdecl on_ci_destroy(u8 *self, u32 *args) { // the body is going away and its model may be unloaded
    (void)self;
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < MAX_LIMBS; i++) if (g_limb[i].used && g_limb[i].ci == (const u8 *)args[0]) limb_remove(&g_limb[i], 1);
    LeaveCriticalSection(&g_lock);
}

// ---- remove a body part ----
static v3 g_push;
static int add_cut(const u8 *hp, u32 handle, int region) {
    Anim a;
    if (!anim_get(handle, &a)) return 0;
    u32 slot = handle % ANIM_COUNT;
    Cut *c = &g_cut[slot];
    if (!g_active[slot] || c->handle != handle) {
        InterlockedExchange(&g_active[slot], 0);
        memset(c, 0, sizeof *c);
        c->handle = handle;
    }
    if (c->cuts >= 4) return 0;
    u64 mask; int jr;
    if (region == R_WAIST) {
        int pelvis = rig_find(&a, B_PELVIS), spine = rig_find(&a, B_SPINE);
        if (pelvis < 0 || spine < 0) return 0;
        u64 upper = subtree(&a, spine);
        mask = cfg_keep_upper ? subtree(&a, pelvis) & ~upper : upper;
        jr = spine;
    } else {
        jr = rig_find(&a, R_BONE[region]);
        if (jr < 0) return 0;
        mask = subtree(&a, jr);
    }
    int ji = inst_index(&a, jr);
    if (ji < 0 || !mask) return 0;
    for (int k = 0; k < c->cuts; k++) if (c->mask[k] >> jr & 1) return 0;     // that part is already gone
    limb_spawn(hp, &a, handle, region, region == R_WAIST ? subtree(&a, rig_find(&a, B_PELVIS)) & ~subtree(&a, jr) : mask, ji, c, g_push);
    c->mask[c->cuts] = mask; c->joint[c->cuts] = ji;
    MemoryBarrier();
    c->cuts++;
    InterlockedExchange(&g_active[slot], 1);
    if (region == R_HEAD || (region == R_WAIST && !cfg_keep_upper)) {   // some soldiers wear a separate head model
        u32 head = P32(hp, 0xA8);
        Anim h;
        if (U8(hp, 0xB0) == 1 && head != handle && anim_get(head, &h)) {
            u32 hs = head % ANIM_COUNT;
            InterlockedExchange(&g_active[hs], 0);
            memset(&g_cut[hs], 0, sizeof(Cut));
            g_cut[hs].handle = head; g_cut[hs].cuts = 1; g_cut[hs].whole = 1;
            InterlockedExchange(&g_active[hs], 1);
        }
    }
    blood(hp, to_world(hp, (const float *)(a.pose + ji * 48 + 36)), region == R_WAIST || region == R_HEAD);
    return 1;
}

// ---- where the current hit landed, noted by the hit hooks just before damage is applied ----
static struct { const u8 *victim; v3 at, dir; int has_at, location; DWORD when; } g_hit;
static void note_hit(const u8 *victim, const v3 *at, int location) {
    g_hit.victim = victim; g_hit.location = location; g_hit.when = GetTickCount();
    g_hit.has_at = at && readable(at, 12); g_hit.dir = V(0, 0, 0);
    if (g_hit.has_at) g_hit.at = *at;
}
static void __cdecl on_bullet(u8 *self, u32 *args) {   // args: attacker, damage, hit_info
    const u8 *h = (const u8 *)args[2];
    if (readable(h, 0x50)) { note_hit(self, (const v3 *)(h + 0x1C), (int)P32(h, 0x4C)); g_hit.dir = sub(*(const v3 *)(h + 0x1C), *(const v3 *)h); }
}
static void __cdecl on_melee(u8 *self, u32 *args) { note_hit(self, (const v3 *)args[3], -1); }
static void __cdecl on_disc(u8 *self, u32 *args) {      // args: object that was hit
    const u8 *obj = (const u8 *)args[0];
    if (obj && U8(obj, 0x7E) == 0) note_hit(obj, (const v3 *)(self + 4), -1);
}

// ---- damage bookkeeping: a shotgun blast is many pellets within the same moment ----
typedef struct { u32 id; DWORD start; float lost, part[R_COUNT]; } Burst;
static Burst g_burst[32];
static Burst *burst_for(u32 id) {
    DWORD now = GetTickCount(); Burst *old = &g_burst[0];
    for (int i = 0; i < 32; i++) {
        if (g_burst[i].id == id) { if (now - g_burst[i].start > 150) { memset(&g_burst[i], 0, sizeof(Burst)); g_burst[i].id = id; g_burst[i].start = now; } return &g_burst[i]; }
        if (now - g_burst[i].start > now - old->start) old = &g_burst[i];
    }
    memset(old, 0, sizeof *old); old->id = id; old->start = now;
    return old;
}
static u32 g_seed = 0x1234567;
static u32 rnd(void) { g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5; return g_seed; }

static int is_edf(const u8 *hp) {
    const u8 *info = (const u8 *)P32(hp, 0xCC);
    if (!readable(info, 0x180)) return 0;
    const char *name = (const char *)P32(info, 0x14);
    return readable(name, 4) && (name[0] | 32) == 'e' && (name[1] | 32) == 'd' && (name[2] | 32) == 'f';
}
static int other_human(const u8 *hp) {
    if (!hp || U8(ADDR(A_IS_MULTIPLAYER), 0)) return 0;
    if (U8(hp, 0x7E) != 0 || U8(hp, 0x7F) == 3 || (u32)hp == P32(ADDR(A_PLAYER), 0)) return 0;   // humans only, never the player
    return 1;
}

typedef float (__cdecl *apply_damage_t)(u8 *, u8 *, float, int, u8 *, int, int, int);
static apply_damage_t o_apply_damage;

static int after_damage(u8 *hp, const u8 *attacker, float before, float dmg, int type, const u8 *weapon) {
    float after = F32(hp, 0x914);
    int max_hp = (int)P32(hp, 0x910);
    float lost = before - (after > 0 ? after : 0);
    if (lost <= 0 || before <= 0) return 0;
    const u8 *ci = (const u8 *)P32(hp, 0x32C);
    if (!readable(ci, 8)) return 0;
    u32 handle = P32(ci, 0);
    Anim a;
    if (!anim_get(handle, &a)) return 0;

    int region = R_NONE, hit_near = 0; float dist = -1;
    if (g_hit.victim == hp && GetTickCount() - g_hit.when < 100) {
        if (g_hit.has_at) { region = region_at(hp, &a, g_hit.at, &dist); hit_near = 1; }
        if (region == R_NONE || dist > 0.6f) region = R_NONE;
        // the game's own verdict fills in when the position is unclear, and always decides what a headshot is
        static const int coarse[] = { R_LARM, R_RARM, R_HEAD, R_LLEG, R_RLEG };
        int loc = g_hit.location;
        if (loc == 5 || ((region <= R_TORSO || region == R_HEAD) && loc >= 3 && loc <= 7)) region = coarse[loc - 3];
        else if (region == R_HEAD && loc >= 1 && loc <= 2) region = R_TORSO;
    }
    Burst *b = burst_for(P32(hp, 0x6C));
    int id = readable(weapon, 0x14) ? (int)P32(weapon, 8) : -1;
    // Count the full strength of the hit, not just the health that was left, so a wounded soldier loses a limb
    // to the same blast a healthy one would. One shotgun pellet stands for three: the rest arrive after death.
    float power = dmg > lost ? dmg : lost;
    if (after <= 0 && (id == 20) && b->lost < power * 2) power *= 3;
    b->lost += power;
    if (region > R_NONE) b->part[region] += power;
    if (after > 0) return 0;                                               // still alive

    int blade = id == 18 || id == 113 || id == 21;                       // grinder, grinder (MP), gutter
    float share = max_hp > 0 ? 100.0f * b->lost / (float)max_hp : 100.0f;
    logf_("kill: weapon=%d type=%d max=%d burst=%.0f%% hit=%s dist=%.2f location=%d", id, type, max_hp, share, region >= 0 ? R_NAME[region] : "?", dist, g_hit.victim == hp ? g_hit.location : -9);

    v3 dir = g_hit.victim == hp ? g_hit.dir : V(0, 0, 0);
    if (dot(dir, dir) < 0.01f && readable(attacker, 16) && attacker != hp) { dir = sub(*(const v3 *)(hp + 4), *(const v3 *)(attacker + 4)); dir.y = 0; }
    dir = unit(dir, V(0, 0, 0));
    if (type == 2) dir = unit(add(mul(dir, 0.5f), V(frand(), 0.5f, frand())), V(0, 1, 0));
    g_push = mul(dir, (type == 2 ? 6.5f : blade ? 2.5f : 4.0f) * (float)cfg_force * 0.01f);
    g_hit.victim = 0;

    int done = 0;
    if (type == 2) {                                                     // explosions take one or two random limbs
        if (!cfg_explosions || share < cfg_oneshot) return 0;
        static const int pick[] = { R_LARM, R_RARM, R_LLEG, R_RLEG, R_LSHIN, R_RSHIN, R_HEAD };
        int first = pick[rnd() % 7], second = pick[rnd() % 7];
        done = add_cut(hp, handle, first);
        if ((rnd() & 1) && second != first && add_cut(hp, handle, second)) done++;
    } else {
        if (!blade && share < cfg_oneshot) return 0;
        if (region <= R_TORSO) {                                         // last pellet hit the torso: did most of the blast hit a limb?
            for (int k = R_HEAD; k <= R_RSHIN; k++) if (b->part[k] > 0.4f * b->lost && (region <= R_TORSO || b->part[k] > b->part[region])) region = k;
        }
        if (region <= R_TORSO && blade) {
            region = R_WAIST;
            int nr = rig_find(&a, B_NECK), ni = nr >= 0 ? inst_index(&a, nr) : -1;
            if (hit_near && ni >= 0) {                                   // a disc through the neck takes the head
                v3 n = to_world(hp, (const float *)(a.pose + ni * 48 + 36));
                if (seg_dist2(g_hit.at, n, n) < 0.12f * 0.12f) region = R_HEAD;
            }
        }
        if (region <= R_TORSO) return 0;
        done = add_cut(hp, handle, region);
    }
    logf_("  cut %s -> %d (bones %d of %d)", region >= 0 ? R_NAME[region] : "random limbs", done, a.n, a.rig_n);
    return done;
}
static v3 body_middle(const u8 *hp) {
    Anim a; const u8 *ci = (const u8 *)P32(hp, 0x32C);
    if (readable(ci, 8) && anim_get(P32(ci, 0), &a)) { int j = rig_find(&a, B_SPINE), i = j >= 0 ? inst_index(&a, j) : -1; if (i >= 0) return to_world(hp, (const float *)(a.pose + i * 48 + 36)); }
    return add(*(const v3 *)(hp + 4), V(0, 0.2f, 0));
}
static int hit_sounds(const u8 *hp, const u8 *attacker, float before, int type, const u8 *weapon) {
    const u8 *player = (const u8 *)P32(ADDR(A_PLAYER), 0);
    float after = F32(hp, 0x914);
    if (!player || before <= 0 || after >= before) return 0;
    int kill = after <= 0;
    // someone thrown by the player who dies on landing still counts: the game keeps the thrower's handle for that
    if (attacker != player && !(kill && !attacker && P32(hp, 0x33C) != 0 && P32(hp, 0x340) == P32(player, 0x6C))) return 0;
    if (!kill && type != 2 && type != 3 && !(type == 5 && cfg_melee_hits)) return 0;
    sound_want(kill);
    static int told; if (told < 30) { told++; logf_("sound: %s (weapon %d, type %d)", kill ? "kill" : "hit", readable(weapon, 0x14) ? (int)P32(weapon, 8) : -1, type); }
    return kill;                                                         // 1 = the player killed him
}
static float __cdecl hk_apply_damage(u8 *hp, u8 *attacker, float dmg, int type, u8 *weapon, int p6, int p7, int p8) {
    int human = other_human(hp), edf = human && is_edf(hp), track = cfg_enabled && human && (edf || cfg_all_humans);
    float before = human ? F32(hp, 0x914) : 0;
    float r = o_apply_damage(hp, attacker, dmg, type, weapon, p6, p7, p8);
    int mine = edf && cfg_hits && hit_sounds(hp, attacker, before, type, weapon);
    if (track) {
        EnterCriticalSection(&g_lock);
        int cut = after_damage(hp, attacker, before, dmg, type, weapon);
        const u8 *me = (const u8 *)P32(ADDR(A_PLAYER), 0);
        if (cut && me && (attacker == me || (!attacker && P32(hp, 0x33C) != 0 && P32(hp, 0x340) == P32(me, 0x6C)))) star_want(hp, body_middle(hp));
        int play = cut && mine && (int)(rnd() % 100) < cfg_dis_chance;
        LeaveCriticalSection(&g_lock);
        if (play) sound_want(2);
        static int told; if (cut && mine && told < 30) { told++; logf_("sound: dismembered, %s (chance %d%%)", play ? "played" : "skipped", cfg_dis_chance); }
    }
    return r;
}

// ---- hook installation ----
static u8 *g_pool; static u32 g_pool_at;
static u8 *emit(const void *p, u32 n) { u8 *d = g_pool + g_pool_at; memcpy(d, p, n); g_pool_at += n; return d; }
static void emit_rel(u8 op, u32 target) { u8 *d = g_pool + g_pool_at; d[0] = op; *(u32 *)(d + 1) = target - ((u32)d + 5); g_pool_at += 5; }
typedef struct { u32 at; int stolen; const u8 *expect; int n; } Site;
static const u8 E1[] = { 0x83,0xEC,0x0C,0x56,0x8B,0x74,0x24,0x14 }, E2[] = { 0x83,0xEC,0x24,0x53,0x8B,0x5C,0x24,0x2C },
                E3[] = { 0x81,0xEC,0xAC,0x00,0x00,0x00,0x8B,0x84 }, E4[] = { 0x83,0xEC,0x2C,0x53,0x55,0x8B,0x6C,0x24 },
                E5[] = { 0x8B,0x4C,0x24,0x04,0x85,0xC9,0x78,0x29 }, E6[] = { 0x53,0x8B,0x5C,0x24,0x08,0x56,0x57,0x85 },
                E7[] = { 0x8B,0x44,0x24,0x04,0x3B,0x05 }, E8[] = { 0x83,0xEC,0x18,0x53,0x55,0x8B,0xE9 }, E9[] = { 0x56,0x8B,0x74,0x24,0x08,0x80,0x7E,0x34 },
                E10[] = { 0x81,0xEC,0x04,0x02,0x00,0x00 }, E11[] = { 0xA1 }, E12[] = { 0x56,0x8B,0xF1,0x83,0xBE,0x24,0x01 }, E13[] = { 0x83,0xEC,0x18,0x56,0x8B,0xF1 },
                E14[] = { 0x55,0x8B,0xEC,0x83,0xE4,0xF0,0x81,0xEC,0x64 }, E15[] = { 0xF3,0x0F,0x10,0x05 },
                E16[] = { 0x57,0x8B,0x7C,0x24,0x08,0x83,0xFF,0xFF }, E17[] = { 0x8B,0x44,0x24,0x04,0x83,0xF8,0xFF,0x74 }, E22[] = { 0xF3,0x0F,0x10,0x41,0x14,0x8B,0x50,0x68 }, E23[] = { 0xF3,0x0F,0x10,0x44,0x24,0x50,0x53,0x51 }, E24[] = { 0xF3,0x0F,0x10,0x44,0x24,0x08,0x83,0xEC,0x08 }, E25[] = { 0x81,0xEC,0xF8,0x00,0x00,0x00,0x53 }, E26[] = { 0x83,0xEC,0x08,0x56,0x8B,0x74,0x24,0x14 }, E27[] = { 0x8B,0x44,0x24,0x04,0x85,0xC0,0x74,0x1D }, E28[] = { 0x83,0xEC,0x68,0xA1 }, E29[] = { 0x56,0x57,0x8B,0x7C,0x24,0x0C,0x8B,0xF1 }, E21[] = { 0x56,0x8B,0x74,0x24,0x08,0x8B,0x86,0xC8,0x02 }, E20[] = { 0x83,0xEC,0x10,0xB8 }, E19[] = { 0x81,0xEC,0xCC,0x00,0x00,0x00,0x53,0x33,0xDB }, E18[] = { 0x55,0x8B,0xEC,0x83,0xE4,0xF0,0x83,0xEC,0x2C };
static const Site S_DAMAGE = { A_APPLY_DAMAGE, 8, E1, 8 }, S_BULLET = { A_BULLET_HIT, 8, E2, 8 }, S_MELEE = { A_MELEE_HIT, 6, E3, 8 },
                  S_DISC = { A_GRINDER_HIT, 5, E4, 8 }, S_SKIN = { A_GET_SKIN, 0, E5, 8 }, S_FIND = { A_EFFECT_FIND, 0, E6, 8 }, S_PLAY = { A_EFFECT_PLAY, 0, E7, 6 },
                  S_DRAW = { A_DRAW_BODY, 5, E8, 7 }, S_DESTROY = { A_CI_DESTROY, 5, E9, 8 }, S_FRAME = { A_PLAYER_FRAME, 6, E10, 6 },
                  S_RI1 = { A_RI_CREATE, 0, E11, 1 }, S_RI2 = { A_RI_ALLOC, 0, E12, 7 }, S_RI3 = { A_RI_BOUNDS, 0, E13, 6 }, S_B1 = { A_BODY_CREATE, 0, E14, 9 }, S_B2 = { A_BODY_INIT, 0, E15, 4 },
                  S_B3 = { A_BODY_DESTROY, 0, E16, 8 }, S_B4 = { A_BODY_GET, 0, E17, 8 }, S_B5 = { A_BODY_LINVEL, 0, E18, 9 }, S_B6 = { A_BODY_ANGVEL, 0, E18, 9 }, S_PITCH1 = { A_PITCH_UPDATE, 5, E22, 8 }, S_PITCH2 = { A_PITCH_START, 6, E23, 8 }, S_AUDIO = { A_AUDIO_TICK, 6, E24, 9 }, S_FIRE = { A_WEAPON_FIRE, 6, E25, 7 }, S_MESH = { A_MESH_LOAD, 0, E26, 8 }, S_MI = { A_MI_CREATE, 0, E11, 1 }, S_MOVED = { A_MOVED, 0, E27, 8 }, S_FXLOAD = { A_FX_LOAD, 8, E28, 4 }, S_OBJ = { A_OBJ_FIND, 0, E29, 8 }, S_END = { A_END_FRAME, 5, E21, 9 }, S_TIMER = { A_TIMER_FRAME, 8, E20, 4 }, S_SPLAT = { A_BLOOD_SPLAT, 0, E19, 9 };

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
static u32 make_skin_stub(void) {                       // hk_get_skin(handle) without disturbing xmm registers
    u32 e = (u32)g_pool + g_pool_at;
    static const u8 arg[] = { 0xFF, 0xB4, 0x24, 0x84, 0, 0, 0 }, drop[] = { 0x83, 0xC4, 0x04 }, ret[] = { 0xC3 };
    sse(0); emit(arg, 7); emit_rel(0xE8, (u32)hk_get_skin); emit(drop, 3); sse(1); emit(ret, 1);
    return e;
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
static u32 make_pitch_stub(const Site *s) {              // the original load of the speed, times ours
    u32 e = (u32)g_pool + g_pool_at; static const u8 mul[] = { 0xF3, 0x0F, 0x59, 0x05 }; volatile float *f = &g_audio_speed;
    emit((void *)ADDR(s->at), s->stolen); emit(mul, 4); emit(&f, 4); emit_rel(0xE9, ADDR(s->at) + s->stolen);
    return e;
}
static void patch(const Site *s, u32 target) {
    u8 *p = (u8 *)ADDR(s->at); DWORD old;
    VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
    p[0] = 0xE9; *(u32 *)(p + 1) = target - ((u32)p + 5);
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static int cfg_int(const char *k, int d, const char *file) { return (int)GetPrivateProfileIntA("Dismemberment", k, d, file); }

// Flying limbs and casings belong to no object of the game. In three places the game asks a moving thing next to the player, or
// one that a ray hits, for its owner and reads from the answer without looking whether there is one: a crash. There, "nobody" now
// goes the way the game has for loose debris (first place) or for things that do not count (the other two).
static void write_code(u32 at, const u8 *b, u32 n) { u8 *p = (u8 *)ADDR(at); DWORD old; VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old); memcpy(p, b, n); VirtualProtect(p, n, old, &old); FlushInstructionCache(GetCurrentProcess(), p, n); }
static void guard_owners(void) {
    static const u8 A[] = { 0x85, 0xF6, 0x74, 0x22, 0x8A, 0x46, 0x7E, 0x3C, 0x13, 0x0F, 0x84 }, B[] = { 0x8A, 0x48, 0x7E, 0x83, 0xC4, 0x04, 0x80, 0xF9, 0x13 };
    static const struct { u32 at, skip; } place[] = { { 0x00B74B3Au, 0x00B74B9Eu }, { 0x00B9D464u, 0x00B9D612u } };
    int done = 0;
    if (same(0x0082C8F1u, (const char *)A, sizeof A)) { static const u8 near_[] = { 0x05 }; write_code(0x0082C8F4u, near_, 1); done++; }      // to the jump that leaves for debris
    for (int i = 0; i < 2; i++) if (same(place[i].at, (const char *)B, sizeof B)) {
        static const u8 ask[] = { 0x83, 0xC4, 0x04, 0x85, 0xC0, 0x0F, 0x84 }, read[] = { 0x8A, 0x48, 0x7E }; u32 e = (u32)g_pool + g_pool_at, d;
        emit(ask, 7); d = ADDR(place[i].skip) - ((u32)g_pool + g_pool_at + 4); emit(&d, 4); emit(read, 3); emit_rel(0xE9, ADDR(place[i].at) + 6);
        u8 go[6] = { 0xE9, 0, 0, 0, 0, 0x90 }; d = e - (ADDR(place[i].at) + 5); memcpy(go + 1, &d, 4); write_code(place[i].at, go, 6); done++;
    }
    logf_("things without an owner: %d of 3 places in the game made safe", done);
}
__declspec(dllexport) int __cdecl InstallHooks(u32 image) {
    static int done; if (done) return done; done = -1;
    g_delta = image - 0x400000u;
    InitializeCriticalSection(&g_lock);
    const Site *all[] = { &S_DAMAGE, &S_BULLET, &S_MELEE, &S_DISC, &S_SKIN, &S_FIND, &S_PLAY, &S_DRAW, &S_DESTROY, &S_FRAME, &S_RI1, &S_RI2, &S_RI3, &S_B1, &S_B2, &S_B3, &S_B4, &S_B5, &S_B6, &S_SPLAT, &S_TIMER, &S_END, &S_PITCH1, &S_PITCH2, &S_AUDIO, &S_FIRE, &S_MESH, &S_MI, &S_MOVED, &S_FXLOAD, &S_OBJ };
    for (int i = 0; i < 31; i++)
        if (!readable((void *)ADDR(all[i]->at), 16) || memcmp((void *)ADDR(all[i]->at), all[i]->expect, all[i]->n)) {
            logf_("game code at %08X is not what this mod expects - mod disabled, game unchanged", all[i]->at);
            return done;
        }
    g_pool = VirtualAlloc(0, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!g_pool) return done;
    u32 t_damage = make_original(&S_DAMAGE), t_bullet = make_observer(&S_BULLET, on_bullet), t_melee = make_observer(&S_MELEE, on_melee), t_disc = make_observer(&S_DISC, on_disc);
    o_apply_damage = (apply_damage_t)t_damage;
    patch(&S_DAMAGE, (u32)hk_apply_damage); patch(&S_BULLET, t_bullet); patch(&S_MELEE, t_melee); patch(&S_DISC, t_disc); patch(&S_SKIN, make_skin_stub());
    {
        o_draw = (draw_t)make_original(&S_DRAW);
        u32 t_draw = make_observer(&S_DRAW, on_draw), t_gone = make_observer(&S_DESTROY, on_ci_destroy);
        patch(&S_DESTROY, t_gone); patch(&S_DRAW, t_draw);
    }
    patch(&S_FXLOAD, make_observer(&S_FXLOAD, on_fx_load));
    patch(&S_FIRE, make_observer(&S_FIRE, on_weapon_fire));
    patch(&S_FRAME, make_observer(&S_FRAME, on_player_frame));
    { o_timer = (timer_t_)make_original(&S_TIMER); patch(&S_TIMER, (u32)hk_timer); }
    { patch(&S_PITCH1, make_pitch_stub(&S_PITCH1)); patch(&S_PITCH2, make_pitch_stub(&S_PITCH2)); patch(&S_AUDIO, make_observer(&S_AUDIO, on_audio_tick)); }
    patch(&S_END, make_observer(&S_END, on_end_frame));
    logf_("hooks installed (image %08X)", image);
    guard_owners();
    star_check();
    return done = 1;
}

static void settings(int first) {                        // also while the game runs, when Mod Options changed something
    char f[MAX_PATH + 32];
    _snprintf(f, sizeof f, "%sdismemberment.ini", g_dir); f[sizeof f - 1] = 0;
    cfg_enabled = cfg_int("Enabled", 1, f); cfg_all_humans = cfg_int("AllHumans", 0, f); cfg_oneshot = cfg_int("OneShotPercent", 80, f);
    cfg_blood = cfg_int("Blood", 1, f); cfg_explosions = cfg_int("Explosions", 1, f); cfg_keep_upper = cfg_int("SliceKeepsUpperBody", 1, f); cfg_log = cfg_int("Log", 1, f);
    cfg_fly = cfg_int("FlyingLimbs", 1, f); cfg_force = cfg_int("LimbForce", 100, f); cfg_splat = cfg_int("LimbSplatter", 1, f);
    cfg_star = cfg_int("BloodStar", 1, f); cfg_star_size = cfg_int("BloodStarSize", 100, f); if (cfg_star_size < 25) cfg_star_size = 25; if (cfg_star_size > 300) cfg_star_size = 300;
    cfg_star_light = cfg_int("BloodStarBrightness", 80, f); if (cfg_star_light < 5) cfg_star_light = 5; if (cfg_star_light > 400) cfg_star_light = 400;
    if (cfg_log && first) { _snprintf(f, sizeof f, "%sdismemberment.log", g_dir); f[sizeof f - 1] = 0; g_log = fopen(f, "w"); }
    if (!cfg_enabled) cfg_fly = 0;
    _snprintf(f, sizeof f, "%sdismemberment.ini", g_dir); f[sizeof f - 1] = 0;
    cfg_hits = (int)GetPrivateProfileIntA("HitSounds", "Enabled", 1, f); cfg_hit_vol = (int)GetPrivateProfileIntA("HitSounds", "HitVolume", 60, f);
    cfg_kill_vol = (int)GetPrivateProfileIntA("HitSounds", "KillVolume", 70, f); cfg_melee_hits = (int)GetPrivateProfileIntA("HitSounds", "MeleeHits", 0, f);
    cfg_even = (int)GetPrivateProfileIntA("HitSounds", "EvenLoudness", 1, f);
    cfg_dis_vol = (int)GetPrivateProfileIntA("HitSounds", "DismemberVolume", 70, f); cfg_dis_chance = (int)GetPrivateProfileIntA("HitSounds", "DismemberChance", 100, f);
    char t[40];
    cfg_slow = (int)GetPrivateProfileIntA("SlowMotion", "Enabled", 1, f);
    GetPrivateProfileStringA("SlowMotion", "Key", "X", t, sizeof t, f);
    int key = key_code(t); char key_name[40]; lstrcpynA(key_name, key ? t : "X", sizeof key_name); cfg_slow_key = key ? key : 'X';
    int bad_key = !key;
    GetPrivateProfileStringA("SlowMotion", "Speed", "0.3", t, sizeof t, f);
    float speed = read_number(t); if (speed < 0) speed = 0.3f;
    if (speed < 0.1f) speed = 0.1f;
    if (speed > 1.0f) speed = 1.0f;
    cfg_slow_speed = speed;
    cfg_sepia = (int)GetPrivateProfileIntA("SlowMotion", "Sepia", 60, f); cfg_flash = (int)GetPrivateProfileIntA("SlowMotion", "BlinkMs", 100, f);
    cfg_slow_vol = (int)GetPrivateProfileIntA("SlowMotion", "SoundVolume", 70, f);
    cfg_slow_sounds = (int)GetPrivateProfileIntA("SlowMotion", "SlowSounds", 1, f);
    cfg_shells = (int)GetPrivateProfileIntA("Shells", "Enabled", 1, f); cfg_shell_secs = (int)GetPrivateProfileIntA("Shells", "Seconds", 10, f);
    cfg_shell_vol = (int)GetPrivateProfileIntA("Shells", "Volume", 50, f); cfg_shell_size = (int)GetPrivateProfileIntA("Shells", "Size", 130, f); cfg_shell_npc = (int)GetPrivateProfileIntA("Shells", "OthersToo", 1, f); cfg_shell_rifle = (int)GetPrivateProfileIntA("Shells", "Rifle", 1, f);
    cfg_shell_shotgun = (int)GetPrivateProfileIntA("Shells", "Shotgun", 1, f); cfg_shell_peace = (int)GetPrivateProfileIntA("Shells", "Peacekeeper", 1, f); cfg_shell_pump = (int)GetPrivateProfileIntA("Shells", "PumpMs", 470, f); if (cfg_shell_pump > 3000) cfg_shell_pump = 3000;
    if (cfg_shell_secs < 1) cfg_shell_secs = 1;
    if (cfg_shell_secs > 120) cfg_shell_secs = 120;
    if (cfg_shell_vol > 100) cfg_shell_vol = 100;
    if (cfg_shell_size < 50) cfg_shell_size = 50;
    if (cfg_shell_size > 500) cfg_shell_size = 500;
    if (cfg_sepia < 0) cfg_sepia = 0;
    if (cfg_sepia > 100) cfg_sepia = 100;
    if (cfg_flash < 0) cfg_flash = 0;
    if (cfg_flash > 2000) cfg_flash = 2000;
    logf_("Dismemberment 0.26%s, enabled=%d all=%d oneshot=%d%% hitsounds=%d slowmotion=%d", first ? "" : ", settings read again", cfg_enabled, cfg_all_humans, cfg_oneshot, cfg_hits, cfg_slow);
    if (cfg_slow) logf_("slow motion: key %s%s, speed %.2f, sounds %s", key_name, bad_key ? " (the key in the .ini was not recognised)" : "", speed, cfg_slow_sounds ? "slowed too" : "normal");
    if (cfg_shells) logf_("casings: %d s, size %d%%, volume %d%%, pistol%s%s%s, %s", cfg_shell_secs, cfg_shell_size, cfg_shell_vol, cfg_shell_rifle ? ", rifle" : "", cfg_shell_shotgun ? ", shotgun" : "", cfg_shell_peace ? ", Peacekeeper" : "", cfg_shell_npc ? "everyone's" : "only yours");
}
__declspec(dllexport) void __cdecl DismembermentReload(void) { settings(0); g_fx_checked = 0; }
static void start(void) {
    static LONG once; if (InterlockedExchange(&once, 1)) return;
    char f[MAX_PATH + 32];
    settings(1);
    g_seed ^= GetTickCount();
    if (InstallHooks((u32)GetModuleHandleA(0)) == 1) sound_start();       // always: every part can be switched on and off in the game
    _snprintf(f, sizeof f, "%simpact_sounds.dll", g_dir); f[sizeof f - 1] = 0;       // a separate mod that has no way in of its own
    HMODULE other = LoadLibraryA(f); void (__cdecl *go)(void) = other ? (void (__cdecl *)(void))GetProcAddress(other, "ImpactStart") : 0;
    if (go) { logf_("impact_sounds.dll loaded"); go(); }
    _snprintf(f, sizeof f, "%sfirst_person.dll", g_dir); f[sizeof f - 1] = 0;        // another one; it works on top of the hooks above
    other = LoadLibraryA(f); go = other ? (void (__cdecl *)(void))GetProcAddress(other, "FirstPersonStart") : 0;
    if (go) { logf_("first_person.dll loaded"); go(); }
    _snprintf(f, sizeof f, "%sshootdodge.dll", g_dir); f[sizeof f - 1] = 0;
    other = LoadLibraryA(f); go = other ? (void (__cdecl *)(void))GetProcAddress(other, "ShootdodgeStart") : 0;
    if (go) { logf_("shootdodge.dll loaded"); go(); }
    _snprintf(f, sizeof f, "%sdual_pistols.dll", g_dir); f[sizeof f - 1] = 0;
    other = LoadLibraryA(f); go = other ? (void (__cdecl *)(void))GetProcAddress(other, "DualPistolsStart") : 0;
    if (go) { logf_("dual_pistols.dll loaded"); go(); }
    _snprintf(f, sizeof f, "%sragdoll.dll", g_dir); f[sizeof f - 1] = 0;
    other = LoadLibraryA(f); go = other ? (void (__cdecl *)(void))GetProcAddress(other, "RagdollStart") : 0;
    if (go) { logf_("ragdoll.dll loaded"); go(); }
    _snprintf(f, sizeof f, "%smod_options.dll", g_dir); f[sizeof f - 1] = 0;         // the menu for all of them
    other = LoadLibraryA(f); go = other ? (void (__cdecl *)(void))GetProcAddress(other, "ModOptionsStart") : 0;
    if (go) { logf_("mod_options.dll loaded"); go(); }
}

// ---- stand in for the system's dinput8.dll ----
static HMODULE real(void) {
    static HMODULE h;
    if (!h) { char p[MAX_PATH + 16]; UINT n = GetSystemDirectoryA(p, MAX_PATH); if (n && n < MAX_PATH) { lstrcatA(p, "\\dinput8.dll"); h = LoadLibraryA(p); } }
    return h;
}
HRESULT WINAPI My_DirectInput8Create(HINSTANCE i, DWORD v, const void *riid, void **out, void *outer) {
    start();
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
        g_dir[n] = 0;
    }
    return TRUE;
}
