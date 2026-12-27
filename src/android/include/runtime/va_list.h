/* In place of the game's header: its code passes an argument list on as a pointer, as an array type does. ARM's is a structure. */
#ifndef RUNTIME_VA_LIST_H
#define RUNTIME_VA_LIST_H
typedef struct { __builtin_va_list list; } game_va_list[1];
#define __va_list game_va_list          /* the compiler has a type of that name */
#define PPC_VA_START(ap, last) __builtin_va_start((ap)->list, last)
#define PPC_VA_ARG(ap, type) __builtin_va_arg((ap)->list, type)
#define PPC_VA_END(ap) __builtin_va_end((ap)->list)
#endif
