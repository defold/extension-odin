![](https://img.shields.io/badge/ODIN-2.2.9-green)

# ODIN Voice Extension for Defold

Defold [native extension](https://www.defold.com/manuals/extensions/) for the [ODIN Voice SDK](https://odin.4players.io/) framework.

[Manual, API and setup instructions](https://www.defold.com/extension-odin/) is available on the official Defold site.

The bundled 4Players SDK is licensed separately. [SDK license](odin/licenses/LICENSE-ODIN) · [Header license](odin/licenses/LICENSE-MIT) · [Third-party notices](odin/licenses/THIRD-PARTY-NOTICES.md)

## Rebuilding platform libraries

- **Android ARMv7.** Set `ANDROID_NDK_HOME` to NDK r25b and run the build script. It links the upstream static archive into the API 21 shared library used by Defold. [ARMv7 build script](scripts/build_android_armv7.sh)
- **32-bit Windows.** Put `llvm-readobj` and `llvm-dlltool` on your path and run the build script. It generates import libraries from the SDK DLLs using symbol names that older Defold linkers can resolve. [Windows import library script](scripts/build_windows_x86_import_libs.sh)
