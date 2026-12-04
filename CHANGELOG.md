# Changelog

All notable changes to this project are documented in this file, with the most recent changes at the top.

---

## `594151b` — Flicker-Free Music (Bass) Mode

- **Commit:** `594151b`
- **Modified Files:**
  - `src/main.cpp`
- **Behavior:**
  - Removed sub-step brightness dithering from **Music (Bass)** mode while keeping the double-stage ~110 Hz bass filter and smooth fade envelope, eliminating the rapid level-switching flicker.

---

## `59dcf95` — Smoother, Deeper Bass Isolation in Music Mode

- **Commit:** `59dcf95`
- **Modified Files:**
  - `src/audio_reactive.h`, `src/main.cpp`
- **Behavior:**
  - Upgraded the **Music (Bass)** filter to a steeper double-stage ~110 Hz filter so vocals, snares, and mid-range sounds don't leak through and cause jittery flashes.
  - Added a smoother musical pulse envelope and sub-step brightness blending so basslines and kick drums glide fluidly instead of stepping choppily.

---

## `41ba005` — Gunshot Energy & Bass Check (Rejects Reload Clicks)

- **Commit:** `41ba005`
- **Modified Files:**
  - `src/audio_reactive.h`
- **Behavior:**
  - Updated **Trigger / Button** sound detection to require both real acoustic loudness and low-end punch, plus a stronger low-sensitivity gate, so thin metallic reload clicks are ignored even if **RT** is pressed.

---

## `392a64a` — Locked Gunfire Baseline & Separate Saved Sensitivities

- **Commit:** `392a64a`
- **Modified Files:**
  - `src/audio_reactive.h`, `src/main.cpp`
- **Behavior:**
  - Locked the background-noise baseline while your trigger/button is held (plus a 550ms cooldown after release) so gunshot echoes between shots never push the threshold up mid-magazine.
  - Tuned the **Trigger / Button** sensitivity curve so every shot triggers reliably while keeping reload clicks below the gate.
  - Stored separate **Trigger / Button** and **Music (Bass)** sensitivity values in settings while keeping a single **Sensitivity** slider that automatically swaps to the active mode's saved value.

---

## `4e73dd4` — Trigger + Audio Gating (Ignores Reloads & Empty Mag)

- **Commit:** `4e73dd4`
- **Modified Files:**
  - `src/trigger_reactive.h`, `src/i18n.h`, `src/main.cpp`
- **Behavior:**
  - Updated **Trigger / Button** mode to require **both** your chosen trigger/button to be pressed **and** a loud sound spike at the same time, preventing flashes when pressing **RT** during reloads or on an empty magazine while still ignoring wind and footsteps.

---

## `0d59325` — Configurable Trigger / Button Reactive Mode

- **Commit:** `0d59325`
- **Modified Files:**
  - `src/trigger_reactive.h`, `src/i18n.h`, `src/main.cpp`
- **Behavior:**
  - Replaced audio-only Gunfire detection with an anti-cheat-safe **Trigger / Button** mode that reads your Xbox controller input directly through Windows.
  - Added a configurable **Input** dropdown (**Right Trigger**, **Left Trigger**, **RB**, **LB**, **A**, **B**, **X**, **Y**) saved in settings.
  - Tapping flashes once immediately; holding pulses rapidly in a muzzle-flash rhythm tuned by **Sensitivity**, completely ignoring reloading, wind, and footsteps.
  - Updated English and French translations for all new controls and status messages.

---

## `7f6cdf5` — Rapid-Fire Gunfire Fix & Crisp SFX Decay

- **Commit:** `7f6cdf5`
- **Modified Files:**
  - `src/audio_reactive.h`
- **Behavior:**
  - Prevented loud bursts above the trigger threshold from raising the background noise baseline, so consecutive/rapid gunshots keep registering every shot cleanly while quiet wind and footsteps continue to be filtered out.
  - Sharpened the flash decay in **Gunfire / SFX** mode so rapid shots stay visibly distinct.

---

## `2908255` — Music (Bass) Mode, Instant-Flash SFX & Low-Latency Audio

- **Commit:** `2908255`
- **Modified Files:**
  - `src/i18n.h`, `src/audio_reactive.h`, `src/main.cpp`
- **Behavior:**
  - Updated **Gunfire / SFX** mode to snap instantly to peak brightness with zero fade-in, and tightened the audio buffer and polling loop for near-instant shot response.
  - Added **Music (Bass)** mode with a ~150 Hz low-pass filter to isolate kick drums and basslines so the LED pulses to music beats (e.g. rap/EDM), capped at your brightness slider and tuned by the **Sensitivity** slider.
  - Added side-by-side **Gunfire / SFX** and **Music (Bass)** toggles in the **LED Mode** card with English and French translations.

---

## `d58404b` — Sound Sensitivity Slider, Noise Gate & Sub-Step Fade Blending

- **Commit:** `d58404b`
- **Modified Files:**
  - `src/i18n.h`, `src/audio_reactive.h`, `src/main.cpp`
- **Behavior:**
  - Added a **Sensitivity** slider (0–100%, saved in settings) inside the **LED Mode** card for **Sound Reactive** mode, along with a noise gate so quiet wind and ambient audio are ignored while sharp peaks like gunfire trigger cleanly.
  - Added sub-step brightness blending across the controller's 48 hardware steps at ~60 updates per second to smooth out **Fade Slow**, **Fade Fast**, and **Fade In**.

---

## `e6593e0` — Sound Reactive Mode, French Translation, Smooth Fades & Layout Refinements

- **Commit:** `e6593e0`
- **Modified Files:**
  - `CMakeLists.txt`, `src/i18n.h`, `src/audio_reactive.h`, `src/main.cpp`
- **Behavior:**
  - Added a **Sound Reactive** radio toggle in the LED Mode card that listens to Windows audio output and pulses the controller LED on sudden loud sounds (like gunfire), capped at the user's brightness slider limit and disabling the other mode buttons while active.
  - Upgraded **Fade Slow**, **Fade Fast**, and **Fade In** to ~60 updates per second with a perceptual brightness curve for smooth, non-choppy transitions.
  - Removed the `0%` and `100%` labels under the brightness slider and moved the glowing green circle after the percentage readout.
  - Moved **Refresh** into the **Controller** card on the right side.
  - Added a translatable UI framework with full **English** and **French** translations (including status messages, modes, checkboxes, tooltips, and tray menu) and placed a caption-free language dropdown in the top-right.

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
