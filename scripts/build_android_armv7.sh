#!/usr/bin/env bash
set -euo pipefail

# Extender links armv7 engines against API 19. Odin needs Bionic API 21, and
# its armv7 audio codecs reference NEON routines absent from the upstream SDK.
# Link the unmodified archive for API 21, exporting just the binding's C API.
cd "$(dirname "$0")/../odin/lib/armv7-android"
compiler=("${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to the Android NDK}"/toolchains/llvm/prebuilt/*/bin/armv7a-linux-androideabi21-clang++)
symbols=(
    odin_initialize odin_shutdown odin_error_get_last_error
    odin_room_create odin_room_close odin_room_free odin_room_send_rpc
    odin_token_generator_create odin_token_generator_sign odin_token_generator_free
)

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
{
    echo '{ global:'
    printf '    %s;\n' "${symbols[@]}"
    echo '  local: *; };'
} > "$work/exports.map"

roots=()
for symbol in "${symbols[@]}"; do
    roots+=("-Wl,--undefined=$symbol")
done
"${compiler[0]}" -shared -static-libstdc++ -Wl,--gc-sections,--no-undefined \
    -Wl,-soname,libdefold_odin.so -Wl,-z,max-page-size=16384 -Wl,-s \
    "-Wl,--version-script=$work/exports.map" "${roots[@]}" \
    libodin_static.a -ldl -lm -llog -o "$work/libdefold_odin.so"
mv "$work/libdefold_odin.so" libdefold_odin.so
