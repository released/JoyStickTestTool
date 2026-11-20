# JoyStickTestTool

Windows MFC tool for validating USB HID joystick/gamepad input reports.


## Current Scope

This project is **RX-focused**.

Features:
- HID scan and device selection
- Connect/Disconnect
- Continuous input report capture
- Raw RX payload grid (10 rows x 64 bytes)
- Row-level `Copy` button for each RX row (copies row hex to clipboard)
- Descriptor-based visualization:
  - `X/Y`
  - `Z/Rz`
  - `POV`
  - `Buttons 1-N` (dynamic)
- Right-side gamepad icon panel (vector draw, no image file dependency) with live state highlighting
- Descriptor field mapping (report ID, data index and size; raw bit offsets unavailable)
- `Show All HID` filter toggle
- `Auto reconnect`
- Optional RX log file with timestamp option

Not included in current UI:
- TX scheduler / TX command editor
- Handshake or Echo mode controls

## Build

Recommended:

```bat
scripts\build_release.bat
```

Alternative:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1
```

Both scripts build `Release|x64` and (unless explicitly skipped) launch:
- `build\JoyStickTestTool.exe`

For a build without launch: scripts\build_release.bat -NoRun.

App icon source:
- `src\res\hid.ico` (embedded as `IDI_APP_ICON`) controls the icon shown in File Explorer, taskbar, and window top-left corner.

## Quick Start

1. Run `scripts\build_release.bat`.
2. Wait for `build\JoyStickTestTool.exe` to auto-launch.
3. Click `Scan Device` if needed.
4. Select a device in the combo box.
5. Optional: toggle `Show All HID` if the target is filtered out.
6. Click `Connect`.
7. Move stick / POV / buttons and verify:
   - visualizer updates
   - RX grid updates
   - status bar `RX` and `JOY` update

## Device Selection Behavior (Important)

When disconnected, changing the combo selection will probe that device descriptor and update visual preview.

This means:
- button display count (`Buttons 1-N`) changes with selected device
- mapping table updates per selected device
- no connect click required for preview

Note:
- descriptor-driven joystick visualization is applied only to joystick/gamepad usage (`UsagePage 0x0001`, `Usage 0x0004/0x0005`)
- with `Show All HID` enabled, selecting non-joystick HID will not drive joystick button-count rendering

## UI Notes

- Default scan filter keeps only:
  - `UsagePage=0x0001`
  - `Usage=0x0004 (Joystick)` or `0x0005 (Gamepad)`
- `Show All HID` disables this filter.
- RX panel order:
  - Visualizer
  - Descriptor Field Mapping
  - Log/Clear controls
  - RX grid
- each RX row has a `Copy` button at the row end
- DeviceBar connection-status dot/text uses deduplicated updates and partial redraw during live input.

Visualizer notes:
- Left visualizer has a title row (`Joystick Visualizer`).
- Left and right visualizer panels are split by center line (about 50/50 width each) in normal window size.
- Left side keeps existing `X/Y`, `Z/Rz`, `POV`, `Buttons` sections.
- Left-side four sections use equal-width distribution.
- `Z/Rz` vertical bars show each value above its bar, centered to that bar.
- `Z/Rz` bar height is reduced so bars and labels stay fully inside the left titled panel.
- Right side shows `Gamepad Mapping` icon panel as the right half panel (very narrow width may fallback).
- Right-side `Gamepad Mapping` panel includes a checkbox `Swap DPad <-> L3`.
- Default checkbox state is checked: `X/Y -> UDLR`, `POV -> L3`.
- Unchecked state restores original mapping: `POV -> UDLR`, `X/Y -> L3`.
- Right panel uses vector icons without an external image file.
- RX visualizer repaints with double-buffering to reduce flicker during live input.
- Right icon panel uses larger stick rings/movement range for clearer analog travel.
- `SELECT` / `START` icon boxes are enlarged to keep labels readable.

Icon mapping details:
- D-pad operation highlights both POV circle and icon D-pad.
- Diagonal POV is shown as two directions active at the same time (for example `Up + Right`).
- Left stick operation highlights both X/Y box and icon left stick.
- Right stick operation highlights both Z/Rz bars and icon right stick.
- If `Swap DPad <-> L3` is checked, right icon panel uses `X/Y` to drive D-pad and uses `POV` to drive `L3`.
- ABXY icon layout uses common Xbox-style diamond (`Y` top, `A` bottom, `X` left, `B` right).
- Buttons highlight both button circles and icon controls:
  - B1=`X`, B2=`A`, B3=`B`, B4=`Y`
  - B5=`L1`, B6=`R1`, B7=`L2`, B8=`R2`
  - B9=`SELECT`, B10=`START`, B11=`L3`, B12=`R3`

## Input State And Limits

- Descriptor preview shows available controls without inventing samples. Unknown buttons use a `?` marker; unavailable axes and POV have no measured value.
- Fields become stale after one second without a matching successful sample. Different report IDs retain separate freshness.
- Empty or incomplete reports are rejected. Decode failures remain raw-only; byte-position guessing is not applied.
- The RX grid shows the latest ten frames and up to 64 payload bytes per frame. Missing cells stay blank; `Copy` includes only displayed received bytes.
- Larger supported reports show a truncation notice. Recording retains their complete payloads, up to 4096 bytes per report.
- Automatic reconnect requires the same HID path, VID/PID and usage. A different path requires manual selection and connection, even for the same model.
- Disconnect cancels the worker asynchronously and clears previous-session samples before another connection starts.

## Architecture

| Component | Responsibility |
| --- | --- |
| HID transport | Device handles, input reports and descriptor decoding |
| Sample/session model | Field validity, freshness, identity and bounded snapshots |
| Capture worker | Acquisition and recording, independent of window lifetime |
| MFC panels | Controls, snapshot presentation and vector drawing |
| Settings service | Compatible INI parsing and safe replacement |

## Logs

When `Save to log` is checked, file is created in exe directory:
- `YYYYMMDD_HHMMSS_PID_SERIAL_hid_rx.log`

- Each explicit recording enable permits up to 64 MiB and 64 files across automatic reconnects. An I/O failure or exhausted quota stops recording, shows the reason in `Err` and unchecks `Save to log`.
- Enabling `Save to log` again starts a fresh bounded quota; existing files are retained.
- Display eviction/rejection counters distinguish presentation limits from accepted input.
- File names include process and serial identifiers to prevent same-second overwrites.

Line format:
- no timestamp: `[RX] [..hex..]`
- with timestamp: `[HH:MM:SS.mmm] [RX] [..hex..]`

## Configuration

Main config file:
- `JoyStickTestTool.ini`

Saved settings:
- last selected device (`Path`, `VID`, `PID`, `PathHash`)
- `LogEnabled`
- `TimestampEnabled`

Note:
- Some legacy TX-related keys may still exist in INI for compatibility, but current UI does not expose TX features.

Settings are saved through a sibling staging file. Unknown keys are retained; an external newer edit or write failure preserves the previous file. A failed close-time save keeps the window open with an error; closing again exits without saving.

## Status Bar Behavior

- Pane text includes `Conn`, `Err`, `RX`, `JOY`.
- Width allocation prioritizes the rightmost `JOY` pane.
- If width is constrained, left panes are compressed first so `JOY:` trailing text is less likely to be clipped.


![image](docs/images/JoyStickTestTool.jpg)

For compiler cleanup, run `scripts/clean_mfc.bat`. EXE/INI/DLL files, data and logs
are retained.


Descriptor metadata follows [Microsoft HIDP_VALUE_CAPS](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/hidpi/ns-hidpi-_hidp_value_caps); its BitField describes HID main-item flags, not a byte offset.
