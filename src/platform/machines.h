/* What the game keeps about a machine and never shows; game.c fills it in for machines.cpp. */
#ifndef PORT_MACHINES_H
#define PORT_MACHINES_H
enum { PORT_MACHINE_VALUES = 17 };      /* in the order of kValues in machines.cpp */
typedef struct PortMachine {
    char name[64];
    char ratings[3];                    /* body, boost, grip: 'A' to 'E' as the game shows them; 0: a machine built from parts */
    float values[PORT_MACHINE_VALUES];
} PortMachine;
#ifdef __cplusplus
extern "C" {
#endif
int port_machine(int kind, PortMachine *out);   /* 0 to 40 as the game counts them, 41: the player's own; 0: there is none */
int port_machine_under_cursor(int player, PortMachine *out);     /* on that screen, also one from a garage */
int port_machine_now(void);
int port_machine_choosing(void);                /* the screen to choose a machine is shown */
#ifdef __cplusplus
}
#endif
#endif
