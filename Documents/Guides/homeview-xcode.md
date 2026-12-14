# Building apps for HomeView

HomeView uses the tvOS SDK, device family **8**, and a touch display. Use a
HomeView VM created with the `homeview` preset. The HomeView 27.2 developer
service, installation lookup, local signature, Cryptex staging and Cryptex class
repairs are selected by that preset and applied by `cfw install` or
`cfw update-environment`; an existing machine
needs the guest environment update after installing the new Core Bundle.
The DDI repairs are scoped to the reviewed cloudOS 26.4 boot chain.
The preset also selects a kernel compatibility repair admitting timed waits
in the two installation proxies. An existing machine needs `cfw update-kernel`
as well as the guest environment update, while stopped. Launchpad exposes
both actions; the kernel update preserves the VM's data and requires no restore.

Generate a research tvOS SDK with `researchsdk appletvos` from
[researchsdk](https://github.com/insidegui/researchsdk). The generated SDK must
declare HomeView in both `SupportedTargets.appletvos.DeviceFamilies` and
`DefaultProperties.SUPPORTED_DEVICE_FAMILIES`. Restart Xcode after generating
or changing the SDK because its SDK registry caches those values.

Configure a tvOS app target with:

| Setting | Value |
| --- | --- |
| `SDKROOT` | The full research SDK path printed by `researchsdk` |
| `TARGETED_DEVICE_FAMILY` | `8` (or `3,8` to include Apple TV) |
| `ARCHS` | `arm64e` |
| `CODE_SIGN_STYLE` | `Manual` |
| `CODE_SIGN_IDENTITY` | `-` |

For a local research signature, include `application-identifier` equal to
`$(PRODUCT_BUNDLE_IDENTIFIER)` and `get-task-allow = true` in the target's
entitlements. Xcode should generate `UIDeviceFamily` containing `8` and sign
the final app itself. Do not rewrite the built Info.plist to add the family.
The SDK retains `RESOURCES_TARGETED_DEVICE_FAMILY = tv` for Interface Builder.

For the native HomeView UIKit presentation, the test app follows Timers and
sets `BBUsePebbleUI = true` and `LSRequiresIPhoneOS = true` in Info.plist, with
a normal `UIWindowScene` configuration. `BBUsePebbleUI` is a private HomeView
setting, separate from SDK family support.

Pair HomeView in Xcode's Devices and Simulators window, enable Developer Mode,
and select HomeView as the run destination. The scoped developer-service repair
allows assertion and installation services while HomeView remains unactivated;
pairing and Developer Mode remain required. It does not activate HomeView or
configure Apple services.

HomeView's shell manages an application session separately from UIKit's idle
timer. In the tested guest, an untouched session expires after 15 seconds and
returns to the clock while the app process remains available to LLDB.
Touch interaction renews the session; the test app stayed foreground across
seven taps over more than 30 seconds. `idleTimerDisabled` does not extend this
session. For the first launch, disable
startup breakpoints so you can observe the app before that timeout; then test
a breakpoint in an interaction handler. Run again if the shell has returned home.

See [the bringup evidence](../../Research/Guest/homeview_xcode.md) for the
measured native gate and runtime validation status.
