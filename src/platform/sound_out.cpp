// The sound device: takes what sound.c mixed, 32 kHz stereo.
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>

static SDL_AudioStream* s_sound;
static std::FILE* s_sound_file;
static void open_sound() {
  static bool tried;
  if (tried) return;
  tried = true;
  // FZGX_SOUND=FILE: the samples as they are (s16, two channels), for tests
  if (const char* file = std::getenv("FZGX_SOUND")) s_sound_file = std::fopen(file, "wb");
  if (std::getenv("FZGX_HEADLESS")) return;
  const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, 32000};
  if (SDL_InitSubSystem(SDL_INIT_AUDIO)) s_sound = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  if (s_sound) SDL_ResumeAudioStreamDevice(s_sound);
  else std::fprintf(stderr, "no sound: %s\n", SDL_GetError());
}
extern "C" {
int port_sound_queued() {
  open_sound();
  return s_sound ? SDL_GetAudioStreamQueued(s_sound) / (4 * 32) : -1;
}
void port_sound_out(const int16_t* samples, int count) {
  if (s_sound) SDL_PutAudioStreamData(s_sound, samples, count * 4);
  if (s_sound_file) std::fwrite(samples, 4, count, s_sound_file);
}
}
