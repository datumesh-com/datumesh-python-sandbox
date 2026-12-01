/* Reproducible pre-initialisation (step 4 only, preloaded into the componentize-py process).
   1. Randomness: componentize-py 0.25.1 snapshots the guest with the host's real random source
   (its WASI context offers no seed), so Python's hash seed and random seed differ in every build's snapshot.
   Preloaded into the componentize-py process (step 4 only), this gives getrandom() and getentropy() one fixed
   stream (splitmix64 from a constant). The snapshot then holds the same seeds every build. At run time Datumesh
   supplies randomness itself; nothing here is in the component.
   2. Directory order: componentize-py meets the extension modules (and links them) in the order the filesystem lists
   the site directory, which differs between filesystems; readdir() here lists every directory sorted by name. */
#define _GNU_SOURCE
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>
#include <pthread.h>
#include <stdarg.h>
#include <dlfcn.h>
#include <sys/syscall.h>
#include <dirent.h>
#include <stdlib.h>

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

/* Sorted directory listings: the first readdir of a DIR* reads all its entries with the real readdir64, sorts them
   by name, and then serves them in that order. */
struct listing { DIR *d; struct dirent64 *e; size_t n, i; struct listing *next; };
static struct listing *listings = 0;
static pthread_mutex_t dlock = PTHREAD_MUTEX_INITIALIZER;
static int byname(const void *a, const void *b) {
    return strcmp(((const struct dirent64 *)a)->d_name, ((const struct dirent64 *)b)->d_name);
}
static struct dirent64 *(*real_readdir64(void))(DIR *) {
    static struct dirent64 *(*f)(DIR *) = 0;
    if (!f) f = (struct dirent64 *(*)(DIR *))dlsym(RTLD_NEXT, "readdir64");
    return f;
}
static struct dirent64 *sorted_next(DIR *d) {
    pthread_mutex_lock(&dlock);
    struct listing *l = listings;
    while (l && l->d != d) l = l->next;
    if (!l) {
        l = calloc(1, sizeof *l); l->d = d; size_t cap = 64; l->e = malloc(cap * sizeof *l->e);
        struct dirent64 *x;
        while ((x = real_readdir64()(d))) {
            if (l->n == cap) { cap *= 2; l->e = realloc(l->e, cap * sizeof *l->e); }
            memcpy(&l->e[l->n++], x, sizeof *x);
        }
        qsort(l->e, l->n, sizeof *l->e, byname);
        l->next = listings; listings = l;
    }
    struct dirent64 *r = l->i < l->n ? &l->e[l->i++] : 0;
    pthread_mutex_unlock(&dlock);
    return r;
}
struct dirent64 *readdir64(DIR *d) { return sorted_next(d); }
struct dirent *readdir(DIR *d) { return (struct dirent *)sorted_next(d); }
void rewinddir(DIR *d) {
    pthread_mutex_lock(&dlock);
    for (struct listing *l = listings; l; l = l->next) if (l->d == d) l->i = 0;
    pthread_mutex_unlock(&dlock);
    static void (*real)(DIR *) = 0;
    if (!real) real = (void (*)(DIR *))dlsym(RTLD_NEXT, "rewinddir");
    real(d);
}
int closedir(DIR *d) {
    pthread_mutex_lock(&dlock);
    for (struct listing **pp = &listings; *pp; pp = &(*pp)->next)
        if ((*pp)->d == d) { struct listing *l = *pp; *pp = l->next; free(l->e); free(l); break; }
    pthread_mutex_unlock(&dlock);
    static int (*real)(DIR *) = 0;
    if (!real) real = (int (*)(DIR *))dlsym(RTLD_NEXT, "closedir");
    return real(d);
}
