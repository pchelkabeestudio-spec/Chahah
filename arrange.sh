#!/usr/bin/env bash
set -euo pipefail
shopt -s nullglob

KT=app/src/main/java/com/bluedrift/game
CPP=app/src/main/cpp
mkdir -p "$KT" "$CPP" app/src/main

for f in *.kt; do mv "$f" "$KT/"; done
for f in *.cpp *.h; do mv "$f" "$CPP/"; done
if [ -f CMakeLists.txt ]; then mv CMakeLists.txt "$CPP/CMakeLists.txt"; fi
if [ -f AndroidManifest.xml ]; then mv AndroidManifest.xml app/src/main/AndroidManifest.xml; fi
if [ -f app-build.gradle ]; then mv app-build.gradle app/build.gradle; fi

# Иконка приложения
mkdir -p app/src/main/res/mipmap-xxxhdpi
if [ -f icon.png ]; then cp icon.png app/src/main/res/mipmap-xxxhdpi/ic_launcher.png; fi

echo "Project layout:"
find app -type f | sort
