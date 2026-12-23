# Application requirements

## Document Description

Tray Drive Size shows the free and used space on selected drives in the Windows notification area. In this document, the tray includes the notification area overflow. The tray context menu gives access to the Options window, the About window, the Exit command, and the option to open a drive in Windows Explorer.

See SWFN-100 for the test procedures and execution records.

## Structured Content

### 1 Application components

Section ID: SWFN-2-SEC-1

#### [SWFN-9] Application About window

The About window shows build information and a copyright notice. It has a link to the Edireq website. The user opens it from the context menu (SWFN-8).

##### [SWFN-10] Version in the About window

The About window must show the application version from the version header for the build.

##### [SWFN-11] Commit ID in the About window

The About window must show the source commit ID for the running build.

##### [SWFN-12] Copyright notice in the About window

The About window must show `Built with Edireq (c) 2026`.

##### [SWFN-14] Website link in the About window

If the user selects the website link in the About window, the application must open `https://edireq.com` in the default browser.

##### [SWFN-102] Save the About window position

When the About window closes, the application must save its screen position in the INI file.

##### [SWFN-104] Restore the About window position

When the About window opens, the application must use its saved position if the window fits in the display work area.

##### [SWFN-106] Keep the About window on screen

If the About window would extend outside the display work area at its saved position, the application must move it into view.

This rule also applies if the display changes while the window is open. If the full window does not fit, keep its title bar visible.

#### [SWFN-8] Application context menu

The context menu gives access to the Options window (SWFN-6), the About window (SWFN-9), and the Exit command. Open in Explorer is the default command for a drive icon. The Size explorer command opens the folder-size window for a selected drive.

##### [SWFN-16] No visible main window

The application must have no visible main window.

##### [SWFN-18] Context menu on each tray icon

If the user right-clicks an application tray icon, the application must show its context menu.

##### [SWFN-20] Access to the Options window

The application must open the Options window only if the user selects the Options command from the tray context menu.

##### [SWFN-21] Access to the About window

The application must open the About window only if the user selects the About command from the tray context menu.

##### [SWFN-23] Exit command

If the user selects Exit from the tray context menu, the application must stop.

##### [SWFN-24] Tray icons at exit

If the user selects Exit, the application must remove each of its tray icons before the process stops.

##### [SWFN-81] Location of the Exit command

The application must show the Exit command only in the tray context menu.

##### [SWFN-111] Open a drive in Explorer from the context menu

If the user selects Open in Explorer from a drive icon menu, the application must open that drive in Windows Explorer.

##### [SWFN-112] Open a drive in Explorer on double-click

If the user double-clicks a drive icon, the application must run its default Open in Explorer command.

##### [SWFN-113] Disable Open in Explorer with no selected drive

The Open in Explorer command must be unavailable on the icon for the state with no selected drives.

##### [SWFN-119] Size explorer command

The context menu for a drive icon must have a Size explorer command.

##### [SWFN-120] Open Size explorer at the drive root

If the user selects Size explorer, the application must open the Size explorer window at the root of that drive.

#### [SWFN-7] Application platform and build

These requirements specify the Windows platform, the build, and the permitted application dependencies.

**Open decisions**

- Specify the maximum release executable size in bytes. Identify the build configuration and the files to measure.
- Specify the maximum times for application startup and tray icon updates. Specify the test computer, Windows version, drive count, and workload.
- Specify the supported Windows releases after Windows 7.

##### [SWFN-26] Windows 7 compatibility

The x86 release executable must support the specified application functions on Windows 7 x86.

##### [SWFN-28] x86 executable

The build must make a native 32-bit x86 executable.

##### [SWFN-30] Windows APIs for operating system services

The application must use only Windows APIs for operating system services.

##### [SWFN-31] C source code

The build must compile all application source code as C.

##### [SWFN-33] Supplied C runtime library

The build must link the application with the supplied `libs/msvcrt.lib`.

##### [SWFN-133] Application icon for windows

Each application window must use the application icon from its resources.

##### [SWFN-134] Windows system font for window text

Each application window must use the Windows message font for its control text.

#### [SWFN-6] Application options

The Options window gives access to drive selection, indicator colors, the polling interval, automatic start, and drive letter display. The application core (SWFN-5) uses these settings. Automatic start occurs at Windows sign-in.

##### [SWFN-4] List drives that the application can monitor

The Options window must show one list entry for each lettered drive with valid space data.

##### [SWFN-3] Select drives to monitor

Each listed drive must have a control that changes only the selection of that drive.

##### [SWFN-35] Default drive selection

If there are no saved settings, the Options window must show no selected drives.

##### [SWFN-37] Free space color picker

The Options window must have a color picker for the free space color.

##### [SWFN-38] Used space color picker

The Options window must have a separate color picker for the used space color.

##### [SWFN-39] Color samples in Options

The Options window must show a color sample for each color setting.

##### [SWFN-40] Hexadecimal colors in Options

The Options window must show each color setting as a hexadecimal RGB value in `#RRGGBB` format.

##### [SWFN-41] Default free space color

If there are no saved settings, the free space setting must have the value `#00FF00`.

##### [SWFN-42] Default used space color

If there are no saved settings, the used space setting must have the value `#FF0000`.

##### [SWFN-44] Permitted polling interval values

The Options window must accept each whole number of seconds from 1 to 60 as a polling interval.

##### [SWFN-45] Invalid polling intervals

The Options window must keep the saved polling interval if the user tries to save an invalid value.

An invalid value is any input other than a whole number from 1 to 60.

##### [SWFN-46] Default polling interval

If there are no saved settings, the polling interval must be 1 second.

##### [SWFN-48] Automatic start checkbox

The Options window must have a checkbox for the automatic start setting.

##### [SWFN-49] Default automatic start

If there are no saved settings, the automatic start checkbox must have a check mark.

##### [SWFN-50] Start at sign-in when enabled

If automatic start is on, the application must start automatically at the user's next Windows sign-in.

##### [SWFN-51] Automatic start off

If automatic start is off, the application must stay stopped at the user's next Windows sign-in.

##### [SWFN-53] Restore the drive selection

If the application starts again, the Options window must show the saved drive selection for the listed drives.

##### [SWFN-82] Restore the free space color

If the application starts again, the Options window must show the saved free space color.

##### [SWFN-83] Restore the used space color

If the application starts again, the Options window must show the saved used space color.

##### [SWFN-84] Restore the polling interval

If the application starts again, the Options window must show the saved polling interval.

##### [SWFN-85] Restore automatic start

If the application starts again, the Options window must show the saved automatic start setting.

##### [SWFN-91] Exclude drives with no valid space data

The Options window must show no list entry for a drive that has no drive letter or no valid space data.

##### [SWFN-94] Drive letter checkbox

The Options window must have a checkbox with the label “Draw disk drive letter over icon”.

##### [SWFN-95] Default drive letter display

If there are no saved settings, the drive letter checkbox must have a check mark.

##### [SWFN-96] Drive icons with the drive letter off

If the drive letter checkbox is clear when the user saves Options, each drive icon must show no drive letter.

##### [SWFN-97] Restore the drive letter setting

If the application starts again, the Options window must show the saved drive letter setting.

##### [SWFN-98] INI file for Options settings

The application must save its Options settings to an INI file in the directory that contains its executable.

##### [SWFN-101] Save the Options window position

When the Options window closes, the application must save its screen position in the INI file.

##### [SWFN-103] Restore the Options window position

When the Options window opens, the application must use its saved position if the window fits in the display work area.

##### [SWFN-105] Keep the Options window on screen

If the Options window would extend outside the display work area at its saved position, the application must move it into view.

This rule also applies if the display changes while the window is open. If the full window does not fit, keep its title bar visible.

##### [SWFN-107] Drive letters in the INI file

The application must save the drive selection as uppercase drive letters in the INI file.

Use a comma between letters. For example, use `Drives=C,E` for drives C and E. Use an empty value if no drives are selected.

#### [SWFN-5] Application core

The application core reads drive space from Windows. It uses the Options settings (SWFN-6) to show drive space in the tray. The drive tooltip shows free and used space as whole percentages and amounts. The Size explorer lists files and folders, shows cached sizes, and refreshes them in the background.

Space data is valid only if Windows gives successful read results. Total capacity must be greater than zero. Total free bytes must be from zero to total capacity.

**Open decisions**

- Specify the permitted difference between scheduled and actual poll times. Specify the test workload.
- Decide if a future revision must support drives without a drive letter.

The fill levels, the rule for ties, and the indication for unavailable data are draft decisions.

**Windows references**

- GetDiskFreeSpaceExW
- Windows notification area
- Taskbar creation notification

##### [SWFN-55] Poll selected drives at the set interval

For each selected drive, the application must schedule one space read per polling interval in Options.

This schedule applies after the initial space read. The time between scheduled reads is the polling interval.

##### [SWFN-56] Exclude drives from periodic polling

The application must do no periodic space reads for drives that the user did not select.

##### [SWFN-57] Windows free space API

The application must use the `lpTotalNumberOfFreeBytes` output of `GetDiskFreeSpaceExW` as the total free bytes.

##### [SWFN-58] Percentage of used space

The application must calculate the used percentage with `100 × (total capacity − total free bytes) ÷ total capacity`.

Total capacity and total free bytes are the values for the same volume without user quota limits.

##### [SWFN-60] One tray icon with no selected drives

If no drives are selected, the application must show exactly one tray icon for that state.

##### [SWFN-61] Tray icon for each selected drive

The application must show exactly one tray icon for each selected drive.

##### [SWFN-62] No-selection icon during monitoring

If one or more drives are selected, the tray must have no icon for the state with no selected drives.

##### [SWFN-64] Restore tray icons after taskbar creation

If the application receives `TaskbarCreated`, it must restore its current set of tray icons.

##### [SWFN-66] Fourteen used space steps

The application must show the number of filled steps for the used space percentage.

There are 14 equal steps. Each step represents 100% ÷ 14. Use the nearest number of steps. If two numbers are equally near, use the higher number.

At 0%, no steps are filled. At 100%, all 14 steps are filled.

##### [SWFN-67] Icon update after a change in fill

If a successful space read gives a different fill level, the application must show that level on the drive icon.

##### [SWFN-69] Generate rectangular indicators during operation

The application must generate the rectangular drive indicators during operation.

##### [SWFN-70] Windows tray icon dimensions

The generated drive icons must have the Windows small-icon width and height for the tray.

##### [SWFN-71] Drive letter over the rectangular indicator

If the saved drive letter setting is on, the application must show the drive letter over its rectangular indicator.

##### [SWFN-72] Inverted outline on the drive letter

The application must use the RGB inverse of the drive letter color for its outline.

Each RGB component of the outline color is 255 minus the same component of the letter color.

##### [SWFN-73] Free space color in drive indicators

The application must use the free space color in Options for the unfilled area of each rectangular indicator.

##### [SWFN-75] Generate all fill levels for a drive

For each new drive icon set, the application must generate one image for each fill level from 0 through 14.

An icon set is for one drive letter, one icon size, one pair of colors, and one drive letter display setting.

##### [SWFN-76] Reuse cached drive indicators

The application must use a cached drive icon if the drive letter, fill level, icon size, colors, and letter display setting agree.

##### [SWFN-78] Unavailable drive space indicator

If a selected drive has no valid space data, the application must show `Drive space unavailable` in the tooltip for its tray icon.

##### [SWFN-79] Restore the rectangular indicator

If a selected drive supplies valid space data again, the application must show the rectangular indicator for the new data.

##### [SWFN-86] Resource for the no-selection icon

The application must use an icon from its resources for the state with no selected drives.

##### [SWFN-87] No-selection tooltip

If no drives are selected, the application must show `No drives selected` in the tooltip for the tray icon.

##### [SWFN-88] No tray icon for an unselected drive

The application must show no drive icon for a drive that the user did not select.

##### [SWFN-89] Used space color in drive indicators

The application must use the used space color in Options for the filled area of each rectangular indicator.

##### [SWFN-90] Drive letter when space data is unavailable

If the saved drive letter setting is on, the tray icon for unavailable space data must show its drive letter.

##### [SWFN-92] No fill indicator for unavailable space data

If a selected drive has no valid space data, its tray icon must show no rectangular fill indicator.

##### [SWFN-93] Clear the unavailable message after recovery

If a selected drive supplies valid space data again, the application must remove the unavailable message from the icon tooltip.

##### [SWFN-108] Rectangular fill area and transparent border

At 16 × 16 pixels, the drive icon must have a 14 × 14 pixel rectangular fill area with a one-pixel transparent border.

Scale the fill area and border with the Windows small-icon dimensions.

##### [SWFN-109] Fill direction for used space

The used space area must fill the rectangle from the bottom up.

##### [SWFN-115] Free space in the drive tooltip

If a drive has valid space data, its tray tooltip must show the free space percentage and amount. The tooltip must omit the drive letter.

##### [SWFN-116] Used space in the drive tooltip

If a drive has valid space data, its tray tooltip must show the used space percentage and amount. Show the used space on a separate line below the free space.

##### [SWFN-117] Whole percentages in the drive tooltip

The drive tooltip must show whole percentages. Round the used percentage to the nearest integer. Round a half upward. The free percentage is 100 minus the displayed used percentage.

##### [SWFN-118] Whole units for drive space amounts

The drive tooltip must show each amount in the largest applicable unit from B, KB, MB, GB, and TB. Use powers of 1000 bytes for the unit thresholds. For values below 1000 bytes, use B. Discard the fractional part.

##### [SWFN-121] Size explorer entries

The Size explorer window must list the immediate folders and files in the current folder.

##### [SWFN-122] File sizes in Size explorer

The Size explorer window must show the size in bytes of each file.

##### [SWFN-123] Folder sizes in Size explorer

The Size explorer window must show the total size of the files in each folder and its subfolders. Do not follow directory links.

##### [SWFN-124] Whole size units in Size explorer

The Size explorer must show sizes in whole B, KB, MB, GB, or TB with the same unit thresholds as the drive tooltip.

##### [SWFN-125] Open a folder in Size explorer

If the user selects a folder in Size explorer, the window must show the contents of that folder.

##### [SWFN-126] Open a folder in Size explorer on double-click

If the user double-clicks a folder in Size explorer, the window must show the contents of that folder. A single click must only select the row.

##### [SWFN-127] Open the parent folder in Size explorer

If the current folder is below the drive root, Size explorer must show an entry labeled `...`. A double-click on that entry must open the parent folder.

##### [SWFN-128] Refresh sizes in the background

Size explorer must read current sizes in the background when the user opens a folder.

##### [SWFN-129] Apply current results in Size explorer

When a background read supplies new results for the current folder, Size explorer must update the displayed list.

##### [SWFN-130] Indicate incomplete size data

If a read cannot determine a folder's full size, Size explorer must indicate that the size is incomplete.

##### [SWFN-132] Grid lines in Size explorer

The Size explorer list must show horizontal and vertical grid lines between cells.

##### [SWFN-136] Fit Size explorer columns to the window

The Size explorer list must fit all columns within the window width without a horizontal scrollbar. The list must permit vertical scrolling if its rows do not fit in the window.

Created with [Edireq](https://edireq.com).
