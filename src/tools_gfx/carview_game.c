/* Game side of carview: loads a model with the game's loader and draws it with the game's drawing code. */
#include "dol/av.h"
#include "dol/avload.h"
#include "dol/av_material.h"
#include "dol/gxutil.h"
#include "dolphin/gx/GXFunc.h"
#include "dolphin/gx/GXInternal.h"
#include "dolphin/gx/GXPriv.h"
#include "mathutil_lc.h"
#include "types.h"

int printf(const char *, ...);
int posix_memalign(void **, __SIZE_TYPE__, __SIZE_TYPE__);
void free(void *);
void *memcpy(void *, const void *, __SIZE_TYPE__);
f32 sinf(f32), cosf(f32), sqrtf(f32);

void gxutil_init(void);
typedef f32 Mtx34f[3][4];
Mtx34f **av_disp_alloc_mtx_buffers(u32 count, s32 useArena);
Mtx34f *av_disp_reset_model_mtxs(AvModel *model, Mtx34f **table);
void av_frame_set_default_vtx_fmt(void);
struct AvTextureList *av_load_texture_list_from_memory(struct AvTextureFile *, struct AvTextureList *);
AvModelArchive *av_load_model_archive_from_memory(void *, AvModelArchive *, struct AvTextureList *);

static u8 mtx_stack[32 * 0x30] __attribute__((aligned(32)));
static u64 lc[0x4000 / 8] __attribute__((aligned(32)));
static GXData gx_data;                 /* gxutil.c notes a flag in it; Aurora keeps the real shadow */
GXData *const gx = &gx_data;
MathutilData *av_system_mathutil_data;

static AvModelArchive *archive;
static Vec3 center;
static f32 radius;

static void *aligned(u32 size) { void *p; return posix_memalign(&p, 32, size) ? 0 : p; }

int carview_load(void *model, void *textures, void *common) {
    struct AvTextureList *list = 0;
    u32 i;
    extern u64 host_locked_cache[];
    /* as in car_init_common_textures (car.c) */
    AvTextureSwap remap[58] = {
        {51, 0}, {1, 1}, {2, 2}, {3, 3}, {4, 47}, {5, 4}, {6, 5}, {7, 6},
        {8, 7}, {9, 8}, {10, 42}, {11, 9}, {12, 43}, {13, 10}, {14, 44}, {15, 11},
        {16, 45}, {17, 12}, {18, 46}, {19, 13}, {20, 14}, {61, 15}, {62, 16}, {63, 17},
        {64, 18}, {65, 19}, {66, 20}, {67, 21}, {68, 22}, {69, 23}, {70, 24}, {71, 25},
        {72, 26}, {73, 27}, {74, 28}, {75, 29}, {76, 52}, {77, 53}, {78, 54}, {79, 55},
        {31, 30}, {32, 31}, {33, 32}, {34, 33}, {35, 34}, {36, 35}, {37, 36}, {38, 37},
        {39, 38}, {40, 39}, {41, 40}, {42, 41}, {80, 56}, {81, 48}, {82, 49}, {83, 50},
        {84, 51}, {0xFFFF, 0}};

    av_system_mathutil_data = (MathutilData *)host_locked_cache;
    av_system_mathutil_data->mtx_stack_base = (uintptr_t)mtx_stack;
    av_system_mathutil_data->mtx_stack_ptr = (uintptr_t)mtx_stack + sizeof(mtx_stack);
    gx_cache = (GXStateCache *)lc;
    av_disp_init();
    av_load_set_alloc_func(aligned);
    av_load_set_free_func(free);
    av_disp_alloc_mtx_buffers(256, 0);
    gxutil_init();
    av_frame_set_default_vtx_fmt();
    if (textures) list = av_load_texture_list_from_memory(textures, 0);
    archive = av_load_model_archive_from_memory(model, 0, list);
    if (common) av_load_init_external_textures(archive, av_load_texture_list_from_memory(common, 0), remap);
    for (i = 0; i < archive->count; i++) {
        AvModel *m = archive->entries[i].model;
        printf("model %u %s", i, archive->entries[i].name);
        if (m) {
            printf(" flags=%x radius=%.2f layers=%d materials=%d+%d", m->flags, m->radius, m->textureCount, m->opaqueCount, m->translucentCount);
            if (m->radius > radius) { radius = m->radius; center = m->center; }
        }
        printf("\n");
    }
    return archive->count;
}

void carview_draw(f32 angle, int only) {
    f32 (*m)[4] = av_system_mathutil_data->mtxA;
    f32 s = sinf(angle), c = cosf(angle), tilt = 0.35f, ts = sinf(tilt), tc = cosf(tilt), dist = radius * 2.4f;
    static GXLightObj light;
    GXColor white = {255, 255, 255, 255};
    u32 i;

    gxutil_set_perspective(50.0f, 4.0f / 3.0f, radius * 0.01f, radius * 10.0f);
    /* rotate about y, tilt, move away */
    m[0][0] = c;       m[0][1] = 0.0f; m[0][2] = s;
    m[1][0] = ts * s;  m[1][1] = tc;   m[1][2] = -ts * c;
    m[2][0] = -tc * s; m[2][1] = ts;   m[2][2] = tc * c;
    for (i = 0; i < 3; i++) m[i][3] = -(m[i][0] * center.x + m[i][1] * center.y + m[i][2] * center.z);
    m[2][3] -= dist;
    GXInitLightPos(&light, 1000.0f, 3000.0f, 2000.0f);
    GXInitLightDir(&light, 0.0f, 0.0f, -1.0f);
    GXInitLightColor(&light, white);
    GXInitLightSpot(&light, 0.0f, GX_SP_OFF);
    GXInitLightDistAttn(&light, 0.0f, 1.0f, GX_DA_OFF);
    GXLoadLightObjImm(&light, GX_LIGHT0);
    av_material_set_light_mask(GX_LIGHT0);
    av_material_set_ambient_color(0.35f, 0.35f, 0.35f);
    gx_cache_set_z_mode(1, GX_LEQUAL, 1);
    gxutil_load_pos_nrm_mtx(m, GX_PNMTX0);
    for (i = 0; i < archive->count; i++)
        if (archive->entries[i].model && (only < 0 || only == (int)i)) {
            av_disp_reset_model_mtxs(archive->entries[i].model, 0);
            av_disp_draw_model(archive->entries[i].model);
        }
}
