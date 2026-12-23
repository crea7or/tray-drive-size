# Application verification

## Document Description

Test procedures for Application requirements (SWFN-2).

## Structured Content

### 1 Application About window

Section ID: SWFN-100-SEC-1

#### [SWFN-13] Build information in the About window

**Verifies:** SWFN-10, SWFN-11, SWFN-12

**Procedure**

1. Get the version header for the executable under test.
2. Get the source commit ID from its build record.
3. Open About from the tray context menu.
4. Read the version, commit ID, and copyright notice.

**Expected results**

- The version is the same as the version in the header.
- The commit ID is the same as the ID in the build record.
- The notice reads `Built with Edireq (c) 2026`.

#### [SWFN-15] Edireq website link

**Verifies:** SWFN-14

**Procedure**

1. Set a browser as the Windows default.
2. Open About from the tray context menu.
3. Select the website link.
4. Record the first URL that the browser receives.

**Expected results**

- The Windows default browser receives `https://edireq.com`.

### 2 Application context menu

Section ID: SWFN-100-SEC-2

#### [SWFN-17] Tray interface at start

**Verifies:** SWFN-16

**Procedure**

1. Start the application with no saved settings.
2. Examine the visible windows of the application.
3. Open Options from the tray context menu.
4. Select two drives.
5. Close Options.
6. Restart the application.
7. Examine the visible windows again.
8. Open About from the tray context menu.
9. Close About.

**Expected results**

- The application has no visible main window at either startup or when a dialog closes.
- Options and About are the only application windows that open during the test.

#### [SWFN-19] Context menu on all tray icons

**Verifies:** SWFN-18

**Procedure**

1. Start the application with no drives selected.
2. Right-click the no-selection icon.
3. Close the context menu.
4. Select two drives in Options.
5. Close Options.
6. Right-click each drive icon in turn.
7. Close the context menu after each check.

**Expected results**

- Each right-click opens the application context menu for that icon.

#### [SWFN-22] Options and About commands

**Verifies:** SWFN-20, SWFN-21

**Procedure**

1. Start the application with no drives selected.
2. Examine all visible windows of the application.
3. Click the tray icon with the left mouse button.
4. Double-click the same icon.
5. Select Options from the tray context menu.
6. Close Options without a change.
7. Select About from the tray context menu.
8. Close About.
9. Repeat the checks on each of two selected drive icons.
10. Examine the application commands that can open Options or About.

**Expected results**

- Startup, a left mouse click, and a double-click open neither window.
- Options opens only the Options window.
- About opens only the About window.
- The only application commands that open those windows are Options and About in the tray context menu.

#### [SWFN-25] Exit from the tray context menu

**Verifies:** SWFN-23, SWFN-24, SWFN-81

**Procedure**

1. Start the application with two selected drives.
2. Open Options.
3. Examine its commands.
4. Close Options.
5. Open About.
6. Examine its commands.
7. Close About.
8. Examine all other commands that the application gives to the user.
9. Record the tray icon IDs.
10. Trace the application's calls to `Shell_NotifyIcon` and the process exit.
11. Select Exit from the tray context menu.
12. Repeat the exit check with no drives selected.

**Expected results**

- Exit is available in the tray context menu only.
- The process stops after each selection of Exit.
- A successful `NIM_DELETE` call for each recorded icon occurs before the process stops.

#### [SWFN-114] Open the selected drive in Explorer

**Verifies:** SWFN-111, SWFN-112, SWFN-113

**Procedure**

1. Start the application with no drives selected.
2. Examine the tray context menu.
3. Double-click the no-selection icon.
4. Select two drives in Options.
5. Save Options.
6. Open the context menu for the first drive.
7. Select Open in Explorer.
8. Double-click the second drive icon.
9. Repeat with the two drives in reverse order.

**Expected results**

- Open in Explorer is unavailable on the no-selection icon. Double-clicking that icon opens no Explorer window.
- Open in Explorer is the default command in each drive icon menu.
- Each menu selection and double-click opens the root of the drive for that icon in Windows Explorer.

### 3 Application platform and build

Section ID: SWFN-100-SEC-3

#### [SWFN-27] Windows 7 operation

**Verifies:** SWFN-26

**Procedure**

1. Use a clean Windows 7 x86 system.
2. Start the x86 release executable.
3. Do the About and menu tests SWFN-13, SWFN-15, SWFN-17, SWFN-19, SWFN-22, and SWFN-25.
4. Do the Options tests SWFN-36, SWFN-43, SWFN-47, SWFN-52, and SWFN-54.
5. Do the drive and tray tests SWFN-59, SWFN-63, SWFN-65, SWFN-68, SWFN-74, SWFN-77, and SWFN-80.
6. Use a test build with the same Windows target for cases that need test inputs or tracing.

**Expected results**

- The x86 release starts on Windows 7 x86. All runtime cases meet their specified results on this system.
- Build and source inspections are separate checks.

#### [SWFN-29] Native x86 executable

**Verifies:** SWFN-28

**Procedure**

1. Examine the PE headers of the release executable.

**Expected results**

- The machine field is `IMAGE_FILE_MACHINE_I386`. The optional header has the PE32 format.

#### [SWFN-32] C source and Windows APIs

**Verifies:** SWFN-30, SWFN-31

**Procedure**

1. Examine the source file list and all compiler commands for the release build.
2. Examine the executable imports, linker map, and code that loads libraries during operation.
3. Identify each API that gives access to an operating system service.

**Expected results**

- The compiler processes all application source files as C.
- Each operating system service uses a Windows API.

#### [SWFN-34] Linker input for the C runtime

**Verifies:** SWFN-33

**Procedure**

1. Build the x86 release executable with linker tracing.
2. Find the full path of each `msvcrt.lib` input in the trace.

**Expected results**

- The linker uses `libs/msvcrt.lib` from the project. A file with the same name elsewhere does not satisfy this check.

#### [SWFN-135] Application window icons and system font

**Verifies:** SWFN-133, SWFN-134

**Procedure**

1. Open Options, About, and Size explorer.
2. Examine the window icons.
3. Read the current Windows message font.
4. Compare the font of the controls in each window with the Windows message font.

**Expected results**

- Each window uses the application icon.
- The controls in each window use the current Windows message font.

### 4 Application options

Section ID: SWFN-100-SEC-4

#### [SWFN-36] Drive list and selection

**Verifies:** SWFN-3, SWFN-35, SWFN-4, SWFN-91

**Procedure**

1. Use a fresh user profile.
2. Supply two lettered drives with valid space data and one lettered drive with no valid data.
3. Supply a volume without a drive letter.
4. Open Options from the context menu.
5. Record the list entries and the initial selection.
6. Select the first drive.
7. Select the second drive.
8. Clear the first drive.
9. Clear the second drive.

**Expected results**

- Each valid lettered drive appears once. The other two volumes do not appear.
- Initially, no drives are selected.
- Each listed drive has a separate selection control.
- The selection after each change is, in order, the first drive, both drives, the second drive, and no drives.

#### [SWFN-43] Color selection and display

**Verifies:** SWFN-37, SWFN-38, SWFN-39, SWFN-40, SWFN-41, SWFN-42

**Procedure**

1. Open Options with no saved settings.
2. Record the initial colors, samples, and text values.
3. Open the free space color picker.
4. Set the free space color to `#123456`.
5. Record both samples and text values.
6. Open the used space color picker.
7. Set the used space color to `#ABCDEF`.
8. Record both samples and text values again.

**Expected results**

- The initial free space color is `#00FF00`. The initial used space color is `#FF0000`.
- Each picker sets only its color. After the first change, the used space color is still `#FF0000`.
- The sample for each setting has the selected RGB color. Each text value has six hexadecimal digits after `#`.

#### [SWFN-47] Polling interval in Options

**Verifies:** SWFN-44, SWFN-45, SWFN-46

**Procedure**

1. Open Options with no saved settings.
2. Record the initial interval.
3. Save each whole number of seconds from 1 to 60 in turn.
4. Reopen Options after each save.
5. Check the saved value.
6. Use 60 seconds as the saved value for the invalid input checks.
7. Try to save each of these inputs in turn: `0`, `61`, `1.5`, `abc`, and no value.
8. Reopen Options after each attempt.

**Expected results**

- The initial interval is 1 second.
- Each whole number from 1 to 60 becomes the saved interval.
- Each invalid input is unavailable or cannot be saved. After each attempt, the saved value is still 60 seconds.

#### [SWFN-52] Automatic start at Windows sign-in

**Verifies:** SWFN-48, SWFN-49, SWFN-50, SWFN-51

**Procedure**

1. Start the application manually in a fresh Windows user profile.
2. Open Options.
3. Examine the automatic start checkbox.
4. Sign out of Windows.
5. Sign in with the same user account.
6. Check the process list after Windows completes its sign-in startup tasks.
7. Clear the automatic start checkbox in Options.
8. Save the setting.
9. Sign out of Windows.
10. Sign in with the same user account.
11. Check the process list after Windows completes its sign-in startup tasks.
12. Start the application manually.
13. Set automatic start on in Options.
14. Save the setting.
15. Sign out of Windows.
16. Sign in with the same user account.
17. Check the process list after Windows completes its sign-in startup tasks.

**Expected results**

- Automatic start has a checkbox. The checkbox has a check mark on first use.
- The application starts automatically on the first and third sign-ins.
- The application does not start automatically on the second sign-in.

#### [SWFN-54] Saved settings after restart

**Verifies:** SWFN-107, SWFN-53, SWFN-82, SWFN-83, SWFN-84, SWFN-85, SWFN-97, SWFN-98

**Procedure**

1. Use a test system with three valid lettered drives: C, D, and E.
2. Select C and E in Options.
3. Set free space to `#123456`.
4. Set used space to `#ABCDEF`.
5. Set the polling interval to 30 seconds.
6. Set automatic start off.
7. Clear the drive letter checkbox.
8. Save the settings.
9. Read the Options settings in the INI file next to the executable.
10. Exit the application.
11. Start the application again.
12. Open Options.
13. Clear both drive selections.
14. Save Options.
15. Read the drive selection in the INI file again.

**Expected results**

- Only C and E are selected.
- The free space color is `#123456`.
- The used space color is `#ABCDEF`.
- The polling interval is 30 seconds.
- The automatic start checkbox is clear.
- The INI file next to the executable contains the saved values for all six Options settings.
- The drive letter checkbox is clear.
- The drive selection is stored as `Drives=C,E`. After the second save, the drive selection value is empty.

#### [SWFN-99] Drive letter display setting

**Verifies:** SWFN-71, SWFN-90, SWFN-94, SWFN-95, SWFN-96

**Procedure**

1. Start with no saved settings.
2. Open Options.
3. Examine the label and state of the drive letter checkbox.
4. Select two drives.
5. Save Options.
6. Supply valid data for one drive and invalid data for the other.
7. Examine both icons after a poll.
8. Clear the drive letter checkbox.
9. Save Options.
10. Examine both icons.
11. Set the drive letter checkbox.
12. Save Options.
13. Examine both icons again.

**Expected results**

- The checkbox label is “Draw disk drive letter over icon”. The checkbox has a check mark on first use.
- Both drive icons show their letters initially.
- Both icons show no letter after the user saves Options with the checkbox clear.
- Both icons show their letters again after the user saves Options with the checkbox set.

#### [SWFN-110] Save and restore window positions

**Verifies:** SWFN-101, SWFN-102, SWFN-103, SWFN-104, SWFN-105, SWFN-106

**Procedure**

1. Open Options and move it to a distinct position.
2. Close Options with Cancel.
3. Open About and move it to a different position.
4. Close About.
5. Examine both positions in the INI file.
6. Exit the application.
7. Start the application.
8. Open both windows.
9. Reduce the display work area so both positions extend outside it.
10. Close both windows.
11. Put both saved positions outside the current display work area.
12. Open both windows again.

**Expected results**

- The INI file records the last position of each window separately, including after Cancel.
- Each window returns to its own saved position after restart if that position fits.
- An open window moves into view when the display work area changes.
- Each window opens in view if its saved position is outside the work area. If the full window cannot fit, its title bar stays visible.

### 5 Application core

Section ID: SWFN-100-SEC-5

#### [SWFN-59] Drive polling and free space data

**Verifies:** SWFN-55, SWFN-56, SWFN-57, SWFN-58

**Procedure**

1. Supply valid space data for drives C, D, and E.
2. Select C and D.
3. Use a test clock that can advance to each scheduled read.
4. Record the space API calls and the time of each call.
5. Repeat for polling intervals of 1, 2, and 60 seconds.
6. For each interval, complete the initial read before you start the clock check.
7. Advance the test clock through three intervals.
8. Dispatch each timer event at its scheduled time.
9. Record any calls before or between the scheduled times.
10. Supply 8 TiB of volume capacity and 2 TiB of total free space.
11. Repeat with a quota that changes both caller values.
12. Record the API output used and the calculated percentage for each case.

**Expected results**

- For interval P, exactly one periodic read occurs per selected drive at P, 2P, and 3P. No periodic read occurs between these times.
- No periodic read occurs for E. Reads for drive discovery are outside the periodic trace.
- The application uses `lpTotalNumberOfFreeBytes` as the total free bytes in each case.
- The calculation uses 8 TiB total and 2 TiB free in both cases. The result in each case is 75%.

#### [SWFN-63] Tray icons for drive selections

**Verifies:** SWFN-60, SWFN-61, SWFN-62, SWFN-86, SWFN-87, SWFN-88

**Procedure**

1. Supply valid space data for drives C, D, and E.
2. Start with no drives selected.
3. Record all application icons in the tray and its overflow area.
4. Compare the no-selection icon with the icon in the application resources.
5. Read its tooltip.
6. Select C in Options.
7. Select D.
8. Clear C.
9. Clear D.
10. Record the application icons after each change.

**Expected results**

- With no drives selected, exactly one application icon shows. It uses the application resource and its tooltip reads `No drives selected`.
- The sets of drive icons after the four changes are C only, C and D, D only, and no drives.
- Each selected drive has one icon. No unselected drive has an icon.
- The no-selection icon is absent during monitoring. It shows again when the last drive is clear.

#### [SWFN-65] Tray icon recovery after Explorer restart

**Verifies:** SWFN-64

**Procedure**

1. Start the application with no drives selected.
2. Record the process ID and the complete set of application tray icons.
3. Restart Windows Explorer.
4. Record the `TaskbarCreated` notification and the tray icons that the application adds.
5. Repeat the check with two drives selected.

**Expected results**

- The same process receives `TaskbarCreated` and restores the set from before the restart.
- The restored set has exactly one copy of each previous icon.

#### [SWFN-68] Rectangular fill levels and updates

**Verifies:** SWFN-109, SWFN-66, SWFN-67

**Setup**

Use 16 × 16 tray icons. Clear the drive letter checkbox. Save Options.

**Procedure**

1. Supply valid space data for a volume with a capacity of 2800 bytes.
2. Supply used byte counts from 0 to 2800 in steps of 200.
3. Examine the 14 × 14 area after each successful poll.
4. For each threshold from 100 to 2700 bytes in steps of 200, supply one byte below it.
5. Supply the threshold value.
6. Supply one byte above the threshold.
7. Change the used byte count from 400 to 2200.
8. Record the next successful poll and the icon update.

**Expected results**

- The first 15 samples show 0 through 14 filled rows in order. Filled rows start at the bottom.
- A sample below each threshold shows the lower level. A sample at or above the threshold shows the higher level.
- The last change updates the icon from 2 to 11 filled rows on the next successful poll.

#### [SWFN-74] Rectangular icon geometry and colors

**Verifies:** SWFN-108, SWFN-69, SWFN-70, SWFN-71, SWFN-72, SWFN-73, SWFN-89

**Procedure**

1. Use Windows small-icon dimensions of 16 × 16 pixels.
2. Select two drives with valid space data and an used space level between 0 and 14.
3. Clear the drive letter checkbox in Options.
4. Save Options.
5. Trace image generation in a new application process.
6. Examine the bitmap size, border, and colors.
7. Set the free space color to `#123456`.
8. Save Options.
9. Examine both areas after the next successful poll.
10. Set the used space color to `#ABCDEF`.
11. Save Options.
12. Examine both areas after the next successful poll.
13. Set the drive letter checkbox.
14. Save Options.
15. Examine the letter and its outline on both icons.
16. Repeat at 200% display scaling.

**Expected results**

- The process generates each icon at the Windows small-icon width and height.
- At 16 × 16 pixels, the fill area is 14 × 14 pixels. Each outer edge has a one-pixel transparent border.
- At the larger size, the fill area and border scale with the icon dimensions.
- A change to one color changes only its area. Used space fills from the bottom.
- Each icon shows the correct letter when the setting is on. Each outline RGB component is 255 minus the letter component.

#### [SWFN-77] Reuse of generated tray icons

**Verifies:** SWFN-75, SWFN-76

**Procedure**

1. Start with an empty icon cache.
2. Trace icon generation calls and cache lookups.
3. Select one drive.
4. Record the images in its initial set.
5. Change the same drive through two fill levels twice.
6. Select a second drive with the same space data.
7. Change one icon color.
8. Change the Windows small-icon size.
9. Change the drive letter display setting.

**Expected results**

- Each new set has one image for each level from 0 through 14.
- The application uses the same cached images when the drive returns to the same levels.
- A change to the drive letter, icon size, colors, or letter display setting does not return an image for the old values.

#### [SWFN-80] Unusable drive space data and recovery

**Verifies:** SWFN-78, SWFN-79, SWFN-90, SWFN-92, SWFN-93

**Setup**

Set the drive letter checkbox in Options. Save Options.

**Procedure**

1. Supply valid space data for two selected drives.
2. Record the fill level for each drive.
3. Force a failed space read for one drive.
4. Wait for the next poll.
5. Record both icons. Read the tooltip and drive letter for the affected drive.
6. Restore valid data.
7. Repeat the check with zero total capacity.
8. Restore valid data again.
9. Repeat the check with total free bytes greater than total capacity.
10. Supply valid data at a different fill level for the same drive.
11. Record the first successful poll and the resulting icon.

**Expected results**

- For each invalid sample, the tooltip reads `Drive space unavailable`. The icon shows the correct drive letter and has no rectangular indicator.
- The icon for the other drive keeps its indicator.
- The first successful read restores the affected indicator at the new level. The tooltip no longer gives the unavailable message.

#### [SWFN-131] Size explorer navigation, sizes, and refresh

**Verifies:** SWFN-119, SWFN-120, SWFN-121, SWFN-122, SWFN-123, SWFN-124, SWFN-125, SWFN-126, SWFN-127, SWFN-128, SWFN-129, SWFN-130, SWFN-132

**Procedure**

1. Prepare a drive with an ordinary file, a folder with nested files, and an unreadable folder.
2. Select Size explorer on the tray icon for that drive.
3. Examine the root entries and sizes.
4. Examine the grid lines. Single-click the folder with nested files. Then double-click that folder.
5. Double-click the `...` entry.
6. Change a file size in the folder.
7. Double-click the folder again.
8. Examine the list before and after the background read.

**Expected results**

- The window opens at the selected drive root and lists its immediate files and folders.
- File sizes show their data lengths. Folder sizes include files in subfolders. Amounts use the same whole units as the tray tooltip.
- A folder with incomplete size data has an indication.
- The list shows horizontal and vertical grid lines. A single click only selects a folder. A double-click opens it. Double-clicking the `...` entry opens the parent folder. The entry is absent at the drive root.
- The cached list appears on return to the folder. The background read replaces it with current results.

Created with [Edireq](https://edireq.com).
