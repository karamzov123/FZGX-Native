# Without a session, a low latency stream goes past Android's mixer, or through it as "raw": some devices then leave out the tuning of
# their speakers, and it sounds thin. With a session Android takes its usual output, still with small buffers.
if (NOT DEFINED SDL_SOURCE_DIR)
  message(FATAL_ERROR "SDL_SOURCE_DIR is required")
endif ()

function(_replace_once file old new)
  file(READ "${file}" _source)
  string(FIND "${_source}" "${new}" _already_patched)
  if (NOT _already_patched EQUAL -1)
    return()
  endif ()
  string(FIND "${_source}" "${old}" _patch_site)
  if (_patch_site EQUAL -1)
    message(FATAL_ERROR "Failed to apply SDL3 Android low latency session patch: \"${old}\" not found in ${file}")
  endif ()
  string(REPLACE "${old}" "${new}" _source "${_source}")
  file(WRITE "${file}" "${_source}")
endfunction()

set(_aaudio "${SDL_SOURCE_DIR}/src/audio/aaudio")
_replace_once("${_aaudio}/SDL_aaudiofuncs.h"
  "SDL_PROC_UNUSED(void, AAudioStreamBuilder_setSessionId,"
  "SDL_PROC_OPTIONAL(void, AAudioStreamBuilder_setSessionId,")
_replace_once("${_aaudio}/SDL_aaudiofuncs.h"
  "SDL_PROC_UNUSED(aaudio_result_t, AAudioStream_setBufferSizeInFrames,"
  "SDL_PROC(aaudio_result_t, AAudioStream_setBufferSizeInFrames,")
# The hint SDL_ANDROID_AAUDIO_SESSION_FRAMES: not there or 0: as before; otherwise a session, and as many frames ready in it.
_replace_once("${_aaudio}/SDL_aaudio.c"
  "    SetOptionalStreamUsage(builder);\n\n    if (recording"
  "    const char *session_hint = recording ? NULL : SDL_GetHint(\"SDL_ANDROID_AAUDIO_SESSION_FRAMES\");\n    const int session_frames = session_hint ? SDL_atoi(session_hint) : 0;\n    if (session_frames > 0 && ctx.AAudioStreamBuilder_setSessionId) {    // optional API: requires Android 28\n        ctx.AAudioStreamBuilder_setSessionId(builder, AAUDIO_SESSION_ID_ALLOCATE);\n    }\n\n    SetOptionalStreamUsage(builder);\n\n    if (recording")
_replace_once("${_aaudio}/SDL_aaudio.c"
  "    ctx.AAudioStreamBuilder_delete(builder);\n\n    device->sample_frames ="
  "    ctx.AAudioStreamBuilder_delete(builder);\n    if (session_frames > 0) {\n        ctx.AAudioStream_setBufferSizeInFrames(hidden->stream, session_frames);  // it takes what comes closest\n    }\n\n    device->sample_frames =")
message(STATUS "SDL3 Android low latency session patch is applied")
