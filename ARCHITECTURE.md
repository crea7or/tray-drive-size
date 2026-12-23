# Tray Drive Size architecture

The application is a native x86 Windows tray utility. A hidden Win32 window owns tray registrations and handles menu commands and dialog messages. Independent drive workers post readings to the window thread, which renders icons and updates the shell.

```mermaid
flowchart LR
    User[User] --> Shell[Windows notification area]
    Shell <--> App[Win32 window and dialogs]
    App <--> Settings[INI settings and sign-in registration]
    App <--> Poll[Polling scheduler and drive workers]
    Poll --> Storage[Windows storage APIs]
    App --> Icons[Icon renderer and cache]
```

## Runtime and data

- Options and About open centered on first use and keep separate screen positions in the INI file. The app constrains saved positions to the current display work area.
- The INI file beside the executable saves the selected drive letters, hexadecimal RGB colors, polling interval, automatic start setting, and letter visibility. The Windows Run entry registers automatic start for one executable. A different copy preserves that entry.
- Drive discovery is separate from periodic polling. Each selected drive has an independent worker. The scheduler skips a drive's interval if its previous read is still pending. Generation checks discard results from an earlier selection or schedule. The legacy quota query caches successful results for up to 30 seconds for an identifiable volume and reported capacity.
- The renderer produces 15 fill levels, from zero to 14 filled rows in the 16-pixel reference icon. A cache separates icon sets by drive letter, dimensions, colors, and the letter display setting. Unavailable readings use a separate image.
- The tray keeps a fallback menu if it cannot register any selected drive icon. Pending first reads have a distinct tooltip. The window restores registrations on `TaskbarCreated`, and Exit removes them before stopping the app.
- The PowerShell and Visual Studio build paths target Win32 and link the supplied `libs/msvcrt.lib`. About shows the version header and the checkout's full Git commit, with a modified marker for uncommitted changes.

## Application components

Source: Edireq Markdown export of Application requirements (SWFN-2), workspace TDS.

### Application About window (SWFN-9)

The About window shows build information and a copyright notice. It has a link to the Edireq website. The user opens it from the context menu (SWFN-8).

Requirement IDs: SWFN-10, SWFN-11, SWFN-12, SWFN-14, SWFN-102, SWFN-104, SWFN-106, SWFN-152.

### Application context menu (SWFN-8)

The context menu gives access to the Options window (SWFN-6), the About window (SWFN-9), and the Exit command. Open in Explorer is the default command for a drive icon.

Requirement IDs: SWFN-16, SWFN-18, SWFN-20, SWFN-21, SWFN-23, SWFN-24, SWFN-81, SWFN-111, SWFN-112, SWFN-113, SWFN-119, SWFN-120, SWFN-147.

### Application platform and build (SWFN-7)

These requirements specify the Windows platform, the build, and the permitted application dependencies.

**Open decisions**

- Specify the maximum release executable size in bytes. Identify the build configuration and the files to measure.
- Specify the maximum times for application startup and tray icon updates. Specify the test computer, Windows version, drive count, and workload.
- Specify the supported Windows releases after Windows 7.

Requirement IDs: SWFN-26, SWFN-28, SWFN-30, SWFN-31, SWFN-33, SWFN-133, SWFN-134, SWFN-148.

### Application options (SWFN-6)

The Options window gives access to drive selection, indicator colors, the polling interval, automatic start, and drive letter display. The application core (SWFN-5) uses these settings. Automatic start occurs at Windows sign-in.

Requirement IDs: SWFN-4, SWFN-3, SWFN-35, SWFN-37, SWFN-38, SWFN-39, SWFN-40, SWFN-41, SWFN-42, SWFN-44, SWFN-45, SWFN-46, SWFN-48, SWFN-49, SWFN-50, SWFN-51, SWFN-53, SWFN-82, SWFN-83, SWFN-84, SWFN-85, SWFN-91, SWFN-94, SWFN-95, SWFN-96, SWFN-97, SWFN-98, SWFN-101, SWFN-103, SWFN-105, SWFN-107, SWFN-149, SWFN-150, SWFN-151, SWFN-153.

### Application core (SWFN-5)

The application core reads drive space from Windows. It uses the Options settings (SWFN-6) to show drive space in the tray. The drive tooltip shows free and used space as whole percentages and amounts.

Space data is valid only if Windows gives successful read results. Total capacity must be greater than zero. Total free bytes must be from zero to total capacity.

**Open decisions**

- Specify the permitted difference between scheduled and actual poll times. Specify the test workload.
- Decide if a future revision must support drives without a drive letter.

The fill levels, the rule for ties, and the indication for unavailable data are draft decisions.

Requirement IDs: SWFN-55, SWFN-56, SWFN-57, SWFN-58, SWFN-60, SWFN-61, SWFN-62, SWFN-64, SWFN-66, SWFN-67, SWFN-69, SWFN-70, SWFN-71, SWFN-72, SWFN-73, SWFN-75, SWFN-76, SWFN-78, SWFN-79, SWFN-86, SWFN-87, SWFN-88, SWFN-89, SWFN-90, SWFN-92, SWFN-93, SWFN-108, SWFN-109, SWFN-115, SWFN-116, SWFN-117, SWFN-118, SWFN-121, SWFN-122, SWFN-123, SWFN-124, SWFN-125, SWFN-126, SWFN-127, SWFN-128, SWFN-129, SWFN-130, SWFN-132, SWFN-136, SWFN-137, SWFN-138, SWFN-139, SWFN-140, SWFN-141, SWFN-143, SWFN-144, SWFN-145, SWFN-146.

## Drive tooltip implementation

The polling worker supplies free and used byte counts in each valid reading. The window thread shows both amounts and whole percentages on separate lines in the drive tooltip. The tooltip omits the drive letter. Each amount uses the largest applicable unit from B through TB, in powers of 1000, with no fractional digits. The window thread compares formatted text after each poll so the tooltip can change when the indicator's fill level stays the same. Unavailable drives retain their existing message.

Requirements: SWFN-115, SWFN-116, SWFN-117, SWFN-118.

## Size explorer implementation

The drive menu opens a native Name and Size list at the selected drive root. The Name and Size list shows grid lines. Double-click a folder to open it or double-click `...` to open its parent. The window keeps up to 16 folder listings in memory. It shows cached data immediately on revisit, then a worker thread refreshes the current folder. When no cached result exists, the worker enumerates names and file sizes before calculating recursive folder totals. The scan skips directory links and marks incomplete totals. The window discards obsolete scan results after navigation.

Requirements: SWFN-119 through SWFN-130 and SWFN-132. Verification: SWFN-131.

Application windows use the app icon from the executable and the current Windows message font for controls. Requirements: SWFN-133 and SWFN-134. Verification: SWFN-135.

Created with [Edireq](https://edireq.com).
