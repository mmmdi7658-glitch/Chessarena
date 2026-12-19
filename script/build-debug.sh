#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if ! command -v gradle >/dev/null 2>&1; then
  echo "Gradle is not installed. Install Gradle 9.9.3+ or open the project in a compatible Android IDE." >&2
  exit 2
fi
if [[ -z "${ANDROID_HOME:-}" && -z "${ANDROID_SDK_ROOT:-}" ]]; then
  echo "ANDROID_HOME or ANDROID_SDK_ROOT is missing. Install Android SDK Platform 37, Build Tools 37.0.0, NDK 28.2.13676358 and CMake 3.31.6." >&2
  exit 3
fi
cd "${ROOT}"
gradle --no-daemon :app:assembleDebug
APK="${ROOT}/app/build/outputs/apk/debug/app-debug.apk"
if [[ ! -s "${APK}" ]]; then
  echo "Gradle completed but expected APK was not created: ${APK}" >&2
  exit 4
fi
echo "APK: ${APK}"
