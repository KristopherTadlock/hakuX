/*
 * hakuX HLE GPU — the checks of guest RAM's GPU-importable memory every
 * platform makes (uma.h).
 */
#include "hw/xbox/hle/base.h"
#include "hw/xbox/hle/hle.h"
#include "hw/xbox/hle/uma/uma.h"

#include <setjmp.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/wait.h>

#define UMA_LOG(...) hle_log("hakuX-hle", __VA_ARGS__)

/* Whether fd maps the memory at ptr: a page mapped at an offset sees what
 * the CPU pointer wrote there, and the other way round. */
bool hle_uma_same_memory(int fd, uint8_t *ptr, size_t size)
{
    const long pg = sysconf(_SC_PAGESIZE);
    const size_t off = (size / 2) & ~(size_t)(pg - 1);
    uint8_t *m = mmap(NULL, (size_t)pg, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (off_t)off);
    if (m == MAP_FAILED) {
        return false;
    }
    ptr[off] = 0x5A;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    bool ok = m[0] == 0x5A;
    m[1] = 0xA5;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    ok = ok && ptr[off + 1] == 0xA5;
    ptr[off] = ptr[off + 1] = 0;
    munmap(m, (size_t)pg);
    return ok;
}

static sigjmp_buf g_probe_jb;

static void probe_fault(int sig, siginfo_t *si, void *uc)
{
    siglongjmp(g_probe_jb, 1);
}

/* The VM's write tracking on these mappings: two maps of one page alias,
 * a write to a read-only one faults, and it writes again once unprotected.
 * In a child process, so the app's fault handlers stay as they are. */
bool hle_uma_tracking_works(int fd)
{
    pid_t pid = fork();
    if (pid < 0) {
        return false;
    }
    if (pid == 0) {
        const long pg = sysconf(_SC_PAGESIZE);
        volatile uint8_t *a = mmap(NULL, (size_t)pg, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        volatile uint8_t *b = mmap(NULL, (size_t)pg, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (a == MAP_FAILED || b == MAP_FAILED) {
            _exit(2);
        }
        a[8] = 0x3C;
        if (b[8] != 0x3C) {
            _exit(3);
        }
        struct sigaction sa = { 0 };
        sa.sa_sigaction = probe_fault;
        sa.sa_flags = SA_SIGINFO;
        sigaction(SIGSEGV, &sa, NULL);
        sigaction(SIGBUS, &sa, NULL);
        if (mprotect((void *)a, (size_t)pg, PROT_READ) != 0) {
            _exit(4);
        }
        if (sigsetjmp(g_probe_jb, 1) == 0) {
            a[8] = 0x3D;                        /* must fault */
            _exit(5);
        }
        if (mprotect((void *)a, (size_t)pg, PROT_READ | PROT_WRITE) != 0) {
            _exit(6);
        }
        a[8] = 0;
        _exit(b[8] == 0 ? 0 : 7);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {
    }
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        UMA_LOG("uma: RAM fd write tracking check failed (%d)",
                WIFEXITED(st) ? WEXITSTATUS(st) : -WTERMSIG(st));
        return false;
    }
    return true;
}

double hle_uma_rate_gbs(uint8_t *p, size_t n, bool write)
{
    struct timespec t0, t1;
    volatile uint64_t sink = 0;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int r = 0; r < 4; r++) {
        if (write) {
            memset(p, r, n);
        } else {
            const uint64_t *q = (const uint64_t *)p;
            uint64_t s = 0;
            for (size_t i = 0; i < n / 8; i++) {
                s += q[i];
            }
            sink += s;
        }
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double s = (double)(t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
    (void)sink;
    return s > 0 ? 4.0 * (double)n / s / 1e9 : 0;
}

void hle_uma_rate_log(int fd, const char *what, double *read_gbs, double *memfd_read_gbs)
{
    *read_gbs = *memfd_read_gbs = 0;
    const size_t n = 16u << 20;
    uint8_t *a = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    int mfd = (int)syscall(__NR_memfd_create, "hakux-rate", 1u);
    uint8_t *b = mfd >= 0 && ftruncate(mfd, (off_t)n) == 0
                     ? mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_SHARED, mfd, 0) : MAP_FAILED;
    if (a != MAP_FAILED && b != MAP_FAILED) {
        const double aw = hle_uma_rate_gbs(a, n, true), ar = hle_uma_rate_gbs(a, n, false);
        const double bw = hle_uma_rate_gbs(b, n, true), br = hle_uma_rate_gbs(b, n, false);
        memset(a, 0, n);
        UMA_LOG("uma: CPU rates, %s write %.1f read %.1f GB/s, memfd write %.1f read %.1f GB/s",
                what, aw, ar, bw, br);
        *read_gbs = ar;
        *memfd_read_gbs = br;
    }
    if (a != MAP_FAILED) {
        munmap(a, n);
    }
    if (b != MAP_FAILED) {
        munmap(b, n);
    }
    if (mfd >= 0) {
        close(mfd);
    }
}

bool hle_uma_clear(int fd, size_t size)
{
    void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) {
        return false;
    }
    memset(p, 0, size);
    munmap(p, size);
    return true;
}
