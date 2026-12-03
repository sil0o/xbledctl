# Changelog

All notable changes to this project are documented in this file, with the most recent changes at the top.

---

## `f67fa19` — UI Redesign, Theme System, Custom Icon & Reliability Fixes

- **Commit:** `f67fa19`
- **Modified Files:**
  - `AGENT.md`, `PLAN.md`, `CHANGELOG.md`
  - `assets/xbox.png`, `assets/xbox.ico`
  - `res/app.rc`, `installer/xbledctl-setup.iss`
  - `src/gui_theme.h`, `src/main.cpp`
- **Behavior:**
  - Redesigned the application interface with modern card spacing, DPI-aware scaling, a live glowing Xbox LED brightness preview, percentage readout, and a 2x4 grid for LED modes so buttons no longer overflow off-screen.
  - Added Dark, Light, and Auto (Windows system) theme support, with live switching when Windows theme settings change and matching native Windows title bar styling.
  - Generated a multi-resolution Windows icon (`assets/xbox.ico`) from `xbox.png` and wired it into the executable, window title bar, taskbar, system tray, and installer.
  - Fixed background/UI thread synchronization issues, prevented rapid slider/button inputs from being dropped, replaced forced thread termination with a clean shutdown, and ensured the tray icon recovers if Windows Explorer restarts.

---

## Baseline Fork

- **Commit:** `60d4768` (`upstream/main`)
- **Modified Files:** Initial fork from `Leclowndu93150/xbledctl`
- **Behavior:** Baseline Windows Xbox controller LED utility using `\\.\XboxGIP`, Dear ImGui + D3D11, single hardcoded dark theme, generic Windows application icon, and basic multi-controller support.
