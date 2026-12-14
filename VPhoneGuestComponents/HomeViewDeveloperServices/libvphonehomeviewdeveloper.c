// HomeView keeps its native activation state while allowing the developer
// services Xcode needs. Adapt only lockdownd's embedded service catalogue.
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <string.h>

#ifdef VP_HOMEVIEW_DEVELOPER_TESTING
static const char *vpHomeViewMainPath(void);
static const uint8_t *vpHomeViewMainServices(size_t *length);
static CFPropertyListRef vpHomeViewNativeParse(CFAllocatorRef allocator, CFDataRef data,
    CFOptionFlags options, CFPropertyListFormat *format, CFErrorRef *error);
static CFMutableDictionaryRef vpHomeViewCopyDictionary(CFAllocatorRef allocator,
    CFDictionaryRef dictionary);
#else
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <os/log.h>

static const char *vpHomeViewMainPath(void) {
    return _dyld_get_image_name(0);
}

static const uint8_t *vpHomeViewMainServices(size_t *length) {
    const struct mach_header_64 *header = (const struct mach_header_64 *)_dyld_get_image_header(0);
    if (!header || header->magic != MH_MAGIC_64) return NULL;
    unsigned long size = 0;
    const uint8_t *bytes = getsectiondata(header, "__TEXT", "__services", &size);
    *length = size;
    return bytes;
}

static CFPropertyListRef vpHomeViewNativeParse(CFAllocatorRef allocator, CFDataRef data,
    CFOptionFlags options, CFPropertyListFormat *format, CFErrorRef *error) {
    // dyld interposition excludes references originating in this image.
    return CFPropertyListCreateWithData(allocator, data, options, format, error);
}

static CFMutableDictionaryRef vpHomeViewCopyDictionary(CFAllocatorRef allocator,
    CFDictionaryRef dictionary) {
    return CFDictionaryCreateMutableCopy(allocator, 0, dictionary);
}
#endif

static int vpHomeViewStringEquals(CFTypeRef value, CFStringRef expected) {
    return value && CFGetTypeID(value) == CFStringGetTypeID() && CFEqual(value, expected);
}

// All values here originate in a successful property-list parse, so their CF
// types and the dictionary's string-key callbacks are known. Never interpose
// CFDictionaryGetValue globally: arbitrary callers need not use CF objects.
static CFPropertyListRef vpHomeViewAdaptServices(CFAllocatorRef allocator, CFPropertyListRef original) {
    if (CFGetTypeID(original) != CFDictionaryGetTypeID()) return original;
    const CFStringRef names[] = {
        CFSTR("com.apple.mobile.assertion_agent"),
        CFSTR("com.apple.mobile.installation_proxy"),
    };
    CFDictionaryRef records[2] = {NULL, NULL};
    int change[2] = {0, 0};
    int count = 0;
    for (size_t i = 0; i < 2; i++) {
        CFTypeRef record = CFDictionaryGetValue(original, names[i]);
        if (!record) continue;
        if (CFGetTypeID(record) != CFDictionaryGetTypeID() ||
            !vpHomeViewStringEquals(CFDictionaryGetValue(record, CFSTR("Label")), names[i]) ||
            !vpHomeViewStringEquals(CFDictionaryGetValue(record, CFSTR("XPCServiceName")), names[i]) ||
            !vpHomeViewStringEquals(CFDictionaryGetValue(record, CFSTR("UserName")), CFSTR("mobile")))
            return original;
        CFTypeRef flag = CFDictionaryGetValue(record, CFSTR("AllowUnactivatedService"));
        if (flag && CFGetTypeID(flag) != CFBooleanGetTypeID()) return original;
        records[i] = record;
        change[i] = !flag || !CFBooleanGetValue(flag);
        count += change[i];
    }
    if (!count) return original;

    CFMutableDictionaryRef result = vpHomeViewCopyDictionary(allocator, original);
    if (!result) return original;
    for (size_t i = 0; i < 2; i++) {
        if (!change[i]) continue;
        CFMutableDictionaryRef record = vpHomeViewCopyDictionary(allocator, records[i]);
        if (!record) {
            CFRelease(result);
            return original;
        }
        CFDictionarySetValue(record, CFSTR("AllowUnactivatedService"), kCFBooleanTrue);
        CFDictionarySetValue(result, names[i], record);
        CFRelease(record);
    }
#ifndef VP_HOMEVIEW_DEVELOPER_TESTING
    os_log(OS_LOG_DEFAULT, "vphone HomeView developer services: allowed %d developer services while unactivated", count);
#endif
    CFRelease(original);
    return result;
}

static CFPropertyListRef vpHomeViewPropertyListCreateWithData(CFAllocatorRef allocator, CFDataRef data,
    CFOptionFlags options, CFPropertyListFormat *format, CFErrorRef *error) {
    CFPropertyListRef original = vpHomeViewNativeParse(allocator, data, options, format, error);
    if (!original || options != kCFPropertyListImmutable) return original;
    const char *path = vpHomeViewMainPath();
    if (!path || strcmp(path, "/usr/libexec/lockdownd") != 0) return original;
    size_t length = 0;
    const uint8_t *bytes = vpHomeViewMainServices(&length);
    if (!bytes || !length || !data || CFGetTypeID(data) != CFDataGetTypeID() ||
        length != (size_t)CFDataGetLength(data) ||
        memcmp(bytes, CFDataGetBytePtr(data), length) != 0) return original;
    return vpHomeViewAdaptServices(allocator, original);
}

#ifndef VP_HOMEVIEW_DEVELOPER_TESTING
__attribute__((used, section("__DATA,__interpose"))) static const struct {
    const void *replacement;
    const void *original;
} vpInterpose = {
    (const void *)&vpHomeViewPropertyListCreateWithData,
    (const void *)&CFPropertyListCreateWithData,
};
#endif
