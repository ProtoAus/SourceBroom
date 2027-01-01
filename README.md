# SourceBroom

A Source support build of [TrenchBroom](https://github.com/TrenchBroom/TrenchBroom).

Ready-made Windows and Linux builds are on the
[Releases](https://github.com/ProtoAus/SourceBroom/releases) page.

## Build it yourself

### 1. Install the tools

**Windows 10 or 11**

```bat
winget install Git.Git
winget install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

**Ubuntu 24.04, Debian 13, Mint 22 or newer**

```sh
sudo apt install git g++ patch cmake ninja-build pandoc python3-venv zlib1g-dev qt6-base-dev libgl-dev libegl-dev libxcb-cursor0
```

**Fedora**

```sh
sudo dnf install git gcc-c++ patch cmake ninja-build pandoc zlib-devel qt6-qtbase-devel qt6-qtsvg-devel
```

**Arch, CachyOS, Manjaro**

```sh
sudo pacman -S --needed git gcc patch cmake ninja pandoc-cli qt6-base qt6-svg
```

**openSUSE**

```sh
sudo zypper install git gcc-c++ patch cmake ninja pandoc zlib-devel qt6-base-devel qt6-svg-devel
```

**macOS 15.6 or newer** (needs [Homebrew](https://brew.sh))

```sh
xcode-select --install
brew install git cmake ninja pandoc python
```

### 2. Build

Open a new terminal:

```sh
git clone https://github.com/ProtoAus/SourceBroom.git
cd SourceBroom
```

Then run `build.bat` on Windows, or `./build.sh` on Linux and macOS.

The first build downloads what it still needs and takes a while. When it's done, it tells
you how to start SourceBroom.
To update later, run `git pull` and build again.
