#ifndef TDS_ICONS_H
#define TDS_ICONS_H

#include "drive.h"

enum { ICON_UNAVAILABLE = -1, ICON_PENDING = -2, ICON_SETS_PER_DRIVE = 2 };

typedef struct {
    HICON levels[FILL_STEPS + 1];
    HICON unavailable;
    HICON pending;
    COLORREF freeColor;
    COLORREF usedColor;
    int width;
    int height;
    BOOL drawDriveLetter;
    ULONGLONG lastUse;
} IconSet;

typedef struct {
    IconSet sets[DRIVE_COUNT][ICON_SETS_PER_DRIVE];
    ULONGLONG useCount;
} IconCache;

SIZE TrayIconSize(void);
IconSet *GetDriveIcons(IconCache *cache, unsigned drive, SIZE size,
                       COLORREF freeColor, COLORREF usedColor, BOOL drawDriveLetter);
void FreeDriveIcons(IconCache *cache);

#endif
