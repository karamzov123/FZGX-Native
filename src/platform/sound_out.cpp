// The sound device: takes what sound.c mixed, 32 kHz stereo.
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

static SDL_AudioStream* s_sound;
constexpr int kMostWanted = 160;
static bool s_playing;
static int s_wanted = 60;      // milliseconds of sound to have ready
static std::FILE* s_sound_file;
static float s_volume = 1.f;
static void open_sound() {
  static bool tried;
  if (tried) return;
  tried = true;
  // FZGX_SOUND=FILE: the samples as they are (s16, two channels), for tests
  if (const char* file = std::getenv("FZGX_SOUND")) s_sound_file = std::fopen(file, "wb");
  if (std::getenv("FZGX_HEADLESS") && !std::getenv("SDL_AUDIO_DRIVER")) return;     // tests can name SDL's "dummy" driver
  const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, 32000};
  // With SDL's own choice, 6 ms on PulseAudio with threads of ordinary or even idle priority, pieces are missing whenever the
  // processor is busy, and nothing here sees it. The environment can still name other values.
  SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "2048");
  SDL_SetHint(SDL_HINT_THREAD_FORCE_REALTIME_TIME_CRITICAL, "1");
  if (SDL_InitSubSystem(SDL_INIT_AUDIO)) s_sound = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  if (s_sound) {
    // The device takes a whole piece at once: keep two of them besides what the game needs between two frames.
    SDL_AudioSpec device;
    int frames = 0;
    if (SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(s_sound), &device, &frames) && device.freq > 0)
      s_wanted = std::clamp(40 + 2 * frames * 1000 / device.freq, 60, kMostWanted);
    if (std::getenv("FZGX_TRACE_SOUND")) std::fprintf(stderr, "sound: pieces of %d at %d Hz, %d ms ahead\n", frames, device.freq, s_wanted);
    SDL_SetAudioStreamGain(s_sound, s_volume);
    SDL_ResumeAudioStreamDevice(s_sound);
  } else std::fprintf(stderr, "no sound: %s\n", SDL_GetError());
}
extern "C" {
int port_online();
// How many milliseconds of sound to make now, or -1 without a device. When it ran out, more is kept ready from then on.
int port_sound_missing() {
  open_sound();
  if (!s_sound) return -1;
  int queued = SDL_GetAudioStreamQueued(s_sound) / (4 * 32);
  if (queued == 0) {
    if (s_playing) {
      s_wanted = std::min(s_wanted + 20, kMostWanted);
      if (std::getenv("FZGX_TRACE_SOUND")) std::fprintf(stderr, "sound ran out, now %d ms ahead (%.1f s)\n", s_wanted, SDL_GetTicks() / 1000.0);
      s_playing = false;
    }
    // Silence, not many steps at once: the music would run past what the game has loaded of it (see sound_frames).
    static const int16_t silence[kMostWanted * 32 * 2] = {};
    SDL_PutAudioStreamData(s_sound, silence, s_wanted * 32 * 4);
    queued = s_wanted;
  }
  // Online, sound follows the frames like everything else, and only gaps are filled here.
  return port_online() ? -1 : std::max(s_wanted - queued, 0);
}
void port_sound_volume(float volume) {
  s_volume = volume;
  if (s_sound) SDL_SetAudioStreamGain(s_sound, volume);
}
void port_sound_out(const int16_t* samples, int count) {
  const bool full = port_online() && s_sound && SDL_GetAudioStreamQueued(s_sound) > (s_wanted + 80) * 32 * 4;     // while files load
  if (s_sound && !full) SDL_PutAudioStreamData(s_sound, samples, count * 4), s_playing = true;
  if (s_sound_file) std::fwrite(samples, 4, count, s_sound_file);
}
}
