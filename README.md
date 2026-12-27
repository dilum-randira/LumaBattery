# LumaBattery 0.2.0

An offline Windows 11 x64 battery dashboard with light and dark themes. Uses a Windows acrylic backdrop where available and a tinted fallback elsewhere.

## Try the preview

[Download Setup](https://github.com/dilum-randira/LumaBattery/releases/download/v0.2.0/LumaBattery-Setup.exe) · [Download Portable](https://github.com/dilum-randira/LumaBattery/releases/download/v0.2.0/LumaBattery-Portable.exe) · [SHA-256 checksums](https://github.com/dilum-randira/LumaBattery/releases/download/v0.2.0/SHA256SUMS.txt)

Choose Setup for a per-user installation or Portable to run directly. Quit an older version before updating. These unsigned builds use the Microsoft Visual C++ x64 runtime. Verify the checksums and scan before running.

## Everyday tools

- **Overview** separates current charge from estimated health. Health is full capacity divided by design capacity. The 80% comparison is descriptive, not a safety diagnosis. Runtime uses the driver's estimate or current discharge rate, which changes with workload. Press F5 to refresh or Right Arrow to change packs.
- **Trends** charts the latest 120 power samples while running (15-second intervals) and the first valid health reading on each of up to 30 recorded days. Positive watts mean charging. Unsupported sensors show Unavailable. Relative units cannot give absolute energy or power.
- **Tools** lets you set an 80%, 90% or 100% plug-in reminder and a separate 20% discharge alert. Notifications depend on Windows settings and only apply to the selected battery while running. Minimize to the notification area and click the icon to restore. Close exits. Reminders cannot stop charging.
- **Drain test** measures total laptop consumption. Unplug, start, maintain a consistent workload for at least five minutes, then finish. Avoid sleep and reconnecting. Average watts = energy loss (Wh) × 3600 / elapsed seconds. Short runs and coarse readings can be inaccurate. Results stay on screen for this session.
- **Export CSV** saves daily capacity records. Clear history removes the selected pack's local records. Recording resumes on the next timed refresh. Windows power settings opens the system settings page.

## Local data

Theme, alerts and daily history are kept in `HKCU\Software\LumaBattery` across restarts and uninstall. Pack grouping uses slot, model and design capacity. Identical replacement packs can share history. Live power samples are held in memory. No network client, telemetry, startup registration or background service.

## Build

Use an x64 Visual Studio developer prompt with Windows SDK and MSVC Rust. Run `cargo test` and `cargo build --release`. Package with Inno Setup 6 using `iscc setup.iss`. The smoke test uses synthetic values only in a hidden test window. Physical battery, notification and visual testing are still needed.
