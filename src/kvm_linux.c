#define _POSIX_C_SOURCE 200809L
#include "kvm_linux.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static int send_report(void *ctx, enum kvm_device dev, const uint8_t *p, size_t len)
{
    kvm_linux *io = ctx;
    if (dev != KVM_KEYBOARD && dev != KVM_MOUSE) return -EINVAL;
    struct pollfd f = {.fd=io->fd[dev], .events=POLLOUT};
    int64_t end = now_ms() + io->timeout_ms;
    for (;;) {
        int64_t remain = end - now_ms();
        if (remain <= 0) return -ETIMEDOUT;
        int n = poll(&f, 1, (int)remain);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return -errno;
        if (!n) return -ETIMEDOUT;
        if (f.revents & (POLLERR | POLLHUP | POLLNVAL)) return -ENODEV;
        ssize_t written = write(f.fd, p, len);
        if (written < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (written < 0) return -errno;
        return (size_t)written == len ? 0 : -EIO;
    }
}

void kvm_linux_close(kvm_linux *io)
{
    if (!io) return;
    for (int i=0; i<2; i++) {
        if (io->fd[i] >= 0) close(io->fd[i]);
        io->fd[i] = -1;
    }
    io->hid = (kvm_hid){0};
}

int kvm_linux_open(kvm_linux *io, const char *kbd, const char *mouse, int timeout_ms)
{
    const char *paths[] = {kbd, mouse};
    if (!io || !kbd || !mouse || timeout_ms <= 0) return -EINVAL;
    *io = (kvm_linux){.fd={-1,-1}, .timeout_ms=timeout_ms};
    for (int i=0; i<2; i++) {
        io->fd[i] = open(paths[i], O_WRONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
        struct stat st;
        int err = 0;
        if (io->fd[i] < 0 || fstat(io->fd[i], &st) < 0) err = errno;
        else if (!S_ISCHR(st.st_mode)) err = ENODEV;
        else if (flock(io->fd[i], LOCK_EX | LOCK_NB) < 0) err = errno;
        if (err) {
            kvm_linux_close(io);
            return -err;
        }
    }
    io->hid = (kvm_hid){send_report, io};
    return 0;
}
