#!/usr/bin/env bash
set -euo pipefail

# Older Defold linkers cannot read the EXPORTAS names in the SDK's x86 import
# libraries. Generate ordinary name imports from the same unmodified DLLs.
cd "$(dirname "$0")/../odin/lib/x86-win32"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

for name in odin odin_crypto; do
    {
        echo "LIBRARY $name.dll"
        echo EXPORTS
        llvm-readobj --coff-exports "$name.dll" | awk '
            $1 == "Name:" { print $2; count++ }
            END {
                if (!count) {
                    exit 1
                }
            }'
    } > "$work/$name.def"
    llvm-dlltool -m i386 -d "$work/$name.def" -l "$work/$name.lib"
    mv "$work/$name.lib" "$name.lib"
done
