# AGENT.md

## Project Overview
`xbledctl` (Xbox LED Control) is a lightweight Windows desktop application (C/C++, Win32 + Direct3D 11 + Dear ImGui) that controls the Xbox Guide button LED brightness and animation mode on wired Xbox controllers via the `\\.\XboxGIP` driver interface.

## Repository & Remotes
- `origin`: `https://github.com/sil0o/xbledctl.git` (user fork)
- `upstream`: `https://github.com/Leclowndu93150/xbledctl.git`

## Build & Verification
- **Compiler**: Visual Studio 2019 BuildTools (`vcvarsall.bat x64`) + CMake + NMake Makefiles.
- **Build directory**: `build/` (gitignored).
- **Build command**:
  ```bat
  call "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64
  mkdir build 2>nul
  cd build
  cmake .. -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release
  nmake
  ```
- **Output binary**: `build\xbledctl.exe`

## Architecture & Key Files
- `src/xbox_led.h`, `src/xbox_led.c`: Low-level C backend communicating with `\\.\XboxGIP` (device enumeration, open/close, GIP LED command `0x0A`).
- `src/gui_theme.h`: Theme definitions (Dark, Light, and System auto-detection via Windows `AppsUseLightTheme` registry key + DWM immersive dark title bar).
- `src/main.cpp`: Win32 windowing, D3D11 swapchain, system tray integration, INI config persistence (`xbledctl.ini`), background worker thread, and ImGui UI rendering.
- `res/app.rc`, `res/app.manifest`: Windows resource file (version info + embedded app icon) and PerMonitorV2 DPI manifest.
- `assets/`: Application icon assets (`xbox.png`, `xbox.ico`).

## Engineering & Best Practices
1. **Thread Safety**: All shared state between the UI thread and background worker thread must be protected by a synchronization primitive (`CRITICAL_SECTION`). Never call `TerminateThread` on shutdown; signal a clean exit and wait. Coalesce rapid UI commands so the latest user selection is never dropped.
2. **Windows Integration**:
   - Support Windows Dark/Light system theme changes live (`WM_SETTINGCHANGE` for `ImmersiveColorSet`) and update DWM title bar appearance.
   - Handle `TaskbarCreated` so the system tray icon is restored if Explorer restarts.
   - Respect PerMonitorV2 DPI scaling for window sizing and fonts.
3. **Changelog Discipline**: Every commit must be logged at the **top** of `CHANGELOG.md` in git style: commit hash, modified files, and observed behavior.
