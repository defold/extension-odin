![](https://img.shields.io/badge/ODIN-2.2.9-green)

# ODIN Voice Extension for Defold

Defold [native extension](https://www.defold.com/manuals/extensions/) for the [ODIN Voice SDK](https://odin.4players.io/) framework.

Requires Defold 1.14.2 or newer.

[Manual, API and setup instructions](https://www.defold.com/extension-odin/) is available on the official Defold site.

The bundled 4Players SDK is licensed separately. [SDK license](odin/licenses/LICENSE-ODIN) · [Header license](odin/licenses/LICENSE-MIT) · [Third-party notices](odin/licenses/THIRD-PARTY-NOTICES.md)

## Rebuilding the Android ARMv7 library

Set `ANDROID_NDK_HOME` to NDK r25b and run the build script. It links the upstream static archive into the API 21 shared library used by Defold. [ARMv7 build script](scripts/build_android_armv7.sh)
