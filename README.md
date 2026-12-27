# LumaBattery

A small offline battery dashboard for Windows 11 x64. **0.1.0 developer preview.**

**Charge** tells you how full the battery is today. **Estimated health** compares its current full-charge capacity with its original design capacity. A laptop can show 100% charge and 80% health at the same time.

## Try the preview

Open the latest successful [Windows preview run](../../actions/workflows/windows.yml) and download the LumaBattery-Windows-x64 artifact while signed in. Extract the ZIP and choose one file.

- **LumaBattery-Portable.exe** runs directly.
- **LumaBattery-Setup.exe** installs for your Windows account. Remove it through Installed apps.

These builds are unsigned. Check the SHA-256 hashes and scan locally. Keep Windows protections enabled.

## Reading the dashboard

- Press **F5** to refresh or **Right Arrow** to switch batteries. The dashboard checks every 15 seconds when visible.
- Positive power means energy entering the battery. Negative means discharge. This is battery flow, not an individual app's power draw.
- Windows battery drivers supply all values. Unsupported fields display **Unavailable**. Zero cycle count is ambiguous and treated as unavailable. Relative-capacity devices do not show absolute energy or wattage.
- Full charge divided by design capacity gives estimated health. Calibration and firmware can affect it. Values above 100% are retained, with wear floored at zero.

## Privacy and limitations

No network client, telemetry, startup entry, history database or charging controls. The app reads battery devices and keeps the latest results in memory. Close the window to exit. The installer creates program files, a shortcut and an uninstall entry.

This preview needs physical laptop testing. It has no tray mode, notifications, history or report export yet.

## Build

Use a Visual Studio x64 developer prompt, Windows SDK and stable MSVC Rust. Run `cargo test`, then `cargo build --release`. Run `iscc setup.iss` with Inno Setup 6 to package the installer. Rust handles capacity calculations. The native C component uses Windows SetupAPI, battery queries and GDI. No third-party Rust crates are required.
