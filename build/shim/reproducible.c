/* Reproducible pre-initialisation (step 4 only, preloaded into the componentize-py process).
   1. Randomness: componentize-py 0.25.1 snapshots the guest with the host's real random source
   (its WASI context offers no seed), so Python's hash seed and random seed differ in every build's snapshot.
   Preloaded into the componentize-py process (step 4 only), this gives getrandom() and getentropy() one fixed
   stream per thread (splitmix64 from a constant). The snapshot then holds the same seeds every build. At run time Datumesh
   supplies randomness itself; nothing here is in the component.
   2. Directory order: componentize-py meets the extension modules (and links them) in the order the filesystem lists
   the site directory, which differs between filesystems; readdir() here lists every directory sorted by name.
   3. Clocks: modules record times at import (logging's start time, for one), so the guest's clock readings during
   pre-initialisation are in the snapshot. Each thread here sees its own deterministic clock: the wall clock starts at
   SOURCE_DATE_EPOCH and the monotonic clock at 1 s, each advancing 1 microsecond per reading. Other clocks are real.
   4. File times and frozen directories: see "File times" and "Frozen guest directories" below.
   5. File identities (device and inode numbers, directory sizes, birth times) and the directory order the guest sees
   (raw getdents64): see "File identities" and "Directory order seen by the guest" below.
   6. Processor count: the snapshot differed in 2 bytes between a 6-CPU and a 4-CPU machine (the host's worker
   thread count reaches the guest), so this process sees 4 CPUs on any machine: sched_getaffinity and sysconf. */
#define _GNU_SOURCE
#define _LARGEFILE64_SOURCE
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
#include <stdio.h>
#include <unistd.h>
#include <time.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <ftw.h>
#include <sched.h>

/* One stream per thread, each from the same constant, so a thread's draws do not depend on how other threads
   interleave (the host's worker threads draw too). */
static __thread uint64_t state = 0x6461747565736864ULL;

static uint64_t next(void) {
    uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static void fill(void *buf, size_t n) {
    unsigned char *p = buf;
    while (n) { uint64_t v = next(); size_t k = n < 8 ? n : 8; memcpy(p, &v, k); p += k; n -= k; }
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

static __thread unsigned long long ticks = 0;
static long long epoch(void) {
    static long long e = -1;
    if (e < 0) { const char *v = getenv("SOURCE_DATE_EPOCH"); e = v ? atoll(v) : 0; }
    return e;
}
static int fixed_clock(clockid_t id, struct timespec *ts) {
    long long base;
    switch (id) {
    case CLOCK_REALTIME: case CLOCK_REALTIME_COARSE: base = epoch() * 1000000LL; break;
    case CLOCK_MONOTONIC: case CLOCK_MONOTONIC_COARSE: case CLOCK_MONOTONIC_RAW: case CLOCK_BOOTTIME:
        base = 1000000LL; break;
    default: return 0;
    }
    long long us = base + (long long)(++ticks);
    ts->tv_sec = us / 1000000LL; ts->tv_nsec = (us % 1000000LL) * 1000L;
    return 1;
}
int clock_gettime(clockid_t id, struct timespec *ts) {
    if (ts && fixed_clock(id, ts)) return 0;
    static int (*real)(clockid_t, struct timespec *) = 0;
    if (!real) real = (int (*)(clockid_t, struct timespec *))dlsym(RTLD_NEXT, "clock_gettime");
    return real(id, ts);
}
int gettimeofday(struct timeval *tv, void *tz) {
    (void)tz; struct timespec ts; fixed_clock(CLOCK_REALTIME, &ts);
    if (tv) { tv->tv_sec = ts.tv_sec; tv->tv_usec = ts.tv_nsec / 1000; }
    return 0;
}
time_t time(time_t *t) { struct timespec ts; fixed_clock(CLOCK_REALTIME, &ts); if (t) *t = ts.tv_sec; return ts.tv_sec; }

/* File times: every stat answer in this process carries SOURCE_DATE_EPOCH as its access, modification and change
   time, so the times of the directories componentize-py creates at build time (the standard library it unpacks, the
   bindings) are not recorded in the snapshot. */
#define FIX(st) do { (st)->st_atim.tv_sec = (st)->st_mtim.tv_sec = (st)->st_ctim.tv_sec = epoch(); \
    (st)->st_atim.tv_nsec = (st)->st_mtim.tv_nsec = (st)->st_ctim.tv_nsec = 0; } while (0)
typedef int (*path_stat_fn)(const char *, struct stat *);
typedef int (*fd_stat_fn)(int, struct stat *);
typedef int (*at_stat_fn)(int, const char *, struct stat *, int);
typedef int (*path_stat64_fn)(const char *, struct stat64 *);
typedef int (*fd_stat64_fn)(int, struct stat64 *);
typedef int (*at_stat64_fn)(int, const char *, struct stat64 *, int);
typedef int (*statx_fn)(int, const char *, int, unsigned int, struct statx *);
static void *next_sym(const char *name) { return dlsym(RTLD_NEXT, name); }
int stat(const char *p, struct stat *st) { static path_stat_fn f; if (!f) f = (path_stat_fn)next_sym("stat"); int r = f(p, st); if (!r) FIX(st); return r; }
int lstat(const char *p, struct stat *st) { static path_stat_fn f; if (!f) f = (path_stat_fn)next_sym("lstat"); int r = f(p, st); if (!r) FIX(st); return r; }
int fstat(int fd, struct stat *st) { static fd_stat_fn f; if (!f) f = (fd_stat_fn)next_sym("fstat"); int r = f(fd, st); if (!r) FIX(st); return r; }
int fstatat(int d, const char *p, struct stat *st, int fl) { static at_stat_fn f; if (!f) f = (at_stat_fn)next_sym("fstatat"); int r = f(d, p, st, fl); if (!r) FIX(st); return r; }
int stat64(const char *p, struct stat64 *st) { static path_stat64_fn f; if (!f) f = (path_stat64_fn)next_sym("stat64"); int r = f(p, st); if (!r) FIX(st); return r; }
int lstat64(const char *p, struct stat64 *st) { static path_stat64_fn f; if (!f) f = (path_stat64_fn)next_sym("lstat64"); int r = f(p, st); if (!r) FIX(st); return r; }
int fstat64(int fd, struct stat64 *st) { static fd_stat64_fn f; if (!f) f = (fd_stat64_fn)next_sym("fstat64"); int r = f(fd, st); if (!r) FIX(st); return r; }
int fstatat64(int d, const char *p, struct stat64 *st, int fl) { static at_stat64_fn f; if (!f) f = (at_stat64_fn)next_sym("fstatat64"); int r = f(d, p, st, fl); if (!r) FIX(st); return r; }
int statx(int d, const char *p, int fl, unsigned int m, struct statx *sx) {
    static statx_fn f; if (!f) f = (statx_fn)next_sym("statx");
    int r = f(d, p, fl, m, sx);
    if (!r) { sx->stx_atime.tv_sec = sx->stx_mtime.tv_sec = sx->stx_ctime.tv_sec = sx->stx_btime.tv_sec = epoch();
              sx->stx_atime.tv_nsec = sx->stx_mtime.tv_nsec = sx->stx_ctime.tv_nsec = sx->stx_btime.tv_nsec = 0; }
    return r;
}

/* Frozen guest directories: when this process opens a directory under $REPRO_FREEZE_UNDER with O_DIRECTORY (how the
   runtime opens a directory it hands to the guest), the whole tree gets SOURCE_DATE_EPOCH as its times and loses its
   write bits, once. Run unprivileged, the guest can then neither write bytecode nor change a directory's time, and
   every time it reads is the fixed one. */
static int freeze_one(const char *p, const struct stat *sb, int type, struct FTW *ftw) {
    (void)ftw;
    struct timespec t[2] = {{epoch(), 0}, {epoch(), 0}};
    if (type == FTW_D || type == FTW_DP) chmod(p, 0555); else if (S_ISREG(sb->st_mode)) chmod(p, 0444);
    utimensat(AT_FDCWD, p, t, AT_SYMLINK_NOFOLLOW);
    return 0;
}
/* The directories are collected as they are opened and frozen together when the last one is opened: the world
   directory, which holds the generated `wit_world` module (componentize-py 0.25.1 src/lib.rs: it opens the standard
   library, the helpers, the python path and then the world directory, and rewrites the helpers in between). */
static char pending[64][512]; static int npending = 0, done_freezing = 0;
static pthread_mutex_t flock_ = PTHREAD_MUTEX_INITIALIZER;
static void maybe_freeze(int fd, int flags) {
    const char *under = getenv("REPRO_FREEZE_UNDER");
    if (fd < 0 || !under || !(flags & O_DIRECTORY) || done_freezing) return;
    char link[64], path[512]; snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
    ssize_t n = readlink(link, path, sizeof path - 1); if (n <= 0) return; path[n] = 0;
    size_t ul = strlen(under);
    if (strncmp(path, under, ul) != 0 || path[ul] != '/' || strchr(path + ul + 1, '/')) return; /* a top-level temp dir */
    pthread_mutex_lock(&flock_);
    int known = 0;
    for (int i = 0; i < npending; i++) if (strcmp(pending[i], path) == 0) known = 1;
    if (!known && npending < 64) strcpy(pending[npending++], path);
    char world[600]; snprintf(world, sizeof world, "%s/wit_world", path);
    struct stat st;
    if (!done_freezing && stat(world, &st) == 0 && S_ISDIR(st.st_mode)) {
        done_freezing = 1;
        for (int i = 0; i < npending; i++) nftw(pending[i], freeze_one, 32, FTW_PHYS | FTW_DEPTH);
    }
    pthread_mutex_unlock(&flock_);
}
typedef int (*open_fn)(const char *, int, ...);
typedef int (*openat_fn)(int, const char *, int, ...);
int open(const char *p, int flags, ...) {
    va_list ap; va_start(ap, flags); mode_t m = (flags & (O_CREAT | O_TMPFILE)) ? va_arg(ap, mode_t) : 0; va_end(ap);
    static open_fn f; if (!f) f = (open_fn)next_sym("open");
    int fd = f(p, flags, m); maybe_freeze(fd, flags); return fd;
}
int open64(const char *p, int flags, ...) {
    va_list ap; va_start(ap, flags); mode_t m = (flags & (O_CREAT | O_TMPFILE)) ? va_arg(ap, mode_t) : 0; va_end(ap);
    static open_fn f; if (!f) f = (open_fn)next_sym("open64");
    int fd = f(p, flags, m); maybe_freeze(fd, flags); return fd;
}
int openat(int d, const char *p, int flags, ...) {
    va_list ap; va_start(ap, flags); mode_t m = (flags & (O_CREAT | O_TMPFILE)) ? va_arg(ap, mode_t) : 0; va_end(ap);
    static openat_fn f; if (!f) f = (openat_fn)next_sym("openat");
    int fd = f(d, p, flags, m); maybe_freeze(fd, flags); return fd;
}
int openat64(int d, const char *p, int flags, ...) {
    va_list ap; va_start(ap, flags); mode_t m = (flags & (O_CREAT | O_TMPFILE)) ? va_arg(ap, mode_t) : 0; va_end(ap);
    static openat_fn f; if (!f) f = (openat_fn)next_sym("openat64");
    int fd = f(d, p, flags, m); maybe_freeze(fd, flags); return fd;
}

/* 5. File identities. The guest's st_dev and st_ino come from wasmtime's metadata-hash (a hash of the host's device
   and inode numbers), and they end up in the snapshot (wasi-libc's directory buffers, Python ints, dicts keyed on them);
   directory sizes too. wasmtime reads them through rustix's raw syscalls, which no preloaded function sees. So the
   stat-family syscalls are trapped with a seccomp filter (SIGSYS) and answered here: the real syscall is made from one
   instruction the filter lets through, then the device becomes 42, the inode a hash of the path (the name of a temporary
   directory under $REPRO_FREEZE_UNDER replaced by its rank among the directories componentize-py opened), the times
   SOURCE_DATE_EPOCH, and a directory's size 0. Only x86_64 (componentize-py's wheel is x86_64). */
#if defined(__x86_64__)
#include <signal.h>
#include <ucontext.h>
#include <sys/prctl.h>
#include <sys/mman.h>
#include <linux/seccomp.h>
#include <linux/filter.h>
#include <linux/audit.h>

/* The one syscall instruction the filter lets through; repro_sc_after is the address after it (the filter sees that). */
extern char repro_sc_after[];
__asm__(".text\n.globl repro_raw_syscall\n.type repro_raw_syscall,@function\nrepro_raw_syscall:\n"
        "  movq %rdi, %rax\n  movq %rsi, %rdi\n  movq %rdx, %rsi\n  movq %rcx, %rdx\n  movq %r8, %r10\n  movq %r9, %r8\n"
        "  movq 8(%rsp), %r9\n  syscall\n.globl repro_sc_after\nrepro_sc_after:\n  ret\n");
long repro_raw_syscall(long nr, long a, long b, long c, long d, long e, long f);

static size_t slen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static long fd_path(long fd, char *out, size_t cap) {
    char link[40] = "/proc/self/fd/"; char num[24]; int k = 0; unsigned long v = (unsigned long)fd;
    do { num[k++] = (char)('0' + v % 10); v /= 10; } while (v);
    size_t p = slen(link); while (k) link[p++] = num[--k]; link[p] = 0;
    long n = repro_raw_syscall(SYS_readlink, (long)link, (long)out, (long)cap - 1, 0, 0, 0);
    if (n < 0) return n;
    out[n] = 0; return n;
}
static char freeze_under[256]; static size_t freeze_under_len = 0;
/* The identity of a path: FNV-1a 64 over it, with a temporary directory's random name replaced by its rank. */
static uint64_t path_id(const char *p) {
    uint64_t h = 0xcbf29ce484222325ULL;
#define MIX(c) (h = (h ^ (unsigned char)(c)) * 0x100000001b3ULL)
    if (freeze_under_len && strncmp(p, freeze_under, freeze_under_len) == 0 && p[freeze_under_len] == '/') {
        const char *name = p + freeze_under_len + 1, *end = name; while (*end && *end != '/') end++;
        int rank = -1;
        for (int i = 0; i < npending; i++) {
            const char *q = pending[i] + freeze_under_len + 1;
            if ((size_t)(end - name) == slen(q) && strncmp(q, name, (size_t)(end - name)) == 0) rank = i;
        }
        for (size_t i = 0; i < freeze_under_len; i++) MIX(freeze_under[i]);
        MIX('/'); MIX('#'); MIX(rank + 2); p = end;
    }
    for (; *p; p++) MIX(*p);
#undef MIX
    return h ? h : 1;
}
/* The path a stat-family call named: dirfd + relative path, or the fd itself (AT_EMPTY_PATH, fstat). */
static int call_path(long dirfd, const char *rel, int empty, char *out, size_t cap) {
    if (!empty && rel && rel[0] == '/') { size_t n = slen(rel); if (n >= cap) return -1; memcpy(out, rel, n + 1); return 0; }
    long n;
    if (dirfd == AT_FDCWD) {
        n = repro_raw_syscall(SYS_readlink, (long)"/proc/self/cwd", (long)out, (long)cap - 1, 0, 0, 0);
        if (n < 0) return -1;
        out[n] = 0;
    }
    else if ((n = fd_path(dirfd, out, cap)) < 0) return -1;
    if (out[0] != '/') return -1;                           /* a pipe or socket: left as it is */
    if (empty || !rel || !rel[0]) return 0;
    size_t r = slen(rel); if ((size_t)n + 1 + r >= cap) return -1;
    out[n] = '/'; memcpy(out + n + 1, rel, r + 1); return 0;
}
static void fix_stat(struct stat *st, const char *path) {
    st->st_dev = 42; st->st_ino = path_id(path); FIX(st);
    if (S_ISDIR(st->st_mode)) { st->st_size = 0; st->st_blocks = 0; }
    st->st_blksize = 4096;
}
static void fix_statx(struct statx *sx, const char *path) {
    sx->stx_dev_major = 0; sx->stx_dev_minor = 42; sx->stx_ino = path_id(path);
    sx->stx_atime.tv_sec = sx->stx_mtime.tv_sec = sx->stx_ctime.tv_sec = sx->stx_btime.tv_sec = epoch();
    sx->stx_atime.tv_nsec = sx->stx_mtime.tv_nsec = sx->stx_ctime.tv_nsec = sx->stx_btime.tv_nsec = 0;
    if (S_ISDIR(sx->stx_mode)) { sx->stx_size = 0; sx->stx_blocks = 0; }
    sx->stx_blksize = 4096;
    sx->stx_mask |= STATX_ATIME | STATX_MTIME | STATX_CTIME | STATX_BTIME;   /* a filesystem without birth times too */
#ifdef STATX_MNT_ID
    sx->stx_mnt_id = 0;
#endif
}
/* Directory order seen by the guest: wasmtime lists directories with rustix's raw getdents64, in the filesystem's own
   order (a hash order that differs between filesystems), and the guest's import caches keep that order. getdents64 is
   trapped too: the first call on a directory fd at position 0 reads the whole directory, sorts the entries by name,
   gives each the inode of its path, and the calls serve them in that order. Memory comes from mmap (signal-safe). */
struct dircache { int fd; int used; char *buf; size_t len, pos, cap; };
static struct dircache dcache[64];
static volatile int dcache_lock = 0;
static void *raw_mmap(size_t n) {
    long p = repro_raw_syscall(SYS_mmap, 0, (long)n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p < 0 && p > -4096 ? 0 : (void *)p;
}
static void raw_munmap(void *p, size_t n) { if (p) repro_raw_syscall(SYS_munmap, (long)p, (long)n, 0, 0, 0, 0); }
struct ldirent { uint64_t ino; int64_t off; unsigned short reclen; unsigned char type; char name[]; };
static long sorted_getdents(long fd, char *out, long count) {
    while (__sync_lock_test_and_set(&dcache_lock, 1)) { }
    long ret;
    struct dircache *c = 0;
    for (int i = 0; i < 64; i++) if (dcache[i].used && dcache[i].fd == fd) c = &dcache[i];
    long pos = repro_raw_syscall(SYS_lseek, fd, 0, SEEK_CUR, 0, 0, 0);
    if (!c || pos == 0) {                                   /* a fresh listing: read it all, sorted */
        if (!c) { for (int i = 0; i < 64 && !c; i++) if (!dcache[i].used) c = &dcache[i];
                  if (!c) { c = &dcache[fd % 64]; } }
        raw_munmap(c->buf, c->cap); memset(c, 0, sizeof *c);
        size_t cap = 1 << 16, len = 0; char *raw = raw_mmap(cap);
        for (;;) {
            if (!raw) { ret = -12; goto out; }
            if (cap - len < 32768) {
                char *bigger = raw_mmap(cap * 2); if (!bigger) { raw_munmap(raw, cap); ret = -12; goto out; }
                memcpy(bigger, raw, len); raw_munmap(raw, cap); raw = bigger; cap *= 2;
            }
            long n = repro_raw_syscall(SYS_getdents64, fd, (long)(raw + len), (long)(cap - len), 0, 0, 0);
            if (n < 0) { raw_munmap(raw, cap); ret = n; goto out; }
            if (n == 0) break;
            len += (size_t)n;
        }
        size_t count_e = 0; for (size_t o = 0; o < len; o += ((struct ldirent *)(raw + o))->reclen) count_e++;
        size_t icap = (count_e + 1) * sizeof(size_t); size_t *ix = raw_mmap(icap);
        char *sorted = raw_mmap(len ? len : 1);
        if (!ix || !sorted) { raw_munmap(raw, cap); raw_munmap(ix, icap); raw_munmap(sorted, len ? len : 1); ret = -12; goto out; }
        size_t k = 0; for (size_t o = 0; o < len; o += ((struct ldirent *)(raw + o))->reclen) ix[k++] = o;
        for (size_t gap = count_e / 2; gap > 0; gap /= 2)          /* shell sort by name */
            for (size_t i = gap; i < count_e; i++)
                for (size_t j = i; j >= gap && strcmp(((struct ldirent *)(raw + ix[j - gap]))->name,
                                                      ((struct ldirent *)(raw + ix[j]))->name) > 0; j -= gap) {
                    size_t t = ix[j]; ix[j] = ix[j - gap]; ix[j - gap] = t;
                }
        char dir[4096]; long dl = fd_path(fd, dir, sizeof dir);
        size_t w = 0;
        for (size_t i = 0; i < count_e; i++) {
            struct ldirent *e = (struct ldirent *)(raw + ix[i]); memcpy(sorted + w, e, e->reclen);
            struct ldirent *d = (struct ldirent *)(sorted + w);
            size_t nl = slen(e->name);
            if (dl > 0 && dir[0] == '/' && (size_t)dl + 1 + nl < sizeof dir) {
                dir[dl] = '/'; memcpy(dir + dl + 1, e->name, nl + 1); d->ino = path_id(dir); dir[dl] = 0;
            }
            d->off = (int64_t)(i + 1);
            w += e->reclen;
        }
        raw_munmap(raw, cap); raw_munmap(ix, icap);
        c->fd = (int)fd; c->used = 1; c->buf = sorted; c->len = len; c->cap = len ? len : 1; c->pos = 0;
    }
    size_t w = 0;
    while (c->pos < c->len) {
        unsigned short rl = ((struct ldirent *)(c->buf + c->pos))->reclen;
        if (w + rl > (size_t)count) break;
        memcpy(out + w, c->buf + c->pos, rl); w += rl; c->pos += rl;
    }
    ret = (w == 0 && c->pos < c->len) ? -22 : (long)w;     /* EINVAL: the buffer holds no entry */
out:
    __sync_lock_release(&dcache_lock);
    return ret;
}
static void on_sigsys(int sig, siginfo_t *si, void *ctx) {
    (void)sig;
    greg_t *g = ((ucontext_t *)ctx)->uc_mcontext.gregs;
    long nr = si->si_syscall, a = g[REG_RDI], b = g[REG_RSI], c = g[REG_RDX], d = g[REG_R10], e = g[REG_R8];
    if (nr == SYS_getdents64) { g[REG_RAX] = sorted_getdents(a, (char *)b, c); return; }
    long r = repro_raw_syscall(nr, a, b, c, d, e, g[REG_R9]);
    g[REG_RAX] = r;
    if (r != 0) return;
    char path[4096]; int ok = -1;
    switch (nr) {
    case SYS_stat: case SYS_lstat: ok = call_path(AT_FDCWD, (const char *)a, 0, path, sizeof path);
        if (!ok) fix_stat((struct stat *)b, path);
        break;
    case SYS_fstat: ok = call_path(a, 0, 1, path, sizeof path);
        if (!ok) fix_stat((struct stat *)b, path);
        break;
    case SYS_newfstatat: ok = call_path(a, (const char *)b, (d & AT_EMPTY_PATH) && !((const char *)b)[0], path, sizeof path);
        if (!ok) fix_stat((struct stat *)c, path);
        break;
    case SYS_statx: ok = call_path(a, (const char *)b, (c & AT_EMPTY_PATH) && !((const char *)b)[0], path, sizeof path);
        if (!ok) fix_statx((struct statx *)e, path);
        break;
    }
}
__attribute__((constructor)) static void trap_stat_syscalls(void) {
    const char *u = getenv("REPRO_FREEZE_UNDER");
    if (u && slen(u) < sizeof freeze_under) { freeze_under_len = slen(u); memcpy(freeze_under, u, freeze_under_len + 1); }
    struct sigaction sa; memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_sigsys; sa.sa_flags = SA_SIGINFO | SA_RESTART; sigemptyset(&sa.sa_mask);
    uint64_t ip = (uint64_t)(uintptr_t)repro_sc_after;
    struct sock_filter f[] = {
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, arch)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AUDIT_ARCH_X86_64, 1, 0),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_getdents64, 6, 0),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_stat, 5, 0),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_lstat, 4, 0),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_fstat, 3, 0),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_newfstatat, 2, 0),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_statx, 1, 0),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, instruction_pointer)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (uint32_t)ip, 0, 3),
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, instruction_pointer) + 4),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (uint32_t)(ip >> 32), 0, 1),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_TRAP),
    };
    struct sock_fprog prog = { (unsigned short)(sizeof f / sizeof f[0]), f };
    if (sigaction(SIGSYS, &sa, 0) || prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) ||
        repro_raw_syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, 0, (long)&prog, 0, 0, 0)) {
        fprintf(stderr, "reproducible: cannot trap the stat syscalls\n"); abort();
    }
}
#endif

/* Processor count: always 4 (CPUs 0-3), whatever the machine has. */
int sched_getaffinity(pid_t pid, size_t size, cpu_set_t *mask) {
    (void)pid; if (size < sizeof(unsigned long)) return -1;
    memset(mask, 0, size); for (int i = 0; i < 4; i++) CPU_SET_S(i, size, mask);
    return 0;
}
long sysconf(int name) {
    if (name == _SC_NPROCESSORS_ONLN || name == _SC_NPROCESSORS_CONF) return 4;
    static long (*real)(int) = 0;
    if (!real) real = (long (*)(int))dlsym(RTLD_NEXT, "sysconf");
    return real(name);
}
