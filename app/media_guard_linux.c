// What the media process may still do on Linux: read the system's files but none of the user's (Landlock), and make no
// system calls that start programs or reach into other ones (seccomp). It may use the network, and talk to the sound
// server. Not closed: other servers of the user that listen on a socket, such as D-Bus, as Landlock doesn't know those yet.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/landlock.h>
#include <linux/sched.h>
#include <linux/seccomp.h>
#include <stddef.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "media_guard_linux.h"

enum {
    READ = LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_READ_DIR | LANDLOCK_ACCESS_FS_EXECUTE,
    WRITE = LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_REMOVE_DIR | LANDLOCK_ACCESS_FS_REMOVE_FILE | LANDLOCK_ACCESS_FS_MAKE_CHAR
        | LANDLOCK_ACCESS_FS_MAKE_DIR | LANDLOCK_ACCESS_FS_MAKE_REG | LANDLOCK_ACCESS_FS_MAKE_SOCK | LANDLOCK_ACCESS_FS_MAKE_FIFO
        | LANDLOCK_ACCESS_FS_MAKE_BLOCK | LANDLOCK_ACCESS_FS_MAKE_SYM
};

// The sound library loads its parts when a device is opened, and certificates and name servers are read for each connection.
static const struct { const char *path; __u64 may; } OPEN_PLACES[] = {
    { "/usr", READ }, { "/lib", READ }, { "/lib64", READ }, { "/etc", READ }, { "/run/systemd/resolve", READ },
    { "/sys/devices/system/cpu", READ }, { "/proc/self", READ }, { "/dev/urandom", LANDLOCK_ACCESS_FS_READ_FILE },
    { "/dev/snd", READ | LANDLOCK_ACCESS_FS_WRITE_FILE },
};

// Linux before 5.13 doesn't have this, and some systems switch it off. Then only the system calls are limited.
static void shut_files(void) {
    struct landlock_ruleset_attr all = { .handled_access_fs = READ | WRITE };
    int rules = (int)syscall(SYS_landlock_create_ruleset, &all, sizeof all, 0);
    if (rules < 0) return;
    for (size_t i = 0; i < sizeof OPEN_PLACES / sizeof *OPEN_PLACES; i++) {
        struct landlock_path_beneath_attr one = { .allowed_access = OPEN_PLACES[i].may, .parent_fd = open(OPEN_PLACES[i].path, O_PATH | O_CLOEXEC) };
        if (one.parent_fd < 0) continue;
        syscall(SYS_landlock_add_rule, rules, LANDLOCK_RULE_PATH_BENEATH, &one, 0);
        close(one.parent_fd);
    }
    syscall(SYS_landlock_restrict_self, rules, 0);
    close(rules);
}

#if defined(__x86_64__)
#define THIS_KIND AUDIT_ARCH_X86_64
#elif defined(__aarch64__)
#define THIS_KIND AUDIT_ARCH_AARCH64
#endif

#define LOAD(member) BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, member))
#define ANSWER(what) BPF_STMT(BPF_RET | BPF_K, what)
#define REFUSED ANSWER(SECCOMP_RET_ERRNO | EPERM)
#define REFUSE(name) BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_##name, 0, 1), REFUSED

static int shut_calls(void) {
    struct sock_filter rules[] = {
        LOAD(arch), BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, THIS_KIND, 1, 0), ANSWER(SECCOMP_RET_KILL_PROCESS),
        LOAD(nr), BPF_JUMP(BPF_JMP | BPF_JGE | BPF_K, 0x40000000, 0, 1), REFUSED,
#ifdef __x86_64__
        REFUSE(fork), REFUSE(vfork),
#endif
        REFUSE(execve), REFUSE(execveat), REFUSE(ptrace), REFUSE(process_vm_readv), REFUSE(process_vm_writev), REFUSE(pidfd_getfd),
        REFUSE(pidfd_open), REFUSE(pidfd_send_signal), REFUSE(kill), REFUSE(tkill), REFUSE(rt_sigqueueinfo), REFUSE(rt_tgsigqueueinfo),
        REFUSE(bpf), REFUSE(io_uring_setup), REFUSE(userfaultfd), REFUSE(perf_event_open), REFUSE(keyctl), REFUSE(add_key), REFUSE(request_key),
        REFUSE(mount), REFUSE(umount2), REFUSE(pivot_root), REFUSE(chroot), REFUSE(move_mount), REFUSE(open_tree), REFUSE(fsopen), REFUSE(unshare), REFUSE(setns),
        REFUSE(init_module), REFUSE(finit_module), REFUSE(kexec_load),
        // The C library then makes threads the older way, which can be told from new processes.
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_clone3, 0, 1), ANSWER(SECCOMP_RET_ERRNO | ENOSYS),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_clone, 0, 4), LOAD(args[0]), BPF_JUMP(BPF_JMP | BPF_JSET | BPF_K, CLONE_THREAD, 1, 0), REFUSED, ANSWER(SECCOMP_RET_ALLOW),
        // Signals only to itself.
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_tgkill, 0, 3), LOAD(args[0]), BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (__u32)getpid(), 1, 0), REFUSED,
        ANSWER(SECCOMP_RET_ALLOW),
    };
    struct sock_fprog program = { .len = sizeof rules / sizeof *rules, .filter = rules };
    return !syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, SECCOMP_FILTER_FLAG_TSYNC, &program);
}

int guard_shut(void) {
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) || prctl(PR_SET_DUMPABLE, 0, 0, 0, 0)) return 0;
    shut_files();
    return shut_calls();
}
