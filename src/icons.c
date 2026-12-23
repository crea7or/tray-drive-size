#include "icons.h"

/* Gray for icons that show no fill level: unavailable data and a pending first read. */
#define NO_LEVEL_GRAY RGB(91, 100, 110)

/* Five by seven pixel letters. The stroke is drawn before the letter. */
static const BYTE letters[DRIVE_COUNT][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
    {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,14}, {17,17,17,31,17,17,17},
    {14,4,4,4,4,4,14},     {7,2,2,2,18,18,12},
    {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
    {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30},  {31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
    {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},    {31,1,2,4,8,16,31}
};

SIZE TrayIconSize(void)
{
    typedef UINT (WINAPI *ReadDpi)(HWND);
    typedef int (WINAPI *ReadMetric)(int, UINT);
    HMODULE user = GetModuleHandleW(L"user32.dll");
    ReadDpi readDpi = (ReadDpi)(void *)GetProcAddress(user, "GetDpiForWindow");
    ReadMetric readMetric = (ReadMetric)(void *)GetProcAddress(user, "GetSystemMetricsForDpi");
    HWND taskbar = FindWindowW(L"Shell_TrayWnd", NULL);
    UINT dpi = readDpi && taskbar ? readDpi(taskbar) : 0;
    SIZE size;

    size.cx = dpi && readMetric ? readMetric(SM_CXSMICON, dpi) : GetSystemMetrics(SM_CXSMICON);
    size.cy = dpi && readMetric ? readMetric(SM_CYSMICON, dpi) : GetSystemMetrics(SM_CYSMICON);
    return size;
}

static DWORD OpaquePixel(COLORREF color)
{
    return 0xff000000u | ((DWORD)GetRValue(color) << 16) |
        ((DWORD)GetGValue(color) << 8) | GetBValue(color);
}

static void PaintLetter(DWORD *pixels, SIZE size, unsigned drive)
{
    int scale = max(1, min(size.cx / 11, size.cy / 11));
    int left = (size.cx - 5 * scale) / 2;
    int top = (size.cy - 7 * scale) / 2;
    const COLORREF ink = RGB(255, 255, 255);
    const COLORREF outline = ink ^ RGB(255, 255, 255);
    int pass;
    int row;
    int col;

    for (pass = 0; pass < 2; ++pass) {
        int stroke = pass ? 0 : scale;
        DWORD color = OpaquePixel(pass ? ink : outline);
        for (row = 0; row < 7; ++row) {
            for (col = 0; col < 5; ++col) {
                if (letters[drive][row] & (16u >> col)) {
                    int x;
                    int y;
                    for (y = max(0, top + row * scale - stroke);
                         y < min(size.cy, top + (row + 1) * scale + stroke); ++y)
                        for (x = max(0, left + col * scale - stroke);
                             x < min(size.cx, left + (col + 1) * scale + stroke); ++x)
                            pixels[y * size.cx + x] = color;
                }
            }
        }
    }
}

static HICON MakeDriveIcon(unsigned drive, SIZE size, int level, COLORREF freeColor,
                          COLORREF usedColor, BOOL drawDriveLetter)
{
    BITMAPINFO dib = {0};
    struct {
        BITMAPINFOHEADER header;
        RGBQUAD palette[2];
    } maskDib = {0};
    ICONINFO info = {0};
    DWORD *pixels = NULL;
    BYTE *mask = NULL;
    int maskStride = ((size.cx + 31) / 32) * 4;
    HICON icon = NULL;
    int x;
    int y;
    int borderX = max(1, MulDiv(size.cx, 1, 16));
    int borderY = max(1, MulDiv(size.cy, 1, 16));
    int filled = level < 0 ? 0 : MulDiv(size.cy - 2 * borderY, level, FILL_STEPS);

    if (size.cx < 8 || size.cy < 8)
        return NULL;
    dib.bmiHeader.biSize = sizeof(dib.bmiHeader);
    dib.bmiHeader.biWidth = size.cx;
    dib.bmiHeader.biHeight = -size.cy;
    dib.bmiHeader.biPlanes = 1;
    dib.bmiHeader.biBitCount = 32;
    info.hbmColor = CreateDIBSection(NULL, &dib, DIB_RGB_COLORS, (void **)&pixels, NULL, 0);
    maskDib.header = dib.bmiHeader;
    maskDib.header.biBitCount = 1;
    maskDib.palette[1].rgbBlue = 255;
    maskDib.palette[1].rgbGreen = 255;
    maskDib.palette[1].rgbRed = 255;
    info.hbmMask = CreateDIBSection(NULL, (const BITMAPINFO *)&maskDib, DIB_RGB_COLORS,
                                    (void **)&mask, NULL, 0);
    if (info.hbmColor && info.hbmMask) {
        ZeroMemory(pixels, (size_t)size.cx * size.cy * sizeof(*pixels));
        ZeroMemory(mask, (size_t)maskStride * size.cy);
        for (y = 0; y < size.cy; ++y) {
            for (x = 0; x < size.cx; ++x) {
                double dx = (2.0 * x + 1 - size.cx) / (size.cx - 1);
                double dy = (2.0 * y + 1 - size.cy) / (size.cy - 1);
                BOOL inside = x >= borderX && x < size.cx - borderX &&
                    y >= borderY && y < size.cy - borderY;
                if (level == ICON_UNAVAILABLE) {
                    if (fabs(dx) < 0.82 && fabs(dy) < 0.86)
                        pixels[y * size.cx + x] = OpaquePixel(NO_LEVEL_GRAY);
                } else if (level == ICON_PENDING) {
                    /* A hollow frame: the drive is selected but its first read is not back yet. */
                    if (inside && (x < 2 * borderX || x >= size.cx - 2 * borderX ||
                                   y < 2 * borderY || y >= size.cy - 2 * borderY))
                        pixels[y * size.cx + x] = OpaquePixel(NO_LEVEL_GRAY);
                } else if (inside) {
                    pixels[y * size.cx + x] = OpaquePixel(
                        y >= size.cy - borderY - filled ? usedColor : freeColor);
                }
            }
        }
        if (drawDriveLetter)
            PaintLetter(pixels, size, drive);
        for (y = 0; y < size.cy; ++y)
            for (x = 0; x < size.cx; ++x)
                if (!pixels[y * size.cx + x])
                    mask[y * maskStride + x / 8] |= (BYTE)(128u >> (x % 8));
        info.fIcon = TRUE;
        icon = CreateIconIndirect(&info);
    }
    DeleteObject(info.hbmColor);
    DeleteObject(info.hbmMask);
    return icon;
}

static void FreeIconSet(IconSet *set)
{
    unsigned level;
    for (level = 0; level < ARRAYSIZE(set->levels); ++level)
        if (set->levels[level])
            DestroyIcon(set->levels[level]);
    if (set->unavailable)
        DestroyIcon(set->unavailable);
    if (set->pending)
        DestroyIcon(set->pending);
    ZeroMemory(set, sizeof(*set));
}

IconSet *GetDriveIcons(IconCache *cache, unsigned drive, SIZE size,
                      COLORREF freeColor, COLORREF usedColor, BOOL drawDriveLetter)
{
    IconSet *sets = cache->sets[drive];
    IconSet fresh = {0};
    IconSet *slot;
    unsigned index;

    for (index = 0; index < ARRAYSIZE(cache->sets[0]); ++index) {
        slot = &sets[index];
        if (slot->width == size.cx && slot->height == size.cy &&
            slot->freeColor == freeColor && slot->usedColor == usedColor &&
            slot->drawDriveLetter == drawDriveLetter) {
            slot->lastUse = ++cache->useCount;
            return slot;
        }
    }
    for (index = 0; index < ARRAYSIZE(fresh.levels); ++index) {
        fresh.levels[index] = MakeDriveIcon(drive, size, (int)index, freeColor, usedColor, drawDriveLetter);
        if (!fresh.levels[index]) {
            FreeIconSet(&fresh);
            return NULL;
        }
    }
    fresh.unavailable = MakeDriveIcon(drive, size, ICON_UNAVAILABLE, freeColor, usedColor, drawDriveLetter);
    fresh.pending = MakeDriveIcon(drive, size, ICON_PENDING, freeColor, usedColor, drawDriveLetter);
    if (!fresh.unavailable || !fresh.pending) {
        FreeIconSet(&fresh);
        return NULL;
    }
    fresh.width = size.cx;
    fresh.height = size.cy;
    fresh.freeColor = freeColor;
    fresh.usedColor = usedColor;
    fresh.drawDriveLetter = drawDriveLetter;
    fresh.lastUse = ++cache->useCount;
    /* Replace the least recently used set for this drive. */
    slot = &sets[0];
    for (index = 1; index < ARRAYSIZE(cache->sets[0]); ++index)
        if (sets[index].lastUse < slot->lastUse)
            slot = &sets[index];
    FreeIconSet(slot);
    *slot = fresh;
    return slot;
}

void FreeDriveIcons(IconCache *cache)
{
    unsigned drive;
    unsigned index;
    for (drive = 0; drive < DRIVE_COUNT; ++drive)
        for (index = 0; index < ARRAYSIZE(cache->sets[0]); ++index)
            FreeIconSet(&cache->sets[drive][index]);
}
