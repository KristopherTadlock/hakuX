/*
 * hakuX HLE GPU — guest RAM in GPU-importable memory (uma.h) on Linux: a
 * dma-buf of the system heap's (/dev/dma_heap/system: ordinary pages,
 * cached). HAKUX_DMA_HEAP: another heap.
 */
#include "hw/xbox/hle/base.h"
#include "hw/xbox/hle/hle.h"
#include "hw/xbox/hle/uma/uma.h"
#include "hw/xbox/hle/uma/uma_dmabuf.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/dma-heap.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define UMA_LOG(...) hle_log("hakuX-hle", __VA_ARGS__)

static int g_uma_fd = -1;
static size_t g_uma_size;

int hle_uma_dmabuf(void)
{
    return g_uma_fd;
}

/* The checks: fd's memory is what a mapping of it shows, tracked by the VM,
 * and cached (an uncached heap reads at a tenth of the speed, at each of the
 * guest's loads). */
static bool usable(int fd, size_t size)
{
    uint8_t *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) {
        return false;
    }
    const bool same = hle_uma_same_memory(fd, p, size);
    munmap(p, size);
    if (!same || !hle_uma_tracking_works(fd)) {
        return false;
    }
    double rd, mrd;
    hle_uma_rate_log(fd, "dma-buf", &rd, &mrd);
    return rd * 3 >= mrd;
}

int hle_uma_ram_fd(size_t size)
{
    if (g_uma_fd >= 0) {
        /* a relaunch: the same buffer, cleared as a new memfd would be */
        return g_uma_size == size && hle_uma_clear(g_uma_fd, size) ? dup(g_uma_fd) : -1;
    }
    const char *heap = getenv("HAKUX_DMA_HEAP");
    heap = heap && *heap ? heap : "/dev/dma_heap/system";
    const int h = open(heap, O_RDONLY | O_CLOEXEC);
    struct dma_heap_allocation_data a = { .len = size, .fd_flags = O_RDWR | O_CLOEXEC };
    const bool got = h >= 0 && ioctl(h, DMA_HEAP_IOCTL_ALLOC, &a) == 0;
    const int err = errno;
    if (h >= 0) {
        close(h);
    }
    if (!got) {
        UMA_LOG("uma: no RAM from %s (%s): memfd RAM, no zero-copy", heap, strerror(err));
        return -1;
    }
    const int fd = (int)a.fd;
    if (!usable(fd, size) || !hle_uma_clear(fd, size)) {
        UMA_LOG("uma: %s's memory doesn't serve as RAM: memfd RAM, no zero-copy", heap);
        close(fd);
        return -1;
    }
    g_uma_fd = fd;
    g_uma_size = size;
    UMA_LOG("uma: guest RAM is a dma-buf (%s, %zu MiB): mapped by the VM, imported by Vulkan", heap, size >> 20);
    return dup(fd);
}
