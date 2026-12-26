/* The game's own start-up without what only the console needs: exception vectors, page tables, and the two loaders that
 * decrypt and unpack the main module. Compiled with the game's headers. */
#include "port.h"
#include "dol/avfile.h"
#include "dolphin/os_address.h"
#include "game/language.h"
#include "game/machine_parameters.h"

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
