/*
 * hakuX HLE GPU — guest RAM in GPU-importable memory (G0.3 strategy (a)).
 * One file per platform, chosen by the build:
 *   uma_ahb.c     Android: an AHardwareBuffer's memory
 *   uma_dmabuf.c  Linux: a dma-buf heap's
 * and the checks both make of it (uma_check.c).
 */
#ifndef HW_XBOX_HLE_UMA_UMA_H
#define HW_XBOX_HLE_UMA_UMA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The native core: guest RAM in memory the GPU can import (the one
 * vk/ram_import.h imports), as a file descriptor of it, which the VM maps at
 * every address it needs instead of a memfd's. -1 if the platform has none,
 * or the checks fail (the caller falls back to a memfd: no zero-copy then).
 * A second call with the same size (a relaunch) gives the same memory,
 * cleared. */
int hle_uma_ram_fd(size_t size);

/* uma_check.c, for the platform files. */

/* Whether fd maps the memory at ptr (size bytes): each sees the other's writes. */
bool hle_uma_same_memory(int fd, uint8_t *ptr, size_t size);
/* Whether the VM's write tracking works on mappings of fd: two maps of a
 * page alias, a write to a read-only one faults, and it writes again once
 * unprotected. */
bool hle_uma_tracking_works(int fd);
/* CPU write (or read) rate of the n bytes at p, in GB/s. */
double hle_uma_rate_gbs(uint8_t *p, size_t n, bool write);
/* The CPU's rates through a mapping of fd and of a memfd, logged, fd's named
 * what (a cached and an uncached buffer differ by an order of magnitude).
 * *read_gbs, *memfd_read_gbs: the reads', 0 when not measured. */
void hle_uma_rate_log(int fd, const char *what, double *read_gbs, double *memfd_read_gbs);
/* The memory behind fd cleared, as a new memfd's is; false: it doesn't map. */
bool hle_uma_clear(int fd, size_t size);

#endif
