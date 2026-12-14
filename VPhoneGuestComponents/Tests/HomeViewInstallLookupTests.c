#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int vpTestLstat(const char *, struct stat *);
static int vpTestPath(int, void *, uint32_t);
static pid_t vpTestGetpid(void);
#define lstat vpTestLstat
#define proc_pidpath vpTestPath
#define csops_audittoken vpTestCSOps
#define getpid vpTestGetpid
#define VP_HOMEVIEW_INSTALL_LOOKUP_TESTING 1
#include "../HomeViewInstallLookup/libvphonehomeviewinstalllookup.c"

static int markerMissing, pathFailure, staleToken, identityFailure, unterminatedPath, unterminatedIdentity;
static mode_t markerMode = S_IFREG | 0644;
static uid_t markerOwner;
static pid_t callerPID = 1;
static const char *requestPath = VP_HOMEVIEW_MOBILE_PROXY;
static const char *requestIdentity = "com.apple.mobile_installation_proxy";
static const char *requestService = VP_HOMEVIEW_INSTALL_SERVICE;
static int forwarded, forwardCase;
static vp_audit_token_t expectedToken;

static int vpTestLstat(const char *path, struct stat *info) {
    assert(!strcmp(path, VP_HOMEVIEW_INSTALL_MARKER));
    memset(info, 0, sizeof(*info));
    info->st_mode = markerMode;
    info->st_uid = markerOwner;
    errno = EIO; // Both allowed and denied probes must restore caller errno.
    return markerMissing ? -1 : 0;
}
int vpTestPath(int pid, void *buffer, uint32_t size) {
    assert(pid == 404);
    if (pathFailure) return -1;
    if (unterminatedPath) { memset(buffer, 'x', size); return (int)size; }
    return snprintf(buffer, size, "%s", requestPath);
}
int vpTestCSOps(pid_t pid, unsigned int op, void *buffer, size_t size, vp_audit_token_t *token) {
    assert(pid == 404 && op == 11 && size == 256);
    assert(!memcmp(token, &expectedToken, sizeof(*token)));
    if (staleToken || identityFailure || token->val[7] != 42) return -1;
    if (unterminatedIdentity) memset(buffer, 'x', size);
    else snprintf((char *)buffer + 8, size - 8, "%s", requestIdentity);
    return 0;
}
static pid_t vpTestGetpid(void) { return callerPID; }

int vpTestSandboxCheck(vp_audit_token_t token, const char *operation, unsigned int filter, ...) {
    assert(!memcmp(&token, &expectedToken, sizeof(token)));
    forwarded++;
    va_list args;
    va_start(args, filter);
    if (forwardCase == 1) {
        assert(filter == 99 && !strcmp(operation, "other-operation"));
        assert(va_arg(args, const char *) == operation);
        assert(va_arg(args, int) == 567);
        assert(va_arg(args, void *) == &markerMode);
        assert(va_arg(args, double) == 3.25);
        assert(va_arg(args, uint64_t) == UINT64_MAX);
    } else if (forwardCase == 2) {
        assert(filter == 2 && !strcmp(operation, "mach-lookup"));
        assert(!strcmp(va_arg(args, const char *), "com.apple.mobile.usermanagerd.xpc"));
        assert(va_arg(args, int) == 901);
        assert(va_arg(args, void *) == &markerOwner);
    } else {
        assert(!operation && filter == 0); // Deliberately no variadic argument.
    }
    va_end(args);
    errno = EACCES;
    return 73;
}

static void rejected(vp_audit_token_t token) {
    assert(!vpHomeViewInstallLookupPolicy(token, "mach-lookup", 2, requestService));
}

static void guardFailures(vp_audit_token_t token) {
    const char *savedPath = requestPath;
    const char *savedIdentity = requestIdentity;
    assert(!vpHomeViewInstallLookupPolicy(token, NULL, 2, requestService));
    assert(!vpHomeViewInstallLookupPolicy(token, "mach-register", 2, requestService));
    assert(!vpHomeViewInstallLookupPolicy(token, "mach-lookup", 2, NULL));
    assert(!vpHomeViewInstallLookupPolicy(token, "mach-lookup", 2, "com.apple.atvcached.extra"));
    assert(!vpHomeViewInstallLookupPolicy(token, "mach-lookup", 2, VP_HOMEVIEW_USERMANAGER_SERVICE ".extra"));
    assert(!vpHomeViewInstallLookupPolicy(token, "mach-lookup", 2, "com.apple.unrelated"));
    assert(!vpHomeViewInstallLookupPolicy(token, "mach-lookup", 2 | 0x100, requestService));

    int *failures[] = {&markerMissing, &pathFailure, &staleToken, &identityFailure, &unterminatedPath, &unterminatedIdentity};
    for (size_t i = 0; i < sizeof(failures) / sizeof(failures[0]); i++) {
        *failures[i] = 1; rejected(token); *failures[i] = 0;
    }
    const mode_t invalidModes[] = {S_IFLNK | 0644, S_IFDIR | 0755, S_IFREG | 0664, S_IFREG | 0646};
    for (size_t i = 0; i < sizeof(invalidModes) / sizeof(invalidModes[0]); i++) {
        markerMode = invalidModes[i]; rejected(token);
    }
    markerMode = S_IFREG | 0644;
    markerOwner = 501; rejected(token); markerOwner = 0;
    const char *invalidPaths[] = {"/tmp/mobile_installation_proxy", VP_HOMEVIEW_MOBILE_PROXY "-other", "/usr/libexec/other"};
    for (size_t i = 0; i < sizeof(invalidPaths) / sizeof(invalidPaths[0]); i++) {
        requestPath = invalidPaths[i]; rejected(token);
    }
    requestPath = savedPath;
    requestIdentity = "com.apple.other"; rejected(token);
    requestIdentity = savedIdentity;
    token.val[5] = 0; rejected(token);
    token.val[5] = UINT32_MAX; rejected(token);
    token = expectedToken;
    token.val[7] = 43; expectedToken = token; rejected(token);
    token.val[7] = 42; expectedToken = token;

    callerPID = 2;
    errno = EDOM;
    assert(!vpHomeViewInstallLookupAllowed(&token, "mach-lookup", 2, requestService));
    assert(errno == EDOM);
    callerPID = 1;
    markerMissing = 1;
    assert(!vpHomeViewInstallLookupAllowed(&token, "mach-lookup", 2, requestService));
    assert(errno == EDOM); // The failing marker probe set EIO internally.
    markerMissing = 0;
}

int main(void) {
    vp_audit_token_t token = {{111, 222, 333, 444, 555, 404, 666, 42}};
    expectedToken = token;
    const char *paths[] = {VP_HOMEVIEW_MOBILE_PROXY, VP_HOMEVIEW_IX_PROXY, VP_HOMEVIEW_IX_PROXY};
    const char *identities[] = {"com.apple.mobile_installation_proxy", "com.apple.installcoordination_proxy",
                              "com.apple.installcoordination_proxy"};
    const char *services[] = {VP_HOMEVIEW_INSTALL_SERVICE, VP_HOMEVIEW_INSTALL_SERVICE, VP_HOMEVIEW_USERMANAGER_SERVICE};
    for (size_t i = 0; i < 3; i++) {
        requestPath = paths[i];
        requestIdentity = identities[i];
        requestService = services[i];
        for (unsigned int filter = 0; filter < 32; filter++)
            assert(vpHomeViewInstallLookupPolicy(token, "mach-lookup", filter, requestService) ==
                   (filter == 2 || filter == 3 || filter == 12));
        errno = EDOM;
        assert(vpHomeViewSandboxCheck(token, "mach-lookup", 2, requestService) == 0);
        assert(errno == EDOM && forwarded == 0);
        // A valid identity on the wrong executable is denied for all routes.
        requestIdentity = i == 0 ? identities[1] : identities[0];
        rejected(token);
        requestIdentity = identities[i];
        guardFailures(token);
    }
    requestPath = VP_HOMEVIEW_MOBILE_PROXY;
    requestIdentity = "com.apple.mobile_installation_proxy";
    requestService = VP_HOMEVIEW_USERMANAGER_SERVICE;
    rejected(token); // The legacy proxy's native UserManager policy is unchanged.
    assert(vpHomeViewSandboxCheck(token, NULL, 0) == 73 && errno == EACCES);
    forwardCase = 1;
    const char *operation = "other-operation";
    assert(vpHomeViewSandboxCheck(token, operation, 99, operation, 567, &markerMode, 3.25, UINT64_MAX) == 73);
    assert(errno == EACCES);
    forwardCase = 2;
    assert(vpHomeViewSandboxCheck(token, "mach-lookup", 2, "com.apple.mobile.usermanagerd.xpc", 901, &markerOwner) == 73);
    assert(errno == EACCES && forwarded == 3);
    puts("HomeView install lookup three-route scope, marker, errno and ABI tests passed");
}
