#include <assert.h>
#include <stdio.h>
#define VP_HOMEVIEW_DEVELOPER_TESTING 1
#include "../HomeViewDeveloperServices/libvphonehomeviewdeveloper.c"

static const char *mainPath = "/usr/libexec/lockdownd";
static CFDataRef embedded;
static CFPropertyListRef lastParsed;
static int missingSection, copyCount, failCopyAt, parseCount;
static CFAllocatorRef expectedAllocator;
static CFDataRef expectedData;
static CFOptionFlags expectedOptions;
static CFPropertyListFormat *expectedFormat;
static CFErrorRef *expectedError;

static const char *vpHomeViewMainPath(void) { return mainPath; }
static const uint8_t *vpHomeViewMainServices(size_t *length) {
    if (missingSection || !embedded) return NULL;
    *length = (size_t)CFDataGetLength(embedded);
    return CFDataGetBytePtr(embedded);
}
static CFPropertyListRef vpHomeViewNativeParse(CFAllocatorRef allocator, CFDataRef data,
    CFOptionFlags options, CFPropertyListFormat *format, CFErrorRef *error) {
    assert(allocator == expectedAllocator && data == expectedData && options == expectedOptions);
    assert(format == expectedFormat && error == expectedError);
    parseCount++;
    CFPropertyListRef result = CFPropertyListCreateWithData(allocator, data, options, format, error);
    if (lastParsed) CFRelease(lastParsed);
    lastParsed = result ? CFRetain(result) : NULL;
    return result;
}
static CFMutableDictionaryRef vpHomeViewCopyDictionary(CFAllocatorRef allocator,
    CFDictionaryRef dictionary) {
    assert(allocator == expectedAllocator);
    return ++copyCount == failCopyAt ? NULL : CFDictionaryCreateMutableCopy(allocator, 0, dictionary);
}

static CFStringRef assertionName(void) { return CFSTR("com.apple.mobile.assertion_agent"); }
static CFStringRef installationName(void) { return CFSTR("com.apple.mobile.installation_proxy"); }
static CFMutableDictionaryRef dictionary(void) {
    return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}
static CFMutableDictionaryRef fixture(void) {
    CFMutableDictionaryRef root = dictionary();
    const CFStringRef names[] = {assertionName(), installationName(), CFSTR("com.apple.other")};
    for (size_t i = 0; i < 3; i++) {
        CFMutableDictionaryRef record = dictionary();
        CFDictionarySetValue(record, CFSTR("Label"), names[i]);
        CFDictionarySetValue(record, CFSTR("XPCServiceName"), names[i]);
        CFDictionarySetValue(record, CFSTR("UserName"), CFSTR("mobile"));
        CFDictionarySetValue(record, CFSTR("DeveloperModeRequired"), kCFBooleanTrue);
        if (i != 0) CFDictionarySetValue(record, CFSTR("AllowUnactivatedService"), kCFBooleanFalse);
        CFDictionarySetValue(root, names[i], record);
        CFRelease(record);
    }
    CFDictionarySetValue(root, CFSTR("OtherMarker"), CFSTR("native"));
    return root;
}
static CFMutableDictionaryRef record(CFMutableDictionaryRef root, CFStringRef name) {
    return (CFMutableDictionaryRef)CFDictionaryGetValue(root, name);
}
static CFDataRef serialize(CFPropertyListRef value) {
    CFDataRef data = CFPropertyListCreateData(NULL, value, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
    assert(data);
    return data;
}
static CFPropertyListRef parse(CFDataRef data, CFOptionFlags options, CFPropertyListFormat *format,
    CFErrorRef *error) {
    copyCount = 0;
    expectedAllocator = kCFAllocatorDefault;
    expectedData = data;
    expectedOptions = options;
    expectedFormat = format;
    expectedError = error;
    int before = parseCount;
    CFPropertyListRef result = vpHomeViewPropertyListCreateWithData(expectedAllocator, data, options, format, error);
    assert(parseCount == before + 1);
    return result;
}
static void unchanged(CFDataRef data, CFOptionFlags options) {
    CFPropertyListRef result = parse(data, options, NULL, NULL);
    assert(result && result == lastParsed && copyCount == 0);
    CFRelease(result);
}
static void expectEnabled(CFPropertyListRef root, CFStringRef name) {
    CFDictionaryRef value = CFDictionaryGetValue(root, name);
    assert(CFDictionaryGetValue(value, CFSTR("AllowUnactivatedService")) == kCFBooleanTrue);
    assert(CFDictionaryGetValue(value, CFSTR("DeveloperModeRequired")) == kCFBooleanTrue);
}

int main(void) {
    CFMutableDictionaryRef root = fixture();
    CFDataRef data = serialize(root);
    embedded = data;
    CFPropertyListFormat format = 0;
    CFErrorRef error = NULL;
    CFPropertyListRef result = parse(data, kCFPropertyListImmutable, &format, &error);
    assert(result != lastParsed && copyCount == 3 && !error && format == kCFPropertyListBinaryFormat_v1_0);
    assert(CFEqual(lastParsed, root)); // The original parsed catalogue remains untouched.
    expectEnabled(result, assertionName());
    expectEnabled(result, installationName());
    assert(CFEqual(CFDictionaryGetValue(result, CFSTR("com.apple.other")),
                   CFDictionaryGetValue(lastParsed, CFSTR("com.apple.other"))));
    assert(CFEqual(CFDictionaryGetValue(result, CFSTR("OtherMarker")), CFSTR("native")));
    CFRelease(result);

    const char *paths[] = {NULL, "/tmp/lockdownd", "/usr/libexec/lockdownd-helper"};
    for (size_t i = 0; i < 3; i++) {
        mainPath = paths[i];
        unchanged(data, kCFPropertyListImmutable);
    }
    mainPath = "/usr/libexec/lockdownd";
    missingSection = 1;
    unchanged(data, kCFPropertyListImmutable);
    missingSection = 0;
    unchanged(data, kCFPropertyListMutableContainers);
    unchanged(data, kCFPropertyListMutableContainersAndLeaves);

    // A valid catalogue with the same service identities and same byte count
    // must still be passed through if it isn't the embedded section's bytes.
    CFDictionarySetValue(root, CFSTR("OtherMarker"), CFSTR("edited"));
    CFDataRef other = serialize(root);
    assert(CFDataGetLength(other) == CFDataGetLength(data) && !CFEqual(other, data));
    unchanged(other, kCFPropertyListImmutable);
    CFRelease(other);
    CFDictionaryRemoveValue(root, CFSTR("OtherMarker"));
    other = serialize(root);
    assert(CFDataGetLength(other) != CFDataGetLength(data));
    unchanged(other, kCFPropertyListImmutable);
    CFRelease(other);

    // A failed allocation at any copy step returns the complete original,
    // including when a prior record copy was already attached to the new root.
    CFPropertyListRef baseline = CFPropertyListCreateWithData(NULL, data, kCFPropertyListImmutable, NULL, NULL);
    for (int i = 1; i <= 3; i++) {
        failCopyAt = i;
        result = parse(data, kCFPropertyListImmutable, NULL, NULL);
        assert(result == lastParsed && copyCount == i && CFEqual(result, baseline));
        CFRelease(result);
    }
    failCopyAt = 0;
    CFRelease(baseline);
    CFRelease(root);

    // Malformed identities and flag types fail the adaptation transaction.
    const CFStringRef keys[] = {CFSTR("Label"), CFSTR("XPCServiceName"), CFSTR("UserName"),
                               CFSTR("AllowUnactivatedService")};
    for (size_t i = 0; i < 4; i++) {
        root = fixture();
        CFDictionarySetValue(record(root, installationName()), keys[i], CFSTR("unexpected"));
        other = serialize(root);
        embedded = other;
        unchanged(other, kCFPropertyListImmutable);
        CFRelease(other);
        CFRelease(root);
    }
    root = fixture();
    CFDictionaryRemoveValue(record(root, assertionName()), CFSTR("Label"));
    other = serialize(root); embedded = other;
    unchanged(other, kCFPropertyListImmutable);
    CFRelease(other); CFRelease(root);
    root = fixture();
    CFDictionarySetValue(root, assertionName(), CFSTR("not a record"));
    other = serialize(root); embedded = other;
    unchanged(other, kCFPropertyListImmutable);
    CFRelease(other); CFRelease(root);

    // Other parsed root shapes and catalogues without matching records survive.
    other = serialize(CFSTR("not a service catalogue")); embedded = other;
    unchanged(other, kCFPropertyListImmutable);
    CFRelease(other);
    root = dictionary();
    other = serialize(root); embedded = other;
    unchanged(other, kCFPropertyListImmutable);
    CFRelease(other); CFRelease(root);
    root = fixture();
    CFDictionarySetValue(record(root, assertionName()), CFSTR("AllowUnactivatedService"), kCFBooleanTrue);
    CFDictionarySetValue(record(root, installationName()), CFSTR("AllowUnactivatedService"), kCFBooleanTrue);
    other = serialize(root); embedded = other;
    unchanged(other, kCFPropertyListImmutable);
    CFRelease(other); CFRelease(root);

    // Native parse errors and the caller's error/format pointers are forwarded.
    const UInt8 invalid[] = "not a plist";
    other = CFDataCreate(NULL, invalid, sizeof(invalid) - 1); embedded = other;
    error = NULL;
    result = parse(other, kCFPropertyListImmutable, &format, &error);
    assert(!result && !lastParsed && error && copyCount == 0);
    CFRelease(error); CFRelease(other); CFRelease(data);
    puts("HomeView developer service catalogue scope and forwarding tests passed");
}
