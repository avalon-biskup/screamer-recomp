#!/bin/zsh
# sheet.sh OUT.png WIDTH PICTURES...: contact sheet
cd "${0:A:h}"; b=../build/sheet; mkdir -p ../build; [[ $b -nt sheet.swift ]] || swiftc -O sheet.swift -o $b; exec $b "$@"
