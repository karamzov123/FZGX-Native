/* The game's own start-up without what only the console needs: exception vectors, page tables, and the two loaders that
 * decrypt and unpack the main module. Compiled with the game's headers. */
#include "game/game_camera.h"
#include "rel/main_rel/perspective.h"
#include "host.h"
#include "port.h"
#include "dol/av.h"
#include "mathutil_data.h"
#include "dol/avfile.h"
#include "dolphin/os_address.h"
#include "game/language.h"
#include "game/machine_parameters.h"
#include "game/machine_record.h"
#include "game/mode.h"
#include "game/race_mode.h"
#include "game/race_state.h"
#include "game/main_rel/car_types.h"
#include "game/main_rel/car_flags.h"
#include "game/tv_mode.h"

void OSInit(void);
void game_main_init(void);
void main_rel_prolog(void);
void port_smooth_effects(void);
extern s32 main_language;
extern u8 boot_picture_image[0x8C000];
extern u8 game_race_mode;
void game_set_start_flags(s32 value);
extern u8 game_course_view_waiting_for_bgm;
extern s16 game_submode;
extern u32 game_rand_seed;
extern s32 game_submode_timer;
int load_is_busy(void);
int ghost_is_loading(void);
void game_init_race_state(void *setup, u8 lap_count, u8 time_limit_laps, u8 course_or_cup, u8 next_game_mode, u8 racers, u32 flags);
void game_set_player_entrants(u8 count, MachineEntrant *src);
void game_set_demo_player_car_count(u8 value);
BOOL DVDOpen(const char *path, DVDFileInfo *file);

void port_run_game(void) {
    DVDFileInfo file;
    host_flush_tiny_floats();
    OSInit();
    DVDInit();
    if (!DVDOpen("/port/boot_picture.bin", &file)) OSPanic(__FILE__, __LINE__, "import the disc again: no boot picture");
    DVDReadPrio(&file, boot_picture_image, sizeof boot_picture_image, 0, 2);
#if VERSION == VERSION_JPN
    main_language = LANGUAGE_JAPANESE;   /* the disc lacks the pictures of the menus in English */
#else
    main_language = LANGUAGE_ENGLISH;    /* as main() in game_main.c */
#endif
#if VERSION == VERSION_PAL
    tv_mode_question.state = TV_MODE_DONE;      /* always 60 Hz (stubs.c) */
#endif
    game_main_init();
    main_rel_prolog();
    port_smooth_effects();
}

/* Replaces the function of _prolog.c, which turns the table around in place; import_disc.py has done that already, for a table at
 * the console's address. Here it is an ordinary object: on that address the program's own memory lies at times. */
u8 port_car_table[0x8000] __attribute__((aligned(32)));
void main_load_car_data(void) {
    DVDFileInfo file;
    if (!DVDOpen("/game/cardata.lz", &file) || file.length < sizeof(CarData)) OSPanic(__FILE__, __LINE__, "no car table");
    if (file.length > sizeof port_car_table) OSPanic(__FILE__, __LINE__, "the car table has %u bytes", file.length);
    DVDReadPrio(&file, port_car_table, OSRoundUp32B(file.length), 0, 2);
    CarData *cars = (CarData *)port_car_table;
    struct { MachineParameterRecord *records; int count; } parts[] = {{cars->machines, 41}, {cars->bodies, 25}, {cars->cockpits, 25}, {cars->boosters, 25}};
    for (int i = 0; i < 4; ++i)
        for (int k = 0; k < parts[i].count; ++k) {
            const uintptr_t at = (uintptr_t)parts[i].records[k].name - 0x23800000;
            if (at >= file.length) OSPanic(__FILE__, __LINE__, "car table: name %d of part %d at %lx", k, i, at);
            parts[i].records[k].name = (char *)port_car_table + at;
        }
}

/* Replaces the function of load.c. The file cache lies between the sound data and the captured pictures (0x704000 to 0xF23FFF);
 * files are larger here, so it gets the auxiliary memory that the console does not have (os.c). */
extern u32 load_aram_start, load_aram_end;
void load_set_aram_range(u32 start, u32 end) {
    load_aram_start = 0x1000000;
    load_aram_end = 0x3FFFFFF;
}

/* For tests, once a frame:
 * - FZGX_START="stage:mode:racers:machine[:laps]" (e.g. "9:3:30:6" for Practice on stage 9,
 *   "9:2:1:6" for Time Attack) boots straight into the race from the opening logos. Without laps it has 3, and Practice does not end,
 *   mirroring gx-forge's Dolphin direct-start patch.
 * - FZGX_AUTODRIVE lets the computer drive player 1's car as soon as its engine runs. */
void car_set_cpu_control(CarBody *car);
CarBody *car_get_first_body(void);
char *getenv(const char *name);
static int parse_u32(const char **p, int *out) {
    int v = 0, any = 0;
    while (**p >= '0' && **p <= '9') {
        v = v * 10 + (**p - '0');
        (*p)++;
        any = 1;
    }
    *out = v;
    return any;
}

#include "game/race_result.h"
/* FZGX_PODIUM="pilot:pilot:pilot" (0 to 40) goes from the title to the debug menu that the game still has for the end of a cup;
 * A shows it with these three. */
static void port_podium_frame(void) {
    static int state = -1, pilots[3];
    if (state < 0) {
        const char *p = getenv("FZGX_PODIUM");
        state = p && parse_u32(&p, &pilots[0]) && *p++ == ':' && parse_u32(&p, &pilots[1]) && *p++ == ':' && parse_u32(&p, &pilots[2]);
    }
    if (!state) return;
    if (mode_current == MD_TITLE && mode_next == -1 && mode_next_submode == -1) mode_next = MD_WINNING;
    if (mode_current == MD_WINNING && mode_current_submode == SMD_WIN_MENU)
        for (int i = 0; i < 3; ++i) game_race_result.entries[i].type = game_race_result.entries[i].car = pilots[i];
}

static void port_direct_start_frame(void) {
    /* state: -3 = unparsed, -1 = disabled/done, -2 = race mode requested, >=0 = frames at title */
    static int state = -3;
    static int stage, mode, racers, machine, laps;
    if (state == -1) return;
    if (port_online()) {        /* everybody is here: on to the menu */
        if (mode_current != MD_TITLE || mode_next != -1 || mode_next_submode != -1) return;
        mode_next = MD_SEL;
        state = -1;
        return;
    }
    if (state == -3) {
        const char *spec = getenv("FZGX_START");
        if (!spec || !parse_u32(&spec, &stage) || *spec++ != ':'
            || !parse_u32(&spec, &mode) || *spec++ != ':'
            || !parse_u32(&spec, &racers) || *spec++ != ':'
            || !parse_u32(&spec, &machine)
            || (*spec == ':' && (++spec, !parse_u32(&spec, &laps) || laps < 1 || laps > 9))
            || stage < 1 || stage > 50 || (mode != 2 && mode != 3) || racers < 1 || racers > 30 || machine < 0 || machine > 40) {
            state = -1;
            return;
        }
        state = 0;
    }
    /* Phase 1: once course view has finished preloading cars/ghosts, end it
     * immediately through its normal exit path (game_course_view_exit ->
     * SMD_GAME_RACE_START) so the player lands straight on the starting grid. */
    if (state == -2) {
        if (mode_current == MD_GAME && game_submode == SMD_GAME_COURSE_VIEW
            && game_course_view_waiting_for_bgm == 0 && !load_is_busy() && ghost_is_loading() == 0) {
            if (game_submode_timer > 1) {
                game_submode_timer = 1;
            }
            state = -1;
        }
        return;
    }

    /* Phase 0: jump straight to MD_GAME on the first frame of MD_TITLE
     * (after PACK0/common init, zero logo screen wait). */
    if (mode_current == MD_TITLE && mode_next == -1 && mode_next_submode == -1) {
        MachineEntrant entrant = {
            .cleared_lead_byte = 0,
            .car = (u8)machine,
            .color = 1,
            .emblem_count = 0,
            .part_count = 0,
            .cleared_byte = 0,
            .name = { 'A', 'V', ' ', ' ', ' ' },
            .balance = 0x32,
        };
        if (mode == RACE_MODE_PRACTICE && laps) {       /* as sel_setup_race does */
            mode = RACE_MODE_NO_RECORD;
            game_set_start_flags(RACE_FLAG_BOOST_FROM_START | RACE_FLAG_PRACTICE);
        }
        game_race_mode = (u8)mode;
        game_init_race_state(NULL, laps ? (u8)laps : 3, 1, (u8)stage, 1, (u8)racers, 0);
        game_set_player_entrants(1, &entrant);
        game_set_demo_player_car_count(1);
        mode_next = MD_GAME;
        mode_next_submode = -1;
        state = -2;
    }
}

const f32 *port_view_matrix(void) { return (const f32 *)av_system_mathutil_data->mtxB; }
const f32 *port_matrix_a(void) { return (const f32 *)av_system_mathutil_data->mtxA; }

/* The picture got another shape: views keep theirs from when they were set up. */
extern float port_get_aspect_ratio(void);
extern GameCamera *game_camera_entries;
extern LiveCamera *live_camera;
static void follow_aspect(void) {
    static float last;
    float now = port_get_aspect_ratio(), fovy, aspect, near, far;
    int i;
    if (last != 0.0f && now != last) {
        for (i = 0; game_camera_entries && i < 4; i++) game_camera_entries[i].asp *= now / last;
        if (live_camera) live_camera->asp *= now / last;
        get_perspective(&fovy, &aspect, &near, &far);
        if (near > 0.0f) set_perspective(fovy, aspect * now / last, near, far);
    }
    last = now;
}

/* FZGX_TRACE_STATE=1: once a second, a checksum of every car's motion. With FZGX_FIXED_CLOCK=1 it is the same in each run and on each
 * system; online play will need that. */
#include "rel/main_rel/car_api.h"
static u32 last_sum, sum_number;
u32 port_state_sum(u32 *number) { *number = sum_number; return last_sum; }
static void trace_state(const CarBody *cars) {
    static int on = -1, frame;
    u32 sum = 2166136261u;
    if (on < 0) on = getenv("FZGX_TRACE_STATE") != 0;
    static int slides[2];       /* corners without grip: of players, of rivals */
    if (on && cars) for (int i = 0; i < car_get_count(); ++i) for (int j = 0; j < 4; ++j)
        slides[(cars[i].flags & BODY_CPU) != 0] += (cars[i].corners[j].flags & CORNER_SLIDING) != 0;
    if (++frame % 60 != 0 || (!on && !port_online())) return;
    if (cars) for (int i = 0; i < car_get_count(); ++i)
        for (const u8 *b = (const u8 *)&cars[i].pos; b < (const u8 *)&cars[i].accel_power; ++b) sum = (sum ^ *b) * 16777619u;
    if (on) OSReport("state %d cars %08x seed %08x slides %d %d\n", frame, sum, game_rand_seed, slides[0], slides[1]);
    last_sum = sum ^ game_rand_seed * 31, sum_number = frame / 60;
}

/* FZGX_TRACE_FACES=N: every N frames, and while they differ for more than a second, the first six cars of the race and the six
 * portraits on the left; also cars whose place does not fit the distance they have raced. */
#include "rel/main_rel/face.h"
#include "rel/main_rel/sel_static_api.h"
#include "game/name_tables.h"
FaceListEntry *face_find_by_rank(s32 player);
int sprintf(char *, const char *, ...);
int atoi(const char *);
static void trace_faces(void) {
    static int every = -1, frame, wrong;
    char line[300];
    int n = 0, same = 1;
    if (every < 0) every = getenv("FZGX_TRACE_FACES") ? atoi(getenv("FZGX_TRACE_FACES")) : 0;
    ++frame;
    if (!every || mode_current != MD_GAME || !face_entries || !car_get_first_body()) return;
    for (int r = 0; r < face_entry_count; ++r) {
        const FaceListEntry *f = face_find_by_rank(r);
        int car = -1;
        for (int i = 0; i < car_get_count(); ++i) if (car_get_rank(i) == r) car = i;
        n += sprintf(line + n, " %d/%d", car, f ? (int)f->car_index : -1);
        if (car >= 0) n += sprintf(line + n, " %s", rob_chara_file_names[sels_get_car_chara_id(sels_get_stock_car(car_get_kind(car)))]);
        if (f) n += sprintf(line + n, " (%d)", (int)f->change_delay);
        same &= f && car == (int)f->car_index;
    }
    for (int i = 0; i < car_get_count(); ++i) for (int j = 0; j < car_get_count(); ++j) {
        const CarBody *a = car_get_body(i), *b = car_get_body(j);
        const f32 x = a->progress->race_distance, y = b->progress->race_distance;
        if ((a->flags | b->flags) & (BODY_NOT_RANKED | BODY_FINISHED | BODY_RETIRED)) continue;
        if (x != x || (x > y && car_get_rank(i) > car_get_rank(j))) same = 0, OSReport("faces %d: place %d of car %d (%f) against place %d of car %d (%f)\n", frame, car_get_rank(i), i, x, car_get_rank(j), j, y);
    }
    wrong = same ? 0 : wrong + 1;
    if (frame % every == 0 || wrong % 60 == 59) OSReport("faces %d submode %d wrong %d me %d:%s\n", frame, game_submode, wrong, car_get_rank(0), line);
}

int port_cpu_pilot(void);       /* settings.cpp */
static void port_keep_grip(CarBody *car);
void port_stats_frame(void);    /* stats.c */
void port_view_layout(void);    /* views.c */
void port_test_frame(void) {
    static int env_on = -1;
    CarBody *car;
    follow_aspect();
    port_view_layout();
    port_direct_start_frame();
    port_podium_frame();
    car = car_get_first_body();
    port_keep_grip(car);
    port_stats_frame();
    trace_state(car);
    trace_faces();
    if (env_on < 0) env_on = getenv("FZGX_AUTODRIVE") != 0;
    const int cpu_on = env_on || port_cpu_pilot();
    if (car) for (int i = 0; i < car_get_count(); ++i, ++car) {
        const s8 port = car->port;
        if (port < 0 || port > 3) continue;
        if (cpu_on) {
            if ((car->flags & (BODY_RUNNING | BODY_CPU | BODY_CPU_CONTROL | BODY_FINISHED | BODY_ENERGY_OUT)) != BODY_RUNNING) continue;
            car_set_cpu_control(car);
            car->port = port;       /* still the player's: the race ends when this port's car has finished */
        } else if ((car->flags & (BODY_RUNNING | BODY_CPU | BODY_CPU_CONTROL | BODY_FINISHED | BODY_ENERGY_OUT)) == (BODY_RUNNING | BODY_CPU_CONTROL)) {
            car->flags &= ~BODY_CPU_CONTROL;
        }
    }
}

/* rules.txt of the mods, as tools/import_disc.py wrote it: a name and a number on each line. */
#include <stdio.h>
#include <string.h>
#include "game/cup.h"
#include "game/race_select.h"
#include "game/race_mode.h"
#include "rel/main_rel/ranking_d_api.h"
static struct { int vs_racers, vs_class, grip; } rules = {0, -1, 0};
static void read_rules(void) {
    static int done;
    const char *folder = getenv("FZGX_CHANGED_FILES");
    char path[4096], name[32];
    int value;
    FILE *file;
    if (done++ || !folder || snprintf(path, sizeof path, "%s/rules.txt", folder) >= (int)sizeof path || !(file = fopen(path, "r"))) return;
    while (fscanf(file, "%31s %d", name, &value) == 2) {
        if (!strcmp(name, "vs_racers") && value > 4 && value <= 30) rules.vs_racers = value;
        if (!strcmp(name, "vs_class") && value >= 0 && value <= CLASS_MASTER + 1) rules.vs_class = value;
        if (!strcmp(name, "grip")) rules.grip = value == 1;
    }
    fclose(file);
}
/* `grip = perfect`: every machine, of players and rivals, goes where its nose points. Three things are needed for that:
 * - grip_factor, how fast the travel follows the nose: the weakest machines drift 30 degrees outwards without it. The best have 0.22,
 *   but the rivals' driving counts on some drift, and with more than 0.15 they scrape along the walls.
 * - steer_torque: grip also holds the nose back, so heavy machines would hardly turn. What counts then is the force for each kilogram.
 * - no sliding: the console's game gives full grip for some frames after the accelerator was let go and pressed again
 *   (car_phys_update_drift_flags); here those frames do not end.
 * The game asks for the values when a race starts (car.c) and in each frame (game.c), so they have to be right where it asks. */
#include "game/machine_parameters.h"
#include "rel/main_rel/coli_b_api.h"
static void port_perfect_handling(MachineParameterRecord *machine) {
    read_rules();
    if (!rules.grip) return;
    if (machine->grip_factor < 0.15f) machine->grip_factor = 0.15f;
    if (machine->steer_torque < 0.165f * machine->weight) machine->steer_torque = 0.165f * machine->weight;
}
MachineParameterRecord *port_machine_parameters(s16 port, s16 kind, MachineParameterRecord *out) {   /* room_prefix.h */
    MachineParameterRecord *machine = car_get_machine_parameters(port, kind, out);
    if (machine) port_perfect_handling(machine);
    return machine;
}
void port_init_car(CarBody *car, MachineParameterRecord *machine) {     /* car.c, see CMakeLists.txt */
    port_perfect_handling(machine);
    car_phys_init(car, machine);
}
static void port_keep_grip(CarBody *car) {
    read_rules();
    if (!rules.grip || !car) return;
    for (int i = 0; i < car_get_count(); ++i, ++car) car->grip_timer = 2;
}

/* For the menu's page about the machines (machines.cpp). */
#include "machines.h"
#include "rel/main_rel/car_name.h"
#include "game/car_id.h"
#include "game/language.h"
extern s32 sels_stock_car_ratings[41][3];       /* body, boost, grip: 1 is A, 5 is E */
static void port_machine_fill(const MachineParameterRecord *m, PortMachine *out) {
    const float values[PORT_MACHINE_VALUES] = {m->weight, m->damage_scale, m->accel_power, m->top_speed_factor, m->boost_power, m->boost_duration,
        m->steer_torque, m->grip_factor, m->steer_yaw_scale, m->side_speed_drag, m->slide_yaw_scale, m->slide_steer_torque,
        m->grip_limit, m->drift_grip_limit, m->drift_torque_scale, m->slip_scale, m->grip_frames};
    memcpy(out->values, values, sizeof values);
}
int port_machine(int kind, PortMachine *out) {
    MachineParameterRecord m;
    if (kind < 0 || kind > CAR_GARAGE || CAR_DATA->machines[0].weight == 0.0f) return 0;        /* not loaded yet */
    if (kind == CAR_GARAGE) {                   /* the one the player races with, built from parts */
        const CarBody *car = mode_current == MD_GAME ? car_get_first_body() : 0;
        if (!car || car->kind < CAR_GARAGE || car->port != 0) return 0;
        if (!port_machine_parameters(0, car->kind, &m)) return 0;
        snprintf(out->name, sizeof out->name, "%s", car->name);
        memset(out->ratings, 0, sizeof out->ratings);
    } else {
        port_machine_parameters(0, kind, &m);
        car_get_name(kind, LANGUAGE_ENGLISH, out->name);
        for (int i = 0; i < 3; ++i) out->ratings[i] = (char)('A' - 1 + sels_stock_car_ratings[kind][i]);
    }
    port_machine_fill(&m, out);
    return 1;
}
/* The machine under a player's cursor, also one from a garage: its record is found as sels_disp_car_name does it. */
#include "game/machine_record.h"
#include "rel/main_rel/game_api.h"
#include "rel/main_rel/sel_static_disp_d_api.h"
#include "rel/main_rel/sel_static_api.h"
int port_machine_under_cursor(int player, PortMachine *out) {
    const int kind = race_select.players[player].car;
    MachineRecord *const brought = game_get_machine_records_ptr(), *record = sels_get_machine_records();
    MachineParameterRecord m;
    if (kind < CAR_GARAGE) return port_machine(kind, out);
    if (kind >= CAR_PLAYER_MADE) record = brought + (kind - CAR_PLAYER_MADE);
    else record += record == brought ? player : kind - CAR_GARAGE;
    if (!(record->flags & MACHINE_FROM_PARTS)) return record->car < CAR_GARAGE && port_machine(record->car, out);
    if (CAR_DATA->machines[0].weight == 0.0f) return 0;
    parts_calc_car_parameters(record->parts[0].id, record->parts[1].id, record->parts[2].id, &m);
    port_perfect_handling(&m);
    parts_get_car_name(record->parts[0].id, record->parts[1].id, record->parts[2].id, out->name, LANGUAGE_ENGLISH);
    memset(out->ratings, 0, sizeof out->ratings);
    port_machine_fill(&m, out);
    return 1;
}
int port_machine_choosing(void) { return mode_current == MD_SEL && mode_current_submode == SMD_SEL_MACHINE; }
int port_machine_now(void) {    /* the one under the cursor, or in the race; -1: none */
    if (port_machine_choosing()) {
        const int kind = race_select.players[race_select.port & 3].car;
        return kind < CAR_GARAGE ? kind : -1;
    }
    const CarBody *car = mode_current == MD_GAME ? car_get_first_body() : 0;
    return !car ? -1 : car->kind < CAR_GARAGE ? car->kind : CAR_GARAGE;
}
/* sel_prefix.h: what the menus chose. With CPU rivals on, VS Battle is a race of four. */
void port_init_race_from_menu(void *setup, u8 lap_count, u8 time_limit_laps, u8 course_or_cup, u8 next_game_mode, u8 racers, u32 flags) {
    read_rules();
    if (race_select.mode == RACE_MODE_VS_BATTLE && !(race_select.flags & SELECT_AX) && race_select.cpu_on == 1) {
        if (rules.vs_racers) racers = rules.vs_racers;
        if (rules.vs_class >= 0) race_select.class_id = rules.vs_class;
    }
    game_init_race_state(setup, lap_count, time_limit_laps, course_or_cup, next_game_mode, racers, flags);
}
int port_highest_class(void) {      /* class_prefix.h */
    return CLASS_MASTER + (rules.vs_class == CLASS_MASTER + 1 && game_race_mode == RACE_MODE_VS_BATTLE);
}
const u16 *port_vs_points(void) {   /* room_prefix.h */
    static u16 many[30];
    int i;
    if (game_race_state.racer_count <= 4) return ranking_vs_points;
    for (i = 0; i < 30; i++) many[i] = game_race_points_by_place[i];
    return many;
}
void game_reset_four_standings(void);
void game_reset_standings(void) {   /* room_prefix.h */
    game_reset_four_standings();
    memset(game_race_state.vs_points, 0, sizeof game_race_state.vs_points);
    memset(game_race_state.vs_win_counts, 0, sizeof game_race_state.vs_win_counts);
}

/* unlock_prefix.h: what the player may choose. */
#include "game/game_progress.h"
#include "rel/main_rel/spline_api.h"
int port_everything_open(void);
s32 port_is_car_open(s16 car) { return game_progress_is_car_owned(car) || (port_everything_open() && car >= 0 && car < 41); }
s32 port_is_part_open(s32 part) { return game_progress_is_part_owned(part) || (port_everything_open() && part >= 0 && part < 75); }
s32 port_is_course_open(u8 course) { return game_progress_is_course_owned(course) || (port_everything_open() && course < 6); }
s32 port_is_chapter_open(u8 difficulty, u8 chapter) { return game_progress_is_chapter_owned(difficulty, chapter) || (port_everything_open() && chapter < 10); }
u8 port_is_music_open(s32 music) { return game_progress_is_music_owned(music) || port_everything_open(); }
u32 port_is_master_class_open(void) { return game_progress_is_master_class_unlocked() || port_everything_open(); }
int port_is_diamond_cup_open(void) { return game_progress_is_diamond_cup_unlocked() || port_everything_open(); }
s32 port_is_ax_cup_open(s32 grand_prix) { return game_progress_is_ax_cup_unlocked(grand_prix) || port_everything_open(); }
s32 port_is_ending_movie_open(u32 car) { return game_progress_is_ending_movie_unlocked(car) || (port_everything_open() && car < 41); }
u16 port_missing_chapters(void) { return port_everything_open() ? 0xFFC0 & ~game_progress.story[0].chapters_owned : 0; }

#include "rel/main_rel/effect_api.h"
s32 port_effect_type(const EffectObject *effect) { return effect->type; }
