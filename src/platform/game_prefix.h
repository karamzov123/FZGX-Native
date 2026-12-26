/* Included before every game file. The game reserves 32 bytes for a texture object and Aurora's has 64, so these calls go to
   gx_bridge.cpp, which keeps a packed one. */
#ifndef FZGX_GAME_PREFIX_H
#define FZGX_GAME_PREFIX_H
#define GXInitTexObj port_GXInitTexObj
#define GXInitTexObjLOD port_GXInitTexObjLOD
#define GXInitTexObjData port_GXInitTexObjData
#define GXLoadTexObj port_GXLoadTexObj
#define GXGetTexObjWidth port_GXGetTexObjWidth
#define GXGetTexObjHeight port_GXGetTexObjHeight
#define GXGetTexObjFmt port_GXGetTexObjFmt
#define GXGetTexObjData port_GXGetTexObjData
#define GXGetTexObjMipMap port_GXGetTexObjMipMap
#endif
