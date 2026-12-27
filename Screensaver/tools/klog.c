// SPDX-License-Identifier: GPL-3.0-or-later
// Only reads: is SceShellUI running, and what did the console log about the last crash?
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/user.h>
int main(void) {
    int mib[] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t n = 0;
    if (!sysctl(mib, 4, NULL, &n, NULL, 0) && n) {
        n += 65536;
        char *d = malloc(n);
        if (d && !sysctl(mib, 4, d, &n, NULL, 0))
            for (size_t i = 0; i + sizeof(struct kinfo_proc) <= n;) {
                struct kinfo_proc *p = (void *)(d + i);
                if (p->ki_structsize <= 0) break;
                if (strstr(p->ki_comm, "ShellUI") || strstr(p->ki_comm, "eboot")) printf("process %d %s\n", p->ki_pid, p->ki_comm);
                i += (size_t)p->ki_structsize;
            }
        free(d);
    }
    n = 0;
    int rc = sysctlbyname("kern.msgbuf", NULL, &n, NULL, 0);
    printf("kern.msgbuf: rc %d errno %d size %zu\n", rc, rc ? errno : 0, n);
    if (!rc && n) {
        char *d = malloc(n + 1);
        if (d && !sysctlbyname("kern.msgbuf", d, &n, NULL, 0)) { fwrite(d, 1, n, stdout); printf("\nEND msgbuf\n"); }
        free(d);
    }
    int f = open("/dev/klog", O_RDONLY | O_NONBLOCK);
    printf("/dev/klog: %d errno %d\n", f, f < 0 ? errno : 0);
    if (f >= 0) {
        static char b[4096];
        for (int i = 0; i < 400; i++) { ssize_t r = read(f, b, sizeof b); if (r <= 0) break; fwrite(b, 1, (size_t)r, stdout); }
        close(f);
    }
    printf("\nEND klog\n");
    return 0;
}
