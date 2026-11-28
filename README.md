<h1 align="center">Dynamic Island for Windows</h1>
<p align="center">A cleaner desktop. A compact workspace. A Dynamic Island-inspired experience for Windows.</p>
<p align="center">
  <img alt="Windows" src="https://img.shields.io/badge/Platform-Windows-0078D4">
  <img alt="C++" src="https://img.shields.io/badge/Language-C%2B%2B20-00599C">
  <img alt="CMake" src="https://img.shields.io/badge/Build-CMake-419D58">
  <img alt="Status" src="https://img.shields.io/badge/Status-Early%20development-orange">
</p>
<p align="center">
  <a href="https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/releases"><img alt="Download" src="https://img.shields.io/badge/Download-Releases-0078D4?style=for-the-badge"></a>
</p>

---

## Overview

**Dynamic Island for Windows** is a desktop application inspired by Apple's Dynamic Island and the minimalist visual style of macOS. It is designed to reduce taskbar clutter and free up visual space on the Windows desktop.

Minimized applications are moved from the Windows taskbar into a compact, customizable island, providing a convenient way to access applications and manage audio.

## Features

- **Application management** — access minimized applications directly from the island.
- **Automatic minimization** — opt in through the island settings to automatically minimize background windows. Turning it off restores windows automatically minimized by the island.
- **Transparency** — adjust the opacity of the island.
- **Color customization** — personalize the island's appearance.
- **Application icons** — customize how application icons are displayed.
- **Volume mixer** — manage application audio directly from the island.

## Download and installation

1. Open the [Releases page](https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/releases).
2. Download the ZIP archive attached to the desired release (not the source code archive).
3. Extract all files into a folder of your choice.
4. Run `Dynamic-Island-for-Windows.exe`.

> Keep `libwinpthread-1.dll` alongside the executable if it is included in the release. Do not run the application directly from the ZIP archive.

## Building from source

### Requirements

- Windows
- CMake 3.20 or newer
- A C++20-compatible compiler with Windows development support (such as MinGW-w64)
- CLion or another CMake-compatible development environment

Clone the repository:

```bash
git clone https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows.git
```

Open the cloned root folder in CLion, configure the CMake toolchain, select the Release build profile, and build the application using its CMake target.

## Project status

The project is in early development. Features and appearance may change, and bugs may occur.

## Feedback

Bug reports, suggestions and feedback are welcome. Please use [GitHub Issues](https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/issues).

## Disclaimer

This is an independent project inspired by Apple's visual design. It is not affiliated with or endorsed by Apple or Microsoft.

---

<p align="center">Developed by <a href="https://github.com/Tharros-Sparrow">Tharros-Sparrow</a></p>
<p align="center">If you enjoy the project, consider giving it a star!</p>
