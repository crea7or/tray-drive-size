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

##### [SWFN-11] Repository commit in the About window

The About window must show the full Git commit ID of the source checkout used for the build.

If the checkout has uncommitted changes, the build must append `(modified)` to the commit ID.

If the project folder is not the top folder of a Git checkout, the build must still succeed, and the About window must show `unknown (not a Git checkout)` in place of the commit ID.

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

##### [SWFN-152] Initial About window position

If there is no saved About position, the application must open About at the center of the display work area.

#### [SWFN-8] Application context menu

The context menu gives access to the Options window (SWFN-6), the About window (SWFN-9), and the Exit command. Open in Explorer is the default command for a drive icon. The Size explorer command opens the folder-size window for a selected drive.

##### [SWFN-16] No visible main window

The application must have no visible main window.

##### [SWFN-18] Context menu on each tray icon

If the user right-clicks an application tray icon, the application must show its context menu.

##### [SWFN-20] Open Options from the tray context menu

If the user selects Options from the tray context menu, the application must open the Options window. This is the only command that opens Options.

##### [SWFN-21] Open About from the tray context menu

If the user selects About from the tray context menu, the application must open the About window. This is the only command that opens About.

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

The context menu for a drive icon must have an enabled Size explorer command. The command must be unavailable on the no-selection icon.

##### [SWFN-120] Open Size explorer at the drive root

If the user selects Size explorer, the application must open the Size explorer window at the root of that drive.

##### [SWFN-147] Open a drive from the keyboard

If the user activates a selected drive icon with Enter, the application must run Open in Explorer for that drive.

Some Windows versions report one Enter key press twice. A second report for the same icon within the Windows double-click time must not open another Explorer window.

#### [SWFN-7] Application platform and build

These requirements specify the Windows platform, the build, and the permitted application dependencies.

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

##### [SWFN-148] One running instance per Windows session

If Tray Drive Size is already running in the Windows session, a second launch must stop without creating tray icons.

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

An invalid value is any input other than a whole number from 1 to 60. In that case the application must save no Options changes, keep the Options window open, and show a message that gives the valid range.

##### [SWFN-46] Default polling interval

If there are no saved settings, the polling interval must be 1 second.

##### [SWFN-48] Automatic start checkbox

The Options window must have a checkbox for the automatic start setting.

##### [SWFN-49] Default automatic start

If there are no saved settings, the automatic start checkbox must have a check mark.

##### [SWFN-50] Start at sign-in when enabled

Each time the application starts, it must register the current executable to start at Windows sign-in if automatic start is on and no Tray Drive Size Run entry exists, or the existing entry is stale (SWFN-149).

##### [SWFN-51] Automatic start off

If automatic start is off when the application starts or when the user saves Options, the application must remove the Windows sign-in entry for that executable, or a stale entry (SWFN-149), if it exists.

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

The user must run the application from a writable directory. If the directory is not writable, SWFN-150 applies.

##### [SWFN-101] Save the Options window position

When the Options window closes, the application must save its screen position in the INI file.

##### [SWFN-103] Restore the Options window position

When the Options window opens, the application must use its saved position if the window fits in the display work area.

##### [SWFN-105] Keep the Options window on screen

If the Options window would extend outside the display work area at its saved position, the application must move it into view.

This rule also applies if the display changes while the window is open. If the full window does not fit, keep its title bar visible.

##### [SWFN-107] Drive letters in the INI file

The application must save the drive selection as uppercase drive letters in the INI file.

Separate letters with commas. Use an empty value if no drives are selected. When the application reads the value, it must accept lowercase letters and spaces or tabs adjacent to the separators. It must also accept the previous decimal drive mask.

##### [SWFN-149] Preserve sign-in registration for another copy

The application must leave the Windows sign-in entry unchanged if it points to a different copy of Tray Drive Size.

An entry is stale if Windows reports that the executable it names does not exist. The application must treat a stale entry as its own. Keep the entry if the executable cannot be checked for another reason, such as a removable drive that is not connected.

##### [SWFN-150] Message if Options cannot be saved

If the application cannot save Options, it must show a message that identifies the writable application folder as a requirement.

##### [SWFN-151] Initial Options window position

If there is no saved Options position, the application must open Options at the center of the display work area.

##### [SWFN-153] RGB color values in the INI file

The application must save each color setting in the INI file as a hexadecimal RGB value in `#RRGGBB` format. It must also read the previous decimal color values.

#### [SWFN-5] Application core

The application core reads drive space from Windows. It uses the Options settings (SWFN-6) to show drive space in the tray. The drive tooltip shows free and used space as whole percentages and amounts. The Size explorer lists files and folders, shows cached sizes, and refreshes them in the background.

Space data is valid only if Windows gives successful read results. Total capacity must be greater than zero. Total free bytes must be from zero to total capacity.

**Windows references**

- GetDiskFreeSpaceExW
- Windows notification area
- Taskbar creation notification

##### [SWFN-55] Schedule drive polling at the set interval

The application must schedule the first space read when polling starts for a selected drive. It must schedule subsequent read opportunities at the interval in Options.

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

Exception: the application keeps the no-selection icon as the fallback menu while no selected drive icon is registered (SWFN-143).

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

If the saved drive letter setting is on and the drive has valid space data, the application must show the drive letter over its rectangular indicator.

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

If a completed space read for a selected drive fails or returns invalid data, its tray icon tooltip must show `Drive space unavailable`.

##### [SWFN-79] Restore the rectangular indicator

If a selected drive supplies valid space data again, the application must show the rectangular indicator for the new data.

##### [SWFN-86] Resource for the no-selection icon

The application must use an icon from its resources for the state with no selected drives.

##### [SWFN-87] No-selection tooltip

If no drives are selected, the application must show `No drives selected` in the tooltip for the tray icon.

##### [SWFN-88] No tray icon for an unselected drive

The application must show no drive icon for a drive that the user did not select.

Exception: the application can keep one previously registered drive icon as the menu until another icon registers (SWFN-143).

##### [SWFN-89] Used space color in drive indicators

The application must use the used space color in Options for the filled area of each rectangular indicator.

##### [SWFN-90] Drive letter when space data is unavailable

If the saved drive letter setting is on, the tray icon for unavailable space data must show its drive letter. The icon for a pending first read (SWFN-144) must also show its drive letter.

##### [SWFN-92] Badge for unavailable drive space

If a completed read gives no valid space data, the drive icon must show a gray badge without a fill level.

##### [SWFN-93] Clear the unavailable message after recovery

If a selected drive supplies valid space data again, the application must remove the unavailable message from the icon tooltip.

##### [SWFN-108] Rectangular fill area and transparent border

At 16 × 16 pixels, the drive icon must have a 14 × 14 pixel rectangular fill area with a one-pixel transparent border.

Scale the fill area and border with the Windows small-icon dimensions.

##### [SWFN-109] Fill direction for used space

The used space area must fill the rectangle from the bottom up.

##### [SWFN-115] Free space in the drive tooltip

If a drive has valid space data, its tray tooltip must show the free space percentage and amount on the first line. The tooltip must omit the drive letter.

##### [SWFN-116] Used space in the drive tooltip

If a drive has valid space data, its tray tooltip must show the used space percentage and amount on the second line.

##### [SWFN-117] Whole percentages in the drive tooltip

The drive tooltip must show whole percentages. Round the used percentage to the nearest integer. Round a half upward. The free percentage is 100 minus the displayed used percentage.

##### [SWFN-118] Whole units for drive space amounts

The drive tooltip must show each amount in the largest applicable unit from B, KB, MB, GB, and TB. Use powers of 1000 bytes for the unit thresholds. For values below 1000 bytes, use B. Discard the fractional part.

##### [SWFN-121] Size explorer entries

The Size explorer window must list the immediate folders and files in the current folder.

##### [SWFN-122] File sizes in Size explorer

The Size explorer window must show each file's data length in the units specified for Size explorer.

##### [SWFN-123] Folder sizes in Size explorer

The Size explorer window must show the sum of the data lengths of the files in each folder and its subfolders. Omit directory links from this calculation. Directory links are junctions, volume mount points, and symbolic links. Other reparse-point folders, such as cloud file placeholders, are ordinary folders.

A file with several hard links is counted once for each link.

##### [SWFN-124] Whole size units in Size explorer

The Size explorer must show sizes in whole B, KB, MB, GB, or TB with the same unit thresholds as the drive tooltip.

##### [SWFN-125] Open a folder in Size explorer on double-click

If the user double-clicks an ordinary folder row, Size explorer must open that folder. A single click on the row selects it.

##### [SWFN-126] Open the parent folder in Size explorer

If the current folder is below the drive root, Size explorer must show an entry labeled `...`. A double-click on that entry must open the parent folder. The entry is absent at the drive root.

##### [SWFN-127] Show cached sizes in Size explorer

If cached results exist for a folder, Size explorer must show them when the user revisits the folder, before the background read finishes.

##### [SWFN-128] Refresh sizes in the background

When the user opens or revisits a folder, Size explorer must read its current sizes in the background.

If the user closes the Size explorer window, the application must stop the background read. Keep the cached results.

##### [SWFN-129] Apply current results in Size explorer

When a successful background read supplies results for the folder still open in Size explorer, Size explorer must show those results in the list.

When the list is redrawn for the same folder, keep the selected entry and the scroll position.

##### [SWFN-130] Indicate incomplete size data

If a read cannot determine a folder's full size, Size explorer must mark its displayed size as incomplete. An omitted directory link is identified as a link.

A path longer than the Windows `MAX_PATH` limit of 260 characters cannot be read, so the folder that contains it is marked as incomplete.

##### [SWFN-132] Grid lines in Size explorer

The Size explorer list must show horizontal and vertical grid lines between cells.

##### [SWFN-136] Fit Size explorer columns to the window

The Size explorer list must fit all columns within the window width without a horizontal scrollbar. The list must permit vertical scrolling if its rows do not fit in the window.

##### [SWFN-137] Sort Size explorer by a column

Size explorer must sort by name when the user clicks Name and by byte count when the user clicks Size.

Initially, names are in ascending order. On a change to Name, use ascending order. On a change to Size, use descending order. Entries without a complete size stay below entries with a complete size.

##### [SWFN-138] Reverse the Size explorer sort order

If the user clicks the active sort column again, Size explorer must reverse the order of its sortable values. Keep the parent row and incomplete-size entries in their specified positions.

##### [SWFN-139] Keep the parent entry at the top

When Size explorer sorts the list, the parent entry labeled `...` must stay at the top.

##### [SWFN-140] Open folders from the Size explorer context menu

If the user selects Open from an ordinary folder or parent row context menu, Size explorer must open the same folder as a double-click on that row. Open is unavailable on file and directory link rows.

##### [SWFN-141] Open a Size explorer folder in Windows Explorer

If the user selects Open in Explorer from an ordinary folder or parent row context menu, the application must open the folder for that row in Windows Explorer. Open in Explorer is unavailable on file and directory link rows.

##### [SWFN-143] Keep a tray menu during icon registration

If Windows does not register any selected drive icon, the application must keep a tray icon that gives access to its context menu until at least one drive icon registers. This fallback is the no-selection icon with the tooltip `Setting up drive icons...`.

This also applies when the selection changes. If neither a selected drive icon nor the no-selection icon registers, keep one previously registered drive icon until another icon registers.

##### [SWFN-144] Icon and tooltip while the first space read is pending

Before the first space read completes for a selected drive, its tray icon tooltip must show `Reading drive space...`.

The icon must show a gray hollow frame, distinct from the unavailable badge (SWFN-92).

##### [SWFN-145] Poll each drive independently

A pending space read on one drive must not delay reads on another selected drive. If a read is still pending when its next interval occurs, skip that drive's interval.

##### [SWFN-146] Reuse Windows quota state for a short time

If Windows does not return quota-independent capacity directly, the application must reuse a successful quota state check for up to 30 seconds for the same identifiable volume and reported capacity.

Created with [Edireq](https://edireq.com).
