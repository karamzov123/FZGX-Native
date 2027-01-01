// The sound device: takes what sound.c mixed, 32 kHz stereo.
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <utility>

static SDL_AudioStream* s_sound;
constexpr int kMostWanted = 160;
static std::atomic<bool> s_playing;
static int s_wanted = 60;      // milliseconds of sound to have ready
static int s_piece;             // milliseconds that the device takes at once
static std::atomic<Uint64> s_taken;     // when it last did
static std::FILE* s_sound_file;
static float s_volume = 1.f;
// Android: 0: the system's ordinary way. 1: the same with small buffers. 2: past its mixer, the fastest, but some devices leave out
// the tuning of their speakers there, and sound thin. Nothing tells which: the player can choose.
static int s_low_latency = 1;
static bool s_tried;            // to open the device
static std::atomic<int> s_too_little;       // times that the device wanted more than there was
static void SDLCALL device_takes(void*, SDL_AudioStream*, int missing, int) {
  if (missing > 0 && s_playing) ++s_too_little;
  s_taken = SDL_GetTicks();
}
static void open_sound() {
  if (s_tried) return;
  s_tried = true;
  // FZGX_SOUND=FILE: the samples as they are (s16, two channels), for tests
  if (const char* file = std::getenv("FZGX_SOUND"); file && !s_sound_file) s_sound_file = std::fopen(file, "wb");
  if (std::getenv("FZGX_HEADLESS") && !std::getenv("SDL_AUDIO_DRIVER")) return;     // tests can name SDL's "dummy" driver
  const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, 32000};
  SDL_AudioSpec opened = spec;
  // With SDL's own choice, 6 ms on PulseAudio with threads of ordinary or even idle priority, pieces are missing whenever the
  // processor is busy, and nothing here sees it. The environment can still name other values.
  SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "2048");
  SDL_SetHint(SDL_HINT_THREAD_FORCE_REALTIME_TIME_CRITICAL, "1");
#ifdef __ANDROID__
  opened.freq = 48000;  // what its devices have: the system need not convert once more
  // The system keeps two pieces and more of its own: with large ones, and without its fast way, sound came 0.2 s after the picture.
  if (s_low_latency) SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "480");
  SDL_SetHint(SDL_HINT_ANDROID_LOW_LATENCY_AUDIO, s_low_latency ? "1" : "0");
  SDL_SetHint("SDL_ANDROID_AAUDIO_SESSION_FRAMES", s_low_latency == 1 ? "1440" : "0");      // Aurora's addition; two pieces were enough too
#endif
  if (SDL_InitSubSystem(SDL_INIT_AUDIO)) s_sound = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &opened, nullptr, nullptr);
  if (s_sound) {
    SDL_SetAudioStreamFormat(s_sound, &spec, nullptr);
    SDL_SetAudioStreamGetCallback(s_sound, device_takes, nullptr);
    // The device takes a whole piece at once: keep two of them besides what the game needs between two frames.
    SDL_AudioSpec device;
    int frames = 0;
    if (SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(s_sound), &device, &frames) && device.freq > 0) {
      s_piece = frames * 1000 / device.freq;
      s_wanted = std::clamp(40 + 2 * s_piece, 60, kMostWanted);
    }
    if (std::getenv("FZGX_TRACE_SOUND")) std::fprintf(stderr, "sound: pieces of %d at %d Hz, %d ms ahead\n", frames, device.freq, s_wanted);
    SDL_SetAudioStreamGain(s_sound, s_volume);
    SDL_ResumeAudioStreamDevice(s_sound);
  } else std::fprintf(stderr, "no sound: %s\n", SDL_GetError());
}
// Online, sound follows the frames, and those follow everybody's clocks: without this the sound that is ready would run out
// now and then, or pile up until some is thrown away. Up to 2% faster or slower is not heard.
static void follow(int queued) {
  static float level = -1.f;
  static Uint64 last;
  const Uint64 at = SDL_GetTicks();
  if (at < last + 10) return;
  last = at;
  level = level < 0.f ? queued : level + (queued - level) * 0.02f;      // about half a second's mean
  SDL_SetAudioStreamFrequencyRatio(s_sound, 1.f + std::clamp((level - (s_wanted - s_piece)) * 0.0004f, -0.02f, 0.02f));
}
extern "C" {
int port_online();
extern int port_music_waited;     // music.c
// How many milliseconds of sound to make now, or -1 without a device. When it ran out, more is kept ready from then on, unless the
// game stood still for so long, while it loads, that this would not have helped: all of it is delay for the rest of the game.
int port_sound_missing() {
  open_sound();
  if (!s_sound) return -1;
  const int more = std::min(s_wanted + 20, kMostWanted);
  static Uint64 asked, stood;
  const Uint64 now = SDL_GetTicks();
  if (now - std::exchange(asked, now) > Uint64(more)) stood = now;
  int queued = SDL_GetAudioStreamQueued(s_sound) / (4 * 32);
  static const bool trace = std::getenv("FZGX_TRACE_SOUND");
  if (trace) {
    static int before, waits, lowest = 1000;
    static Uint64 next;
    lowest = std::min(lowest, queued);
    if (SDL_GetTicks() >= next) {
      std::fprintf(stderr, "sound at %.0f s: too little %d times, music waited %d steps, at least %d ms ready\n", SDL_GetTicks() / 1000.0,
                   s_too_little - before, port_music_waited - waits, lowest);
      before = s_too_little, waits = port_music_waited, lowest = 1000, next = SDL_GetTicks() + 1000;
    }
  }
  if (queued == 0) {
    if (s_playing) {
      if (now - stood > 1000) s_wanted = more;         // it may run out some frames later
      if (trace) std::fprintf(stderr, "sound ran out, now %d ms ahead (%.1f s)\n", s_wanted, now / 1000.0);
      s_playing = false;
    }
    // Silence, not many steps at once: the music would run past what the game has loaded of it (see sound_frames).
    static const int16_t silence[kMostWanted * 32 * 2] = {};
    SDL_PutAudioStreamData(s_sound, silence, s_wanted * 32 * 4);
    queued = s_wanted;
  }
  // As if the device took its piece bit by bit: when much is made at once, the music in the game's small ring does not last
  // (sound_frames), and stops for a moment.
  const int even = queued - int(std::min<Uint64>(SDL_GetTicks() - s_taken, s_piece));
  if (!port_online()) return std::max(s_wanted - s_piece - even, 0);
  follow(even);
  return -1;
}
// The device can only be asked for this when it is opened: when it is open already, the next sound opens it again.
void port_sound_low_latency(int how) {
  if (s_low_latency == how) return;
  s_low_latency = how;
  if (s_sound) {
    SDL_DestroyAudioStream(s_sound);    // and its device
    s_sound = nullptr;
    s_playing = false;
  }
  s_tried = false;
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
