# PLAN.md

## Goal
Modernize `xbledctl` with a clean, polished UI, full Dark/Light/System theme support, a proper application icon from `xbox.png`, and fixes for threading, race conditions, and UI/UX edge cases.

## Phases

### 1. Project Setup & Documentation
- Fork `Leclowndu93150/xbledctl` to `sil0o/xbledctl`.
- Create `AGENT.md`, `PLAN.md`, and `CHANGELOG.md`.

### 2. Application Icon (`/assets` & Windows Resources)
- Copy `C:\Users\sil0o\Downloads\xbox.png` into `assets/xbox.png`.
- Generate a multi-resolution `assets/xbox.ico` (16, 24, 32, 48, 64, 128, 256 px) with high-quality Lanczos resampling.
- Embed `assets/xbox.ico` in `res/app.rc` so Windows Explorer, taskbar, title bar, and system tray all display the Xbox icon.
- Update `installer/xbledctl-setup.iss` to reference `assets/xbox.ico` if applicable.

### 3. Threading & Reliability Fixes
- Protect all shared state (controller list, selection, profiles, status text/color, worker state) with a `CRITICAL_SECTION`.
- Coalesce pending apply/refresh commands so rapid slider drags or button clicks never drop the final state.
- Replace `TerminateThread` with a clean shutdown signal and wait.
- Wake the UI loop immediately via a custom window message when the worker finishes or updates status.
- Re-register the tray icon on `TaskbarCreated` in case Windows Explorer restarts.

### 4. Modern UI Redesign & Dark/Light/System Themes
- **Theme System (`src/gui_theme.h`)**:
  - Detect Windows system theme (`HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize\AppsUseLightTheme`).
  - Provide three modes: `System` (default), `Dark`, and `Light`, persisted in `xbledctl.ini`.
  - React live to `WM_SETTINGCHANGE` (`ImmersiveColorSet`) when in `System` mode.
  - Sync the native Windows title bar (`DWMWA_USE_IMMERSIVE_DARK_MODE`) and D3D11 clear color with the active theme.
- **UI Layout (`src/main.cpp`)**:
  - Header bar with app title, live connection status pill (Connected / Disconnected), and compact theme switcher (`Auto` / `Dark` / `Light`).
  - Controller selector card (clean dropdown when multiple controllers are connected, friendly status when disconnected).
  - Brightness card with a live visual Xbox-green LED glow preview, percentage + level readout, and smooth slider.
  - LED Mode card with a 2x4 responsive grid of pill buttons (fixing the previous horizontal overflow where 8 buttons clipped off-screen).
  - Action row (`Apply`, `Refresh`) with clear status feedback banner.
  - Preferences footer (`Start with Windows`, `Minimize to tray`).
  - DPI-aware window sizing and font scaling.

### 5. Verification & Release
- Compile Release build with MSVC + CMake + NMake.
- Verify no compiler warnings/errors in project sources.
- Verify executable launches, renders both Dark and Light themes, switches with system settings, and shows the custom icon.
- Commit all changes and push to `origin` (`sil0o/xbledctl`), updating `CHANGELOG.md` with commit hashes.
