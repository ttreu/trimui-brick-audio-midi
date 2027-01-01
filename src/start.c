// Own program start, works with glibc 2.17 and newer
#include "old-glibc.h"
extern int main(int, char **);
extern int __libc_start_main(int (*)(int, char **), int, char **, void (*)(void), void (*)(void), void (*)(void), void *);
__attribute__((used)) static void go(long *sp, void (*fini)(void)) { __libc_start_main(main, (int)sp[0], (char **)(sp + 1), 0, 0, fini, sp); __builtin_trap(); }
__asm__(".globl _start\n.type _start,%function\n_start:\n mov x29,#0\n mov x30,#0\n mov x1,x0\n mov x0,sp\n b go\n");
