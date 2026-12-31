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

# Gradle root files
if [ -f build.gradle ]; then mv build.gradle build.gradle; fi
if [ -f settings.gradle ]; then mv settings.gradle settings.gradle; fi
if [ -f gradle.properties ]; then mv gradle.properties gradle.properties; fi

echo "Project layout:"
find app -type f | sort
