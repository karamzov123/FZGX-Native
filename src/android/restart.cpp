// What Android does differently from a PC: the app cannot start itself as a new program, so its activity does (GameActivity.java).
#include "android.hpp"
#include <SDL3/SDL.h>
#include <jni.h>
#include <cstdio>
#include <string>
#include <unistd.h>

namespace android {
std::string folder() {
  const char* const outside = SDL_GetAndroidExternalStoragePath();        // Android/data/org.fzgxpc.game/files: a PC can reach it
  return std::string(outside ? outside : SDL_GetAndroidInternalStoragePath()) + "/";
}

void write_log() {
  const std::string file = folder() + "log.txt";
  if (std::freopen(file.c_str(), "w", stderr)) dup2(fileno(stderr), STDOUT_FILENO);
  for (FILE* stream : {stdout, stderr}) std::setvbuf(stream, nullptr, _IOLBF, 0);
}

std::string resources() {
  const std::string to = std::string(SDL_GetAndroidInternalStoragePath()) + "/";
  size_t size = 0;
  if (void* data = SDL_LoadFile("initial_pipeline_cache.db", &size)) {          // a name without a folder: in the app itself
    SDL_PathInfo old{};
    const std::string file = to + "initial_pipeline_cache.db";
    if (!SDL_GetPathInfo(file.c_str(), &old) || old.size != size) SDL_SaveFile(file.c_str(), data, size);
    SDL_free(data);
  }
  return to;
}

void restart(bool online, const char* note) {
  auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
  const jmethodID again = env->GetMethodID(env->GetObjectClass(activity), "restart", "(ZLjava/lang/String;)V");
  env->CallVoidMethod(activity, again, jboolean(online), note ? env->NewStringUTF(note) : nullptr);
}
} // namespace android
