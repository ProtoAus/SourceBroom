#!/usr/bin/env bash
# Builds SourceBroom on Linux and macOS. README.md says what to install first.
#
# Optional settings:
#   JOBS=2 ./build.sh                     compile fewer files at once (uses less memory)
#   QT_ROOT_DIR=/path/to/qt ./build.sh    use your own Qt (6.8 or newer)
set -euo pipefail
cd "$(dirname "$0")"

qt_version=6.10.3
aqt_version=3.3.0

fail() {
  echo "$1" >&2
  exit 1
}

missing=""
for tool in git patch cmake ninja pandoc; do
  command -v "$tool" > /dev/null || missing="$missing $tool"
done
[ -z "$missing" ] || fail "Missing:$missing. Install them with the command in README.md."

case "$(uname -s)-$(uname -m)" in
  Linux-x86_64)  qt_host=linux       qt_arch=linux_gcc_64    qt_dir=gcc_64 ;;
  Linux-aarch64) qt_host=linux_arm64 qt_arch=linux_gcc_arm64 qt_dir=gcc_arm64 ;;
  Darwin-*)      qt_host=mac         qt_arch=clang_64        qt_dir=macos ;;
  *) fail "build.sh supports Linux and macOS. On Windows, run build.bat." ;;
esac

if [ "$(uname -s)" = Darwin ]; then
  echo '#include <stop_token>
    std::stop_token token;' | c++ -std=c++20 -fsyntax-only -x c++ - 2> /dev/null \
    || fail "SourceBroom needs the Xcode 26 command line tools or newer."
  app=build/app/TrenchBroom/SourceBroom.app
  start="open $app"
  cores=$(sysctl -n hw.ncpu)
  memory_gb=$(($(sysctl -n hw.memsize) / 1073741824))
else
  app=build/app/TrenchBroom/trenchbroom
  start="./$app"
  cores=$(nproc)
  memory_gb=$(awk '/^MemTotal/ { print int($2 / 1048576) }' /proc/meminfo)
  if [ -z "${CXX:-}" ]; then
    command -v g++ > /dev/null || fail "Missing: g++. Install it with the command in README.md."
    gcc_version=$(g++ -dumpversion)
    [ "${gcc_version%%.*}" -ge 13 ] || fail "SourceBroom needs GCC 13 or newer; this is GCC $gcc_version."
  fi
fi

# The largest files need about 2 GB each.
jobs=$((memory_gb / 2))
[ "$jobs" -le "$cores" ] || jobs=$cores
[ "$jobs" -ge 1 ] || jobs=1
jobs=${JOBS:-$jobs}

mkdir -p .deps/qt-check
cat > .deps/qt-check/CMakeLists.txt << 'EOF'
cmake_minimum_required(VERSION 3.28)
project(QtCheck CXX)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Widgets OpenGL OpenGLWidgets Network Svg Test)
EOF

if [ -n "${QT_ROOT_DIR:-}" ]; then
  echo "Using Qt from $QT_ROOT_DIR."
elif cmake --fresh -G Ninja -S .deps/qt-check -B .deps/qt-check/build > /dev/null 2>&1; then
  echo "Using the system's Qt."
  QT_ROOT_DIR=
else
  QT_ROOT_DIR=$PWD/.deps/qt/$qt_version/$qt_dir
  if [ ! -e "$QT_ROOT_DIR/.complete" ]; then
    command -v python3 > /dev/null || fail "Missing: python3, which downloads Qt."
    echo "Downloading Qt $qt_version into .deps (needed once)..."
    python3 -m venv .deps/python
    (
      cd .deps
      python/bin/python -m pip --quiet --disable-pip-version-check install "aqtinstall==$aqt_version"
      python/bin/python -m aqt install-qt "$qt_host" desktop "$qt_version" "$qt_arch" --outputdir qt
    )
    touch "$QT_ROOT_DIR/.complete"
  fi
fi

# ccache is optional. It makes later builds much faster.
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$QT_ROOT_DIR" \
  -DTB_ENABLE_CCACHE=1
cmake --build build --target TrenchBroom --parallel "$jobs"

echo
echo "SourceBroom is ready. Start it with:"
echo "  $start"
