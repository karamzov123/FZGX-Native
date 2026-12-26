// Connects the game's graphics code to Aurora.
//
// The game writes the same command bytes as on the GameCube, through GXPortWrite. Aurora's command processor reads them.
// What cannot pass as bytes is handled here: 64-bit addresses, texture objects, and the shadow of the general mode register.
#include <cstring>

#include "dolphin/gx/__gx.h"
#include "gfx/texture.hpp"

namespace fifo = aurora::gx::fifo;

namespace {
// What the game stores in the 32 bytes of its GXTexObj.
struct PackedTexObj {
  const void* data;
  u32 id, version, mode0, mode1, image0;
  u8 format, tlut, flags, unused;
};
static_assert(sizeof(PackedTexObj) == 32);
static_assert(sizeof(GXTexObj_) <= sizeof(GXTexObj));

GXTexObj_ unpack(const PackedTexObj* p) {
  GXTexObj_ t;
  t.data = p->data;
  t.texObjId = p->id;
  t.texDataVersion = p->version;
  t.mode0 = p->mode0;
  t.mode1 = p->mode1;
  t.image0 = p->image0;
  t.mFormat = p->format;
  t.tlut = static_cast<GXTlut>(p->tlut);
  t.flags = p->flags;
  return t; // the size is read from image0
}

void pack(PackedTexObj* p, const GXTexObj_& t) {
  *p = {t.data, t.texObjId, t.texDataVersion, t.mode0, t.mode1, t.image0, static_cast<u8>(t.mFormat), static_cast<u8>(t.tlut), t.flags, 0};
}

GXTexObj* api(GXTexObj_& t) { return reinterpret_cast<GXTexObj*>(&t); }
} // namespace

extern "C" {
void GXPortWrite(u32 bits, u32 size) {
  switch (size) {
  case 1: fifo::write_u8(static_cast<u8>(bits)); break;
  case 2: fifo::write_u16(static_cast<u16>(bits)); break;
  default: fifo::write_u32(bits); break;
  }
}

void port_GXInitTexObj(PackedTexObj* p, void* image, u16 w, u16 h, u32 fmt, u32 s, u32 t, u8 mip) {
  GXTexObj_ obj;
  GXInitTexObj(api(obj), image, w, h, static_cast<GXTexFmt>(fmt), static_cast<GXTexWrapMode>(s), static_cast<GXTexWrapMode>(t), mip);
  pack(p, obj);
}
void port_GXInitTexObjLOD(PackedTexObj* p, u32 minf, u32 magf, f32 minLod, f32 maxLod, f32 bias, u8 clamp, u8 edge, u32 aniso) {
  GXTexObj_ obj = unpack(p);
  GXInitTexObjLOD(api(obj), static_cast<GXTexFilter>(minf), static_cast<GXTexFilter>(magf), minLod, maxLod, bias, clamp, edge,
                  static_cast<GXAnisotropy>(aniso));
  pack(p, obj);
}
void port_GXInitTexObjData(PackedTexObj* p, void* image) {
  GXTexObj_ obj = unpack(p);
  GXInitTexObjData(api(obj), image);
  pack(p, obj);
}
void port_GXLoadTexObj(PackedTexObj* p, u32 map) {
  GXTexObj_ obj = unpack(p);
  GXLoadTexObj(api(obj), static_cast<GXTexMapID>(map));
}
u16 port_GXGetTexObjWidth(const PackedTexObj* p) { return static_cast<u16>(unpack(p).width()); }
u16 port_GXGetTexObjHeight(const PackedTexObj* p) { return static_cast<u16>(unpack(p).height()); }
u32 port_GXGetTexObjFmt(const PackedTexObj* p) { return p->format; }
void* port_GXGetTexObjData(const PackedTexObj* p) { return const_cast<void*>(p->data); }
u8 port_GXGetTexObjMipMap(const PackedTexObj* p) { return p->flags & 1; }

// These two replace the game's (tools/weaken): the command would cut the list's address to 32 bits, and the cull mode lives in a
// register that Aurora shadows too.
void av_disp_call_display_list(void* list, u32 size) { GXCallDisplayList(list, size); }

extern s32 av_disp_hw_cull_mode;
void av_disp_set_hw_cull_mode(s32 mode) {
  if (av_disp_hw_cull_mode == mode) return;
  av_disp_hw_cull_mode = mode;
  __gx->genMode = (__gx->genMode & 0xFFFF3FFF) | (static_cast<u32>(mode) << 14);
  GX_WRITE_RAS_REG(__gx->genMode);
}
}
