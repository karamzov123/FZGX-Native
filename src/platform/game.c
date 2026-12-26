/* The game's own start-up without what only the console needs: exception vectors, page tables, and the two loaders that
 * decrypt and unpack the main module. Compiled with the game's headers. */
#include "port.h"
#include "dol/avfile.h"
#include "dolphin/os_address.h"
#include "game/language.h"
#include "game/machine_parameters.h"
#include "game/main_rel/car_types.h"
#include "game/main_rel/car_flags.h"

void OSInit(void);
void game_main_init(void);
void main_rel_prolog(void);
extern s32 main_language;
extern u8 boot_picture_image[0x8C000];
BOOL DVDOpen(const char *path, DVDFileInfo *file);

void port_run_game(void) {
    DVDFileInfo file;
    OSInit();
    DVDInit();
    if (!DVDOpen("/port/boot_picture.bin", &file)) OSPanic(__FILE__, __LINE__, "import the disc again: no boot picture");
    DVDReadPrio(&file, boot_picture_image, sizeof boot_picture_image, 0, 2);
    main_language = LANGUAGE_ENGLISH;    /* as main() in game_main.c */
    game_main_init();
    main_rel_prolog();
}

/* Replaces the function of _prolog.c, which turns the table around in place; import_disc.py has done that already. */
void main_load_car_data(void) {
    DVDFileInfo file;
    if (!DVDOpen("/game/cardata.lz", &file) || file.length < sizeof(CarData)) OSPanic(__FILE__, __LINE__, "no car table");
    DVDReadPrio(&file, port_map((uintptr_t)CAR_DATA, OSRoundUp32B(file.length)), OSRoundUp32B(file.length), 0, 2);
}

/* Replaces the function of load.c. The file cache lies between the sound data and the captured pictures (0x704000 to 0xF23FFF);
 * files are larger here, so it gets the auxiliary memory that the console does not have (os.c). */
extern u32 load_aram_start, load_aram_end;
void load_set_aram_range(u32 start, u32 end) {
    load_aram_start = 0x1000000;
    load_aram_end = 0x3FFFFFF;
}

/* For tests, once a frame: with FZGX_AUTODRIVE the computer drives player 1's car as soon as its engine runs. */
void car_set_cpu_control(CarBody *car);
CarBody *car_get_first_body(void);
char *getenv(const char *name);
void port_test_frame(void) {
    static int on = -1;
    CarBody *car = car_get_first_body();
    if (on < 0) on = getenv("FZGX_AUTODRIVE") != 0;
    if (on && car && (car->flags & (BODY_RUNNING | BODY_CPU | BODY_CPU_CONTROL | BODY_FINISHED | BODY_ENERGY_OUT)) == BODY_RUNNING && car->port == 0) {
        car_set_cpu_control(car);
        car->port = 0;      /* still the player's: the race ends when this port's car has finished */
    }
}
