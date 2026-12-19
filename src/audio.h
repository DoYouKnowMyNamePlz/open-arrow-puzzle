#ifndef OAUDIO_H
#define OAUDIO_H

void audio_init(void);
void audio_shutdown(void);
void audio_debug(void);
void audio_play_click(void);
void audio_play_fail(void);
void audio_set_music_volume(float v);
void audio_set_sfx_volume(float v);
float audio_get_music_volume(void);
float audio_get_sfx_volume(void);

#endif
