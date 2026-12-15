<!-- SPDX-License-Identifier: MIT -->
# tools

Host-side tools. Licensed under MIT.

## fw.sh

Build, flash, test and format the firmware; run `tools/fw.sh` with no
arguments to build. Formatting uses the repository's `.clang-format`
(clang-format >= 19):

    tools/fw.sh format                 # rewrite all tracked firmware/*.c, *.h
    tools/fw.sh format path/to/file.c  # only the files given
    tools/fw.sh format-check           # list unformatted files, exit 1 if any

Set `CLANG_FORMAT=clang-format-19` (or similar) to choose the binary.
