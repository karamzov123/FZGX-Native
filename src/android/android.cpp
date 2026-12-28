// What Android does differently from a PC: the app cannot start itself as a new program, so its activity does (GameActivity.java).
#include "android.hpp"
#include <SDL3/SDL.h>
#include <jni.h>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <unistd.h>

namespace android {
std::string folder() {
  const char* const outside = SDL_GetAndroidExternalStoragePath();        // Android/data/org.fzgxnative.game/files: a PC can reach it
  return std::string(outside ? outside : SDL_GetAndroidInternalStoragePath()) + "/";
}

std::string media_folder() {
  auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
  const jclass kind = env->GetObjectClass(activity);
  auto path = static_cast<jstring>(env->CallObjectMethod(activity, env->GetMethodID(kind, "mediaFolder", "()Ljava/lang/String;")));
  std::string out;
  if (path) {
    const char* const text = env->GetStringUTFChars(path, nullptr);
    out = text;
    env->ReleaseStringUTFChars(path, text);
    env->DeleteLocalRef(path);
  }
  env->DeleteLocalRef(kind);
  env->DeleteLocalRef(activity);
  return out;
}

void write_log() {
  const std::string file = folder() + "log.txt";
  if (std::freopen(file.c_str(), "w", stderr)) dup2(fileno(stderr), STDOUT_FILENO);
  for (FILE* stream : {stdout, stderr}) std::setvbuf(stream, nullptr, _IOLBF, 0);
}

std::string resources() { return std::string(SDL_GetAndroidInternalStoragePath()) + "/app/"; }

static void call(const char* name, const char* signature, const jvalue* values) {
  auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (!activity) std::_Exit(0);         // the player has closed the app
  const jclass kind = env->GetObjectClass(activity);
  env->CallVoidMethodA(activity, env->GetMethodID(kind, name, signature), values);
  env->DeleteLocalRef(kind);
  env->DeleteLocalRef(activity);
}
static jvalue text(const char* what) {
  jvalue value{};
  if (what) value.l = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv())->NewStringUTF(what);
  return value;
}

void show_work(const char* what) {
  const jvalue value = text(what);
  call("showWork", "(Ljava/lang/String;)V", &value);
  if (value.l) static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv())->DeleteLocalRef(value.l);
}

int open_document(const char* uri) {
  SDL_IOStream* const file = SDL_IOFromFile(uri, "rb");         // stays open to the end
  const int number = file ? int(SDL_GetNumberProperty(SDL_GetIOProperties(file), SDL_PROP_IOSTREAM_FILE_DESCRIPTOR_NUMBER, -1)) : -1;
  if (number >= 0) fcntl(number, F_SETFD, 0);
  return number;
}

void use_library(const char* program) {
  const std::string file = std::string(SDL_GetAndroidInternalStoragePath()) + "/library";
  if (FILE* f = std::fopen(file.c_str(), "w")) std::fputs(program, f), std::fclose(f);
}

void restart(bool online, const char* note) {
  jvalue values[2] = {};
  values[0].z = online;
  values[1] = text(note);
  call("restart", "(ZLjava/lang/String;)V", values);
}
} // namespace android
