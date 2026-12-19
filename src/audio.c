/* Minimal MP3 playback: minimp3 decodes the files to PCM, SDL plays them. */
#include <SDL2/SDL.h>
#define MINIMP3_IMPLEMENTATION
#include "minimp3_ex.h"
#include <stdio.h>
#include <stdlib.h>

static mp3dec_file_info_t music, sfx, fail;
static int music_ok = 0, sfx_ok = 0, fail_ok = 0;
static SDL_AudioDeviceID dev = 0;
static size_t music_pos = 0, sfx_pos = 0, fail_pos = 0;
static int music_ch = 2, sfx_ch = 2, fail_ch = 2;
static float music_vol = 0.5f, sfx_vol = 0.7f;

static char *find_res(const char *name) {
    const char *prefixes[] = {"../share/open-arrow-puzzle/", "", "./", NULL};
    char *base = SDL_GetBasePath();
    for (int i=0; prefixes[i]; i++) {
        char path[1024];
        if (base) snprintf(path, sizeof(path), "%s%s%s", base, prefixes[i], name);
        else      snprintf(path, sizeof(path), "%s%s", prefixes[i], name);
        FILE *f = fopen(path, "rb");
        if (f) {
            fclose(f);
            if (base) SDL_free(base);
            return SDL_strdup(path);
        }
    }
    if (base) SDL_free(base);
    return NULL;
}

static int load_mp3(const char *name, mp3dec_file_info_t *info) {
    char *path = find_res(name);
    if (!path) return 0;
    mp3dec_t dec;
    int ok = (mp3dec_load(&dec, path, info, NULL, NULL) == 0 && info->samples > 0);
    SDL_free(path);
    return ok;
}

static Sint16 clamp16(int v) {
    if (v > 32767) return 32767;
    if (v < -32768) return -32768;
    return (Sint16)v;
}

static void audio_cb(void *userdata, Uint8 *buffer, int len) {
    (void)userdata;
    Sint16 *out = (Sint16*)buffer;
    int frames = len / (int)(2 * sizeof(Sint16));

    for (int i=0; i<frames; i++) {
        int l = 0, r = 0;
        if (music_ok) {
            size_t idx = music_pos * (size_t)music_ch;
            if (idx + 1 < music.samples) {
                l += (int)(music.buffer[idx] * music_vol);
                r += (int)(music.buffer[idx+1] * music_vol);
            }
            music_pos++;
            if (music_pos * (size_t)music_ch + 1 >= music.samples) music_pos = 0;
        }
        if (sfx_ok) {
            size_t idx = sfx_pos * (size_t)sfx_ch;
            if (idx + 1 < sfx.samples) {
                l += (int)(sfx.buffer[idx] * sfx_vol);
                r += (int)(sfx.buffer[idx+1] * sfx_vol);
                sfx_pos++;
            }
        }
        if (fail_ok) {
            size_t idx = fail_pos * (size_t)fail_ch;
            if (idx + 1 < fail.samples) {
                l += (int)(fail.buffer[idx] * sfx_vol);
                r += (int)(fail.buffer[idx+1] * sfx_vol);
                fail_pos++;
            }
        }
        out[2*i]   = clamp16(l);
        out[2*i+1] = clamp16(r);
    }
}

void audio_init(void) {
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return;

    music_ok = load_mp3("Game Music.mp3", &music);
    sfx_ok   = load_mp3("dbsound-short-simple-whoosh-609448.mp3", &sfx);
    fail_ok  = load_mp3("Fail.mp3", &fail);
    if (music_ok) music_ch = music.channels;
    if (sfx_ok)   sfx_ch   = sfx.channels;
    if (fail_ok)  fail_ch  = fail.channels;

    SDL_AudioSpec want;
    SDL_zero(want);
    want.freq = 48000;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = audio_cb;

    dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (dev) SDL_PauseAudioDevice(dev, 0);
}

void audio_shutdown(void) {
    if (dev) { SDL_CloseAudioDevice(dev); dev = 0; }
    if (music_ok) { free(music.buffer); music_ok = 0; }
    if (sfx_ok)   { free(sfx.buffer);   sfx_ok = 0; }
    if (fail_ok)  { free(fail.buffer);  fail_ok = 0; }
}

void audio_debug(void) {
    fprintf(stderr, "AUDIO music=%d sfx=%d fail=%d dev=%u vol=%.2f/%.2f\n",
            music_ok, sfx_ok, fail_ok, dev, music_vol, sfx_vol);
}

void audio_play_click(void) {
    if (sfx_ok) sfx_pos = 0;
}

void audio_play_fail(void) {
    if (fail_ok) fail_pos = 0;
}

void audio_set_music_volume(float v) { music_vol = v; }
void audio_set_sfx_volume(float v)   { sfx_vol = v; }
float audio_get_music_volume(void) { return music_vol; }
float audio_get_sfx_volume(void)   { return sfx_vol; }
