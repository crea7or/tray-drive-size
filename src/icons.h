#ifndef TDS_ICONS_H
#define TDS_ICONS_H

#include "drive.h"

typedef struct {
    HICON levels[15];
    HICON unavailable;
    COLORREF freeColor;
    COLORREF allocatedColor;
    int width;
    int height;
    BOOL drawDriveLetter;
    ULONGLONG lastUse;
} IconSet;

typedef struct {
    IconSet sets[DRIVE_COUNT][2];
    ULONGLONG useCount;
} IconCache;

SIZE TrayIconSize(void);
IconSet *GetDriveIcons(IconCache *cache, unsigned drive, SIZE size,
                       COLORREF freeColor, COLORREF allocatedColor, BOOL drawDriveLetter);
void FreeDriveIcons(IconCache *cache);

#endif
