# Changelog

All notable changes to this project are documented in this file, with the most recent changes at the top.

---

## `8259165` — Smooth Slider, Software Fade Modes & Cleaner Header

- **Commit:** `8259165`
- **Modified Files:**
  - `src/main.cpp`
- **Behavior:**
  - Removed the redundant **Apply** button from the top-right, keeping only **Refresh**.
  - Switched the brightness slider to a smooth 0–100% scale so it moves 1% at a time without jumping.
  - Made the green percentage readout smaller and vertically centered it with the glowing green LED preview circle.
  - Replaced the non-working hardware fade commands with smooth software-driven animations for **Fade Slow** (gentle breathing), **Fade Fast** (quick breathing), and **Fade In** (smooth ramp-up to your target brightness).
  - Reduced the bottom window padding by 5 pixels.

---

## `5576d6b` — Balanced Bottom Window Padding

- **Commit:** `5576d6b`
- **Modified Files:**
  - `src/main.cpp`
- **Behavior:**
  - Increased the window height by 26 pixels (before scaling) so the bottom checkboxes and theme cycle button have clean, balanced breathing room above the bottom window border.

---

## `af9b95d` — Top-Right Action Buttons, Cycling Theme Icon Button & Bottom Padding

- **Commit:** `af9b95d`
- **Modified Files:**
  - `src/main.cpp`
- **Behavior:**
  - Moved the **Apply** and **Refresh** buttons to the top-right of the window, across from the connection indicator and status message.
  - Moved the theme selector to the bottom-right footer row as a single compact button with a custom icon (half-circle for Auto, crescent moon for Dark, sun for Light) that cycles through modes on click.
  - Removed the separate middle button row and added extra bottom padding below the checkboxes and theme button.

---

## `f4e6f87` — UI Layout Polish, No-Scroll Panels & Control Sizing

- **Commit:** `f4e6f87`
- **Modified Files:**
  - `src/gui_theme.h`, `src/main.cpp`
- **Behavior:**
  - Removed the redundant "Xbox LED Control" heading inside the window.
  - Moved the connection indicator and controller status messages together to the top-left of the window, across from the theme switcher.
  - Increased section heading font size (`CONTROLLER`, `BRIGHTNESS`, `LED MODE`) and made the `0%` / `100%` slider labels regular readable size.
  - Slimmed down the brightness slider and footer checkboxes so they look proportional rather than oversized.
  - Disabled scrolling on the main window and all inner panels, and adjusted the window height so everything fits cleanly without scrollbars.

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
