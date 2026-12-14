// Admit the observed quota lookup for both installation proxies, and the
// observed UserManager lookup only for the audited InstallCoordination proxy.
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct { unsigned int val[8]; } vp_audit_token_t;
#define VP_HOMEVIEW_INSTALL_MARKER "/usr/lib/vphone-homeview-install-lookups"
#define VP_HOMEVIEW_INSTALL_SERVICE "com.apple.atvcached"
#define VP_HOMEVIEW_USERMANAGER_SERVICE "com.apple.mobile.usermanagerd.xpc"
#define VP_HOMEVIEW_MOBILE_PROXY "/usr/libexec/mobile_installation_proxy"
#define VP_HOMEVIEW_IX_PROXY "/System/Library/PrivateFrameworks/InstallCoordination.framework/Support/installcoordination_proxy"

extern int proc_pidpath(int pid, void *buffer, uint32_t buffersize);
extern int csops_audittoken(pid_t pid, unsigned int operations, void *buffer,
                           size_t size, vp_audit_token_t *token);

static int vpHomeViewInstallLookupPolicy(vp_audit_token_t token, const char *operation,
                                        unsigned int filter, const void *name) {
    // launchd's lookup call sites use these name-filter forms. Reject every
    // other operation before treating its first variadic argument as a string.
    if (!operation || (filter != 2 && filter != 3 && filter != 12) || !name ||
        strcmp(operation, "mach-lookup"))
        return 0;
    int quotaLookup = strcmp(name, VP_HOMEVIEW_INSTALL_SERVICE) == 0;
    if (!quotaLookup && strcmp(name, VP_HOMEVIEW_USERMANAGER_SERVICE))
        return 0;
    struct stat marker;
    if (lstat(VP_HOMEVIEW_INSTALL_MARKER, &marker) || !S_ISREG(marker.st_mode) ||
        marker.st_uid != 0 || (marker.st_mode & 022))
        return 0;

    pid_t pid = (pid_t)token.val[5];
    char path[PATH_MAX] = {0};
    if (pid <= 0 || proc_pidpath(pid, path, sizeof(path)) <= 0 ||
        !memchr(path, 0, sizeof(path)))
        return 0;
    const char *expectedIdentity;
    if (!strcmp(path, VP_HOMEVIEW_MOBILE_PROXY) && quotaLookup)
        expectedIdentity = "com.apple.mobile_installation_proxy";
    else if (!strcmp(path, VP_HOMEVIEW_IX_PROXY))
        expectedIdentity = "com.apple.installcoordination_proxy";
    else
        return 0;

    // CS_OPS_IDENTITY returns an eight-byte header followed by the identity.
    // The audited call lets the kernel reject stale tokens/PID reuse.
    unsigned char identity[256] = {0};
    if (csops_audittoken(pid, 11, identity, sizeof(identity), &token) ||
        !memchr(identity + 8, 0, sizeof(identity) - 8))
        return 0;
    return strcmp((const char *)identity + 8, expectedIdentity) == 0;
}

#ifdef VP_HOMEVIEW_INSTALL_LOOKUP_TESTING
#define VP_SANDBOX_SYMBOL "_vpTestSandboxCheck"
#else
#define VP_SANDBOX_SYMBOL "_sandbox_check_by_audit_token"
extern int sandbox_check_by_audit_token(vp_audit_token_t token, const char *operation,
                                        unsigned int filter, ...);
#endif

__attribute__((used, noinline)) static int vpHomeViewInstallLookupAllowed(
    const vp_audit_token_t *token, const char *operation, unsigned int filter, const void *name) {
    int saved = errno;
    int allowed = getpid() == 1 && vpHomeViewInstallLookupPolicy(*token, operation, filter, name);
#ifndef VP_HOMEVIEW_INSTALL_LOOKUP_TESTING
    if (allowed) {
        int fd = open("/var/mobile/Library/Caches/vphone-homeview-install-lookups.log",
                      O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
        if (fd >= 0) {
            dprintf(fd, "allow pid=%u mach-lookup %s\n", token->val[5], (const char *)name);
            close(fd);
        }
    }
#endif
    errno = saved;
    return allowed;
}

// Apple's arm64 ABI passes the 32-byte token indirectly in x0, the remaining
// fixed arguments in x1/x2, and all variadic arguments on the stack. Preserve
// the original stack for rejected calls, including calls without arguments.
__attribute__((naked)) static int vpHomeViewSandboxCheck(vp_audit_token_t token,
                                                       const char *operation, unsigned int filter, ...) {
    __asm__("stp x29, x30, [sp, #-48]!\n"
            "mov x29, sp\n"
            "stp x0, x1, [sp, #16]\n"
            "str x2, [sp, #32]\n"
            "ldr x3, [sp, #48]\n"
            "bl _vpHomeViewInstallLookupAllowed\n"
            "cmp w0, #0\n"
            "ldp x0, x1, [sp, #16]\n"
            "ldr x2, [sp, #32]\n"
            "ldp x29, x30, [sp], #48\n"
            "b.eq 1f\n"
            "mov w0, #0\n"
            "ret\n"
            "1: b " VP_SANDBOX_SYMBOL "\n");
}

#ifndef VP_HOMEVIEW_INSTALL_LOOKUP_TESTING
__attribute__((used, section("__DATA,__interpose"))) static const struct {
    const void *replacement;
    const void *original;
} vpInterpose = { (const void *)&vpHomeViewSandboxCheck, (const void *)&sandbox_check_by_audit_token };
#endif
