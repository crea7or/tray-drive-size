# Tray Drive Size

Tray Drive Size is a real-world example of using [edireq.com](https://edireq.com) to manage software requirements and link them to tests for a lightweight Windows tray app.

See the exported [requirements](REQUIREMENTS.md) and [verification procedures](VERIFICATION.md) to follow the links from what the app must do to how it is tested.

Tray Drive Size shows free and allocated space for selected lettered drives in the Windows notification area. Right-click a tray icon to open Options, see the About window, or exit. Windows can put new icons in the notification area overflow.

On first start, no drives are selected. Automatic start at Windows sign-in is on by default. Use Options to select drives, set both indicator colors, change the polling interval, or turn automatic start off. Settings apply when you select **Save**.

The rectangular tray indicator fills from the bottom in 14 steps. `TrayDriveSize.ini` is stored beside the executable. The drive list uses letters such as `Drives=C,E`. Options and About remember their own positions and move into view when the display work area changes.

## Build

Open `TrayDriveSize.sln` in Visual Studio 2022 with the Desktop development with C++ workload and a Windows SDK installed. In Solution Explorer, double-click `src\tray.rc` or use **Open With → Resource Editor**. Select **Release | Win32** to build. The Visual Studio executable is written to `build\vs\Release\TrayDriveSize.exe`.

From the project folder, run:

```powershell
.\build.ps1 -Test
```

The build uses Git, Visual Studio C++ Build Tools with x86 support, and the Windows SDK. It creates `build\TrayDriveSize.exe`, a native x86 Windows executable with a Windows 7 subsystem target. The linker uses the supplied `libs\msvcrt.lib`. The About window displays the build version and the commit ID of the exact source snapshot in `build\provenance`.

The automated checks exercise fill boundaries, 64-bit space calculations, a live drive read, interval input, icon rendering and caching, hidden startup, and settings with an isolated sign-in registry subtree. The instrumented suite also checks dialog positions, including simulated display changes. The Edireq manual test definitions cover Explorer restart, Windows sign-in, and operation on Windows 7 x86.

## License

The project source is available under the [MIT License](LICENSE). The supplied Microsoft C runtime library is subject to its own license terms.
