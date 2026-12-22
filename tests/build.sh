#!/bin/zsh
# build quietly; prints errors and fails if there are any
cd "${0:A:h:h}"; ./build.sh > build/build.log 2>&1; ! grep -E 'error|AssertionError|Traceback' build/build.log | head -8 | grep .
