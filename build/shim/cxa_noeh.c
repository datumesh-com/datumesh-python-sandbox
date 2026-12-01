/* N2: componentize-py 0.25.1 links libc++/libc++abi from wasm32-wasip2/noeh, which has no __cxa_throw.
   numpy's C++ (pocketfft, unique.cpp) is compiled with -fexceptions and without wasm EH, so catch blocks are dropped
   and a throw calls these. A throw prints and aborts (a trap in the component). Hidden, one copy per extension. */
#include <stdio.h>
#include <stdlib.h>
#define H __attribute__((visibility("hidden")))
H void *__cxa_allocate_exception(size_t n) { void *p = malloc(n); if (!p) abort(); return p; }
H void __cxa_free_exception(void *p) { free(p); }
H __attribute__((noreturn)) void __cxa_throw(void *e, void *tinfo, void (*dest)(void *)) {
    (void)e; (void)tinfo; (void)dest; fputs("numpy: C++ exception thrown in a build without exception handling; aborting\n", stderr); abort(); }
