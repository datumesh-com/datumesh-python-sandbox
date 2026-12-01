/* Reproducible pre-initialisation: componentize-py 0.25.1 snapshots the guest with the host's real random source
   (its WASI context offers no seed), so Python's hash seed and random seed differ in every build's snapshot.
   Preloaded into the componentize-py process (step 4 only), this gives getrandom() and getentropy() one fixed
   stream (splitmix64 from a constant). The snapshot then holds the same seeds every build. At run time Datumesh
   supplies randomness itself; nothing here is in the component. */
#define _GNU_SOURCE
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>
#include <pthread.h>
#include <stdarg.h>
#include <dlfcn.h>
#include <sys/syscall.h>

static uint64_t state = 0x6461747565736864ULL; /* "datumesh"-ish constant */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static uint64_t next(void) {
    uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static void fill(void *buf, size_t n) {
    unsigned char *p = buf;
    pthread_mutex_lock(&lock);
    while (n) { uint64_t v = next(); size_t k = n < 8 ? n : 8; memcpy(p, &v, k); p += k; n -= k; }
    pthread_mutex_unlock(&lock);
}

ssize_t getrandom(void *buf, size_t n, unsigned int flags) { (void)flags; fill(buf, n); return (ssize_t)n; }
int getentropy(void *buf, size_t n) { fill(buf, n); return 0; }

/* Rust's getrandom crate (0.2) calls syscall(SYS_getrandom, ...) directly: that number is answered here, every
   other syscall goes to the real one with its arguments unchanged. */
long syscall(long nr, ...) {
    va_list ap; long a[6]; va_start(ap, nr); for (int i = 0; i < 6; i++) a[i] = va_arg(ap, long); va_end(ap);
    if (nr == SYS_getrandom) { fill((void *)a[0], (size_t)a[1]); return a[1]; }
    static long (*real)(long, ...) = 0;
    if (!real) real = (long (*)(long, ...))dlsym(RTLD_NEXT, "syscall");
    return real(nr, a[0], a[1], a[2], a[3], a[4], a[5]);
}
