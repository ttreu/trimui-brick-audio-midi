// The Brick has glibc 2.33, the build system a newer one: ask for older versions of these functions
#if defined(__linux__) && defined(__aarch64__)
__asm__(".symver __libc_start_main,__libc_start_main@GLIBC_2.17");
#endif
