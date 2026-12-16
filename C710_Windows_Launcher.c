/*
 * C710_Windows.c
 * 100% Skin-Overridable Stylus-Precision 4:3 Desktop Launcher
 * Themes: Windows XP Luna / Windows 7 Aero / Windows 8 Metro / Windows 11 Fluent
 * Target: MiTAC Mio C710 DigiWalker (320x240 QVGA, Windows CE .NET 4.2 / Win32 GDI)
 * Toolchain: arm-mingw32ce-gcc -O2 -s -fno-exceptions -static-libgcc
 */

#include <windows.h>
#include <tchar.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCREEN_W          320
#define SCREEN_H          240
#define MAX_ITEMS         8
#define MAX_SUBITEMS      8
#define LABEL_LEN         48
#define SUB_LEN           64
#define PATH_LEN          260
#define ICON_NAME_LEN     48
#define FONT_NAME_LEN     32

#define MIN_TASKBAR_H     18
#define MAX_TASKBAR_H     28
#define DEFAULT_TASKBAR_H 21

#define TIMER_CLOCK_ID    1
#define TIMER_ANIM_ID     2

#define TRANSPARENT_KEY   RGB(255, 0, 255)

#ifndef _WIN32_WCE
#define SHCreateMenuBar(x) ((HWND)0)
#endif

#ifndef AC_SRC_OVER
#define AC_SRC_OVER 0x00
#endif

typedef BOOL (WINAPI *PFN_TRANSPARENTIMAGE)(
    HDC hdcDest, int nXDest, int nYDest, int nWidthDest, int nHeightDest,
    HDC hdcSrc, int nXSrc, int nYSrc, int nWidthSrc, int nHeightSrc,
    COLORREF crTransparent
);

typedef HBITMAP (WINAPI *PFN_SHLOADDIBITMAP)(LPCTSTR szFileName);

typedef enum {
    THEME_XP = 0,
    THEME_WIN7 = 1,
    THEME_WIN8 = 2,
    THEME_WIN11 = 3,
    THEME_ONEUI9 = 4,
    THEME_SIMS = 5,
    THEME_COUNT = 6
} ThemeId;

typedef enum {
    MODAL_NONE = 0,
    MODAL_THEME_PICKER = 1,
    MODAL_FILE_BROWSER = 2,
    MODAL_SYS_STATUS = 3,
    MODAL_APP_DRAWER = 4,
    MODAL_DISPLAY_SETTINGS = 5
} ModalType;

typedef struct {
    TCHAR label[LABEL_LEN];
    TCHAR target_path[PATH_LEN];
    int action_id;
} SubMenuEntry;

typedef struct {
    TCHAR label[LABEL_LEN];
    TCHAR subtitle[SUB_LEN];
    TCHAR target_path[PATH_LEN];
    TCHAR icon_name[ICON_NAME_LEN];
    COLORREF accent;
    SubMenuEntry subitems[MAX_SUBITEMS];
    int sub_count;
    int has_custom_subs;
} LauncherEntry;

typedef struct {
    LauncherEntry items[MAX_ITEMS];
    int count;
} ThemeCatalogData;

typedef struct {
    HBITMAP hWallpaper;
    HBITMAP hAvatar;
    HBITMAP hTaskbar;
    HBITMAP hStartBtn;
    HBITMAP hStartBtnActive;
    HBITMAP hMenuPanel;
    HBITMAP hWinTitlebar;
    HBITMAP hWinFrame;
    HBITMAP hBtnClose;
    HBITMAP hBtnMin;
    HBITMAP hBtnMax;
    HBITMAP hBtnNormal;
    HBITMAP hBtnPressed;
    HBITMAP hItemIcons[MAX_ITEMS];
    ThemeId loaded_theme;
} SkinAssetSet;

typedef struct {
    HMODULE hCoreDll;
    HMODULE hAygShellDll;
    PFN_TRANSPARENTIMAGE pfnTransparentImage;
    PFN_SHLOADDIBITMAP pfnSHLoadDIBitmap;
    int apis_resolved;
} DynamicApiTable;

typedef struct {
    ThemeId active_theme;
    int ui_scale_pct;      /* 85, 100, 125 */
    int taskbar_height;    /* 18..28 */
    int icon_size;         /* 16, 24, 32 */
    int font_pt;           /* base pt, e.g. 8 or 9 */
    TCHAR font_face[FONT_NAME_LEN];

    int menu_open;
    int submenu_open;
    int start_pressed;
    int selected_index;
    int sub_selected_index;
    int metro_scroll_x;
    int anim_phase;
    int ambient_step;
    int quality_level;
    int sims_moodlet, sound_enabled;
    TCHAR sims_avatar[MAX_PATH];
    BOOL (WINAPI *play_sound)(LPCTSTR, HMODULE, DWORD);
    TCHAR wallpaper[THEME_COUNT][MAX_PATH];
    int scene;
    int foreground;
    int last_minute;
    int suspended_for_child;
    HANDLE child_process;

    /* Draggable / closable / min-max themed window state */
    ModalType active_modal;
    RECT win_rect;
    RECT win_restore_rect;
    int win_maximized;
    int win_minimized;
    int dragging_win;
    POINT drag_offset;
    int modal_scroll;

    /* Backbuffer, cached fallback wallpaper, cached fonts, dynamic APIs, and theme skin handles */
    HBITMAP hBackBmp;
    HDC hBackDC;
    HBITMAP hFallbackWallBmp;
    ThemeId fallback_wall_theme;
    HFONT hUiFont;
    HFONT hUiFontBold;
    int cached_font_h;
    TCHAR cached_font_face[FONT_NAME_LEN];
    DynamicApiTable api;
    SkinAssetSet skin;

    int ini_loaded;
    TCHAR base_dir[MAX_PATH];
    ThemeCatalogData catalogs[THEME_COUNT];
    TCHAR last_status[128];
} LauncherState;

typedef struct {
    int col_w;
    int row_h;
    int cols;
    int rows;
    int start_x;
    int start_y;
    int work_top;
    int work_bottom;
} DesktopGridMetrics;

/* BAKED_ASSETS_HERE */

static void InitDynamicApis(DynamicApiTable *api) {
    if (!api || api->apis_resolved) return;
    ZeroMemory(api, sizeof(*api));

    api->hCoreDll = GetModuleHandle(_T("coredll.dll"));
    if (!api->hCoreDll) api->hCoreDll = LoadLibrary(_T("coredll.dll"));
    if (api->hCoreDll) {
#ifdef UNICODE
        api->pfnTransparentImage = (PFN_TRANSPARENTIMAGE)GetProcAddress(api->hCoreDll, _T("TransparentImage"));
#else
        api->pfnTransparentImage = (PFN_TRANSPARENTIMAGE)GetProcAddress(api->hCoreDll, "TransparentImage");
#endif
    }

    api->hAygShellDll = GetModuleHandle(_T("aygshell.dll"));
    if (!api->hAygShellDll) api->hAygShellDll = LoadLibrary(_T("aygshell.dll"));
    if (api->hAygShellDll) {
#ifdef UNICODE
        api->pfnSHLoadDIBitmap = (PFN_SHLOADDIBITMAP)GetProcAddress(api->hAygShellDll, _T("SHLoadDIBitmap"));
#else
        api->pfnSHLoadDIBitmap = (PFN_SHLOADDIBITMAP)GetProcAddress(api->hAygShellDll, "SHLoadDIBitmap");
#endif
    }

    api->apis_resolved = 1;
}

static void ReleaseDynamicApis(DynamicApiTable *api) {
    if (!api) return;
    if (api->hAygShellDll) {
        FreeLibrary(api->hAygShellDll);
        api->hAygShellDll = NULL;
    }
    api->pfnSHLoadDIBitmap = NULL;
    api->pfnTransparentImage = NULL;
    api->hCoreDll = NULL;
    api->apis_resolved = 0;
}

static const TCHAR *GetThemeFolderName(ThemeId t) {
    switch (t) {
        case THEME_XP:    return _T("XP");
        case THEME_WIN7:  return _T("Win7");
        case THEME_WIN8:  return _T("Win8");
        case THEME_WIN11: return _T("Win11");
        case THEME_SIMS: return _T("Sims");
        case THEME_ONEUI9: return _T("OneUI9");
        default:          return _T("XP");
    }
}

static const TCHAR *GetThemeDisplayName(ThemeId t) {
    switch (t) {
        case THEME_XP:    return _T("Windows XP");
        case THEME_WIN7:  return _T("Windows 7");
        case THEME_WIN8:  return _T("Windows 8");
        case THEME_WIN11: return _T("Windows 11");
        case THEME_SIMS: return _T("The Sims 4");
        case THEME_ONEUI9: return _T("One UI 9 Concept");
        default:          return _T("Windows XP");
    }
}

static void DeleteSafeBitmap(HBITMAP *phBmp) {
    if (phBmp && *phBmp) {
        DeleteObject(*phBmp);
        *phBmp = NULL;
    }
}

static void FreeThemeBitmaps(LauncherState *st) {
    int i;
    if (!st) return;
    DeleteSafeBitmap(&st->skin.hWallpaper);
    DeleteSafeBitmap(&st->skin.hAvatar);
    DeleteSafeBitmap(&st->skin.hTaskbar);
    DeleteSafeBitmap(&st->skin.hStartBtn);
    DeleteSafeBitmap(&st->skin.hStartBtnActive);
    DeleteSafeBitmap(&st->skin.hMenuPanel);
    DeleteSafeBitmap(&st->skin.hWinTitlebar);
    DeleteSafeBitmap(&st->skin.hWinFrame);
    DeleteSafeBitmap(&st->skin.hBtnClose);
    DeleteSafeBitmap(&st->skin.hBtnMin);
    DeleteSafeBitmap(&st->skin.hBtnMax);
    DeleteSafeBitmap(&st->skin.hBtnNormal);
    DeleteSafeBitmap(&st->skin.hBtnPressed);
    for (i = 0; i < MAX_ITEMS; ++i) {
        DeleteSafeBitmap(&st->skin.hItemIcons[i]);
    }
    DeleteSafeBitmap(&st->hFallbackWallBmp);
    st->fallback_wall_theme = (ThemeId)-1;
    st->skin.loaded_theme = (ThemeId)-1;
}

static void FreeCachedFonts(LauncherState *st) {
    if (!st) return;
    if (st->hUiFontBold && st->hUiFontBold != st->hUiFont && st->hUiFontBold != (HFONT)GetStockObject(SYSTEM_FONT)) DeleteObject(st->hUiFontBold);
    if (st->hUiFont && st->hUiFont != (HFONT)GetStockObject(SYSTEM_FONT)) DeleteObject(st->hUiFont);
    st->hUiFont = st->hUiFontBold = NULL;
    st->cached_font_h = 0;
    st->cached_font_face[0] = 0;
}

static int FileExistsT(const TCHAR *path) {
    DWORD attr;
    if (!path || !path[0]) return 0;
    attr = GetFileAttributes(path);
    return (attr != 0xFFFFFFFF && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

static HBITMAP LoadExternalBmpFile(LauncherState *st, const TCHAR *full_path) {
    HBITMAP hBmp = NULL;
    if (!st || !full_path || !full_path[0] || !FileExistsT(full_path)) {
        return NULL;
    }
    InitDynamicApis(&st->api);
    if (st->api.pfnSHLoadDIBitmap) {
        hBmp = st->api.pfnSHLoadDIBitmap(full_path);
    }
    if (!hBmp) {
#ifdef _WIN32_WCE
        hBmp = (HBITMAP)LoadImage(NULL, full_path, IMAGE_BITMAP, 0, 0, 0);
#else
        hBmp = (HBITMAP)LoadImage(NULL, full_path, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE);
#endif
    }
    return hBmp;
}

static int ResolveSkinBmpPath(const LauncherState *st, ThemeId theme, const TCHAR *rel_file,
                              TCHAR *out_path, size_t out_chars) {
    const TCHAR *tdir = GetThemeFolderName(theme);
    const TCHAR *roots[4];
    int r;

    out_path[0] = 0;
    roots[0] = st->base_dir;
    roots[1] = _T("\\SDMMC");
    roots[2] = _T("\\My Flash Disk");
    roots[3] = _T(".");

    for (r = 0; r < 4; ++r) {
        if (!roots[r] || !roots[r][0]) continue;
        if (r == 0 && !st->base_dir[0]) continue;
        if (_tcscmp(roots[r], _T(".")) == 0) {
            _sntprintf(out_path, out_chars - 1, _T("Themes\\%s\\%s"), tdir, rel_file);
        } else {
            _sntprintf(out_path, out_chars - 1, _T("%s\\Themes\\%s\\%s"), roots[r], tdir, rel_file);
        }
        out_path[out_chars - 1] = 0;
        if (FileExistsT(out_path)) return 1;
    }
    out_path[0] = 0;
    return 0;
}

static int ResolveAppIconBmpPath(const LauncherState *st, ThemeId theme, const TCHAR *icon_name,
                                 TCHAR *out_path, size_t out_chars) {
    const TCHAR *tdir = GetThemeFolderName(theme);
    const TCHAR *roots[4];
    TCHAR clean_name[ICON_NAME_LEN];
    int r;

    out_path[0] = 0;
    if (!icon_name || !icon_name[0]) return 0;

    _tcsncpy(clean_name, icon_name, ICON_NAME_LEN - 1);
    clean_name[ICON_NAME_LEN - 1] = 0;

    roots[0] = st->base_dir;
    roots[1] = _T("\\SDMMC");
    roots[2] = _T("\\My Flash Disk");
    roots[3] = _T(".");

    for (r = 0; r < 4; ++r) {
        if (!roots[r] || !roots[r][0]) continue;
        if (r == 0 && !st->base_dir[0]) continue;

        if (_tcscmp(roots[r], _T(".")) == 0) {
            _sntprintf(out_path, out_chars - 1, _T("Themes\\%s\\Icons\\%s.bmp"), tdir, clean_name);
        } else {
            _sntprintf(out_path, out_chars - 1, _T("%s\\Themes\\%s\\Icons\\%s.bmp"), roots[r], tdir, clean_name);
        }
        out_path[out_chars - 1] = 0;
        if (FileExistsT(out_path)) return 1;

        if (_tcscmp(roots[r], _T(".")) == 0) {
            _sntprintf(out_path, out_chars - 1, _T("Icons\\%s.bmp"), clean_name);
        } else {
            _sntprintf(out_path, out_chars - 1, _T("%s\\Icons\\%s.bmp"), roots[r], clean_name);
        }
        out_path[out_chars - 1] = 0;
        if (FileExistsT(out_path)) return 1;
    }

    out_path[0] = 0;
    return 0;
}

static const char *wall_keys[THEME_COUNT]={"xp_wallpaper","win7_wallpaper","win8_wallpaper","win11_wallpaper","oneui9_wallpaper","sims_wallpaper"};
static const int anim_ms[3]={500,100,50};
static const int particle_count[3]={6,16,30};
static int ValidWallpaper(const TCHAR *n) {
    size_t len=_tcslen(n);
    return len>=13 && len<MAX_PATH && !_tcsnicmp(n,_T("wallpaper"),9) &&
        !_tcsicmp(n+len-4,_T(".bmp")) && !_tcschr(n,_T('\\')) && !_tcschr(n,_T('/')) && !_tcschr(n,_T(':'));
}
static int SceneFor(ThemeId t,const TCHAR *name) {
    TCHAR n[MAX_PATH]; int i;
    for(i=0;name[i] && i<MAX_PATH-1;i++) { TCHAR c=name[i]; n[i]=(c>='A'&&c<='Z')?c+32:c; } n[i]=0;
    if(_tcsstr(n,_T("fireworks"))||_tcsstr(n,_T("night"))) return 1;
    if(_tcsstr(n,_T("beach"))||_tcsstr(n,_T("water"))) return 3;
    if(_tcsstr(n,_T("paris"))||_tcsstr(n,_T("house"))||_tcsstr(n,_T("garden"))) return 2;
    if(t==THEME_SIMS) {
        if(!_tcscmp(n,_T("wallpaper_alt2.bmp"))) return 1;
        if(!_tcscmp(n,_T("wallpaper.bmp"))||!_tcscmp(n,_T("wallpaper_alt1.bmp"))) return 2;
    }
    return 0;
}
static int CycleWallpaper(LauncherState *st,int dir) {
    const TCHAR *roots[4]={st->base_dir,_T("\\SDMMC"),_T("\\My Flash Disk"),_T(".")};
    TCHAR pattern[MAX_PATH], first[MAX_PATH], next[MAX_PATH], path[MAX_PATH];
    TCHAR *cur=st->wallpaper[st->active_theme]; int r;
    WIN32_FIND_DATA fd; HANDLE h; HBITMAP bmp;
    first[0]=next[0]=0;
    for(r=0;r<4;r++) {
        if(!roots[r][0]) continue;
        _sntprintf(pattern,MAX_PATH-1,_T("%s\\Themes\\%s\\wallpaper*.bmp"),roots[r],GetThemeFolderName(st->active_theme)); pattern[MAX_PATH-1]=0;
        h=FindFirstFile(pattern,&fd); if(h==INVALID_HANDLE_VALUE) continue;
        do {
            const TCHAR *n=fd.cFileName;
            if((fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||!ValidWallpaper(n)) continue;
            if(!first[0]||dir*_tcsicmp(n,first)<0) _tcscpy(first,n);
            if(dir*_tcsicmp(n,cur)>0 && (!next[0]||dir*_tcsicmp(n,next)<0)) _tcscpy(next,n);
        } while(FindNextFile(h,&fd)); FindClose(h);
        if(first[0]) break;
    }
    if(!next[0]) _tcscpy(next,first);
    if(!next[0]||!ResolveSkinBmpPath(st,st->active_theme,next,path,MAX_PATH)) return 0;
    bmp=LoadExternalBmpFile(st,path); if(!bmp) return 0;
    DeleteSafeBitmap(&st->skin.hWallpaper); st->skin.hWallpaper=bmp;
    _tcscpy(cur,next); st->scene=SceneFor(st->active_theme,cur); return 1;
}
static int ValidAvatar(const TCHAR *n) {
    size_t len=_tcslen(n);
    return len>=10 && len<MAX_PATH && !_tcsnicmp(n,_T("avatar"),6) && !_tcsicmp(n+len-4,_T(".bmp")) && !_tcschr(n,_T('\\')) && !_tcschr(n,_T('/')) && !_tcschr(n,_T(':'));
}
static const TCHAR *mood_names[]={_T("Flirty"),_T("Inspired"),_T("Confident"),_T("Playful"),_T("Energized")};
static const COLORREF mood_colors[]={RGB(176,45,91),RGB(0,116,132),RGB(42,73,180),RGB(112,60,172),RGB(0,115,75)};
static int ThemeSound(LauncherState *st,const TCHAR *file) {
    TCHAR path[MAX_PATH];
    if(st->sound_enabled && st->play_sound && ResolveSkinBmpPath(st,st->active_theme,file,path,MAX_PATH))
        return st->play_sound(path,NULL,0x00020003UL) != FALSE; /* FILENAME | ASYNC | NODEFAULT */
    return 0;
}
static void PlaySimsMoodletSound(LauncherState *st) {
    static const TCHAR *const files[] = {
        _T("Sounds\\mood_flirty.wav"),
        _T("Sounds\\mood_inspired.wav"),
        _T("Sounds\\mood_confident.wav"),
        _T("Sounds\\mood_playful.wav"),
        _T("Sounds\\mood_energized.wav")
    };
    int mood = st->sims_moodlet;
    if(st->active_theme != THEME_SIMS || !st->sound_enabled || !st->play_sound) return;
    if(mood >= 0 && mood < (int)(sizeof(files)/sizeof(files[0])) && ThemeSound(st,files[mood])) return;
    ThemeSound(st,_T("Sounds\\moodlet.wav"));
}
static void StopThemeSound(LauncherState *st) { if(st->play_sound) st->play_sound(NULL,NULL,0); }
static int CycleAvatar(LauncherState *st,int dir) {
    const TCHAR *roots[4]={st->base_dir,_T("\\SDMMC"),_T("\\My Flash Disk"),_T(".")};
    TCHAR pattern[MAX_PATH], first[MAX_PATH], next[MAX_PATH], path[MAX_PATH];
    TCHAR *cur=st->sims_avatar; int r;
    WIN32_FIND_DATA fd; HANDLE h; HBITMAP bmp;
    first[0]=next[0]=0;
    for(r=0;r<4;r++) {
        if(!roots[r][0]) continue;
        _sntprintf(pattern,MAX_PATH-1,_T("%s\\Themes\\%s\\avatar*.bmp"),roots[r],GetThemeFolderName(st->active_theme)); pattern[MAX_PATH-1]=0;
        h=FindFirstFile(pattern,&fd); if(h==INVALID_HANDLE_VALUE) continue;
        do {
            const TCHAR *n=fd.cFileName;
            if((fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||!ValidAvatar(n)) continue;
            if(!first[0]||dir*_tcsicmp(n,first)<0) _tcscpy(first,n);
            if(dir*_tcsicmp(n,cur)>0 && (!next[0]||dir*_tcsicmp(n,next)<0)) _tcscpy(next,n);
        } while(FindNextFile(h,&fd)); FindClose(h);
        if(first[0]) break;
    }
    if(!next[0]) _tcscpy(next,first);
    if(!next[0]||!ResolveSkinBmpPath(st,st->active_theme,next,path,MAX_PATH)) return 0;
    bmp=LoadExternalBmpFile(st,path); if(!bmp) return 0;
    DeleteSafeBitmap(&st->skin.hAvatar); st->skin.hAvatar=bmp;
    _tcscpy(cur,next); return 1;
}
static void EnsureThemeSkinLoaded(LauncherState *st, HDC hdc) {
    int count = 0, i;
    TCHAR path_buf[MAX_PATH];

    (void)hdc;
    if (!st) return;
    if (st->skin.loaded_theme == st->active_theme) return;

    FreeThemeBitmaps(st);

    if (ResolveSkinBmpPath(st, st->active_theme, st->wallpaper[st->active_theme], path_buf, MAX_PATH))
        st->skin.hWallpaper = LoadExternalBmpFile(st, path_buf);
    if (!st->skin.hWallpaper) {
        _tcscpy(st->wallpaper[st->active_theme],_T("wallpaper.bmp"));
        if (ResolveSkinBmpPath(st,st->active_theme,_T("wallpaper.bmp"),path_buf,MAX_PATH)) st->skin.hWallpaper=LoadExternalBmpFile(st,path_buf);
    }
    st->scene=st->skin.hWallpaper?SceneFor(st->active_theme,st->wallpaper[st->active_theme]):0;
    if (st->active_theme == THEME_SIMS && ResolveSkinBmpPath(st, st->active_theme, st->sims_avatar, path_buf, MAX_PATH))
        st->skin.hAvatar = LoadExternalBmpFile(st, path_buf);
    if(st->active_theme==THEME_SIMS && !st->skin.hAvatar) {
        if(ResolveSkinBmpPath(st,THEME_SIMS,_T("avatar.bmp"),path_buf,MAX_PATH)) st->skin.hAvatar=LoadExternalBmpFile(st,path_buf);
        if(st->skin.hAvatar) _tcscpy(st->sims_avatar,_T("avatar.bmp")); else CycleAvatar(st,1);
    }
    if (ResolveSkinBmpPath(st, st->active_theme, _T("taskbar.bmp"), path_buf, MAX_PATH))
        st->skin.hTaskbar = LoadExternalBmpFile(st, path_buf);
    if (ResolveSkinBmpPath(st, st->active_theme, _T("start_btn.bmp"), path_buf, MAX_PATH))
        st->skin.hStartBtn = LoadExternalBmpFile(st, path_buf);
    if (ResolveSkinBmpPath(st, st->active_theme, _T("start_btn_active.bmp"), path_buf, MAX_PATH))
        st->skin.hStartBtnActive = LoadExternalBmpFile(st, path_buf);
    if (ResolveSkinBmpPath(st, st->active_theme, _T("menu_panel.bmp"), path_buf, MAX_PATH))
        st->skin.hMenuPanel = LoadExternalBmpFile(st, path_buf);
    if (ResolveSkinBmpPath(st, st->active_theme, _T("win_titlebar.bmp"), path_buf, MAX_PATH))
        st->skin.hWinTitlebar = LoadExternalBmpFile(st, path_buf);
    if (ResolveSkinBmpPath(st, st->active_theme, _T("win_frame.bmp"), path_buf, MAX_PATH))
        st->skin.hWinFrame = LoadExternalBmpFile(st, path_buf);
    if (ResolveSkinBmpPath(st, st->active_theme, _T("btn_close.bmp"), path_buf, MAX_PATH))
        st->skin.hBtnClose = LoadExternalBmpFile(st, path_buf);
    if (ResolveSkinBmpPath(st, st->active_theme, _T("btn_min.bmp"), path_buf, MAX_PATH))
        st->skin.hBtnMin = LoadExternalBmpFile(st, path_buf);
    if (ResolveSkinBmpPath(st, st->active_theme, _T("btn_max.bmp"), path_buf, MAX_PATH))
        st->skin.hBtnMax = LoadExternalBmpFile(st, path_buf);
    if (ResolveSkinBmpPath(st, st->active_theme, _T("btn_normal.bmp"), path_buf, MAX_PATH))
        st->skin.hBtnNormal = LoadExternalBmpFile(st, path_buf);
    if (ResolveSkinBmpPath(st, st->active_theme, _T("btn_pressed.bmp"), path_buf, MAX_PATH))
        st->skin.hBtnPressed = LoadExternalBmpFile(st, path_buf);

    count = st->catalogs[st->active_theme].count;
    if (count > MAX_ITEMS) count = MAX_ITEMS;
    for (i = 0; i < count; ++i) {
        if (ResolveAppIconBmpPath(st, st->active_theme, st->catalogs[st->active_theme].items[i].icon_name, path_buf, MAX_PATH)) {
            st->skin.hItemIcons[i] = LoadExternalBmpFile(st, path_buf);
        }
    }

    st->skin.loaded_theme = st->active_theme;
}

static COLORREF LerpColor(COLORREF c1, COLORREF c2, int num, int den) {
    int r1, g1, b1, r2, g2, b2, r, g, b;
    if (den <= 0) return c1;
    if (num < 0) num = 0;
    if (num > den) num = den;
    r1 = GetRValue(c1); g1 = GetGValue(c1); b1 = GetBValue(c1);
    r2 = GetRValue(c2); g2 = GetGValue(c2); b2 = GetBValue(c2);
    r = r1 + ((r2 - r1) * num) / den;
    g = g1 + ((g2 - g1) * num) / den;
    b = b1 + ((b2 - b1) * num) / den;
    return RGB(r, g, b);
}

static void DrawMultiStopGradientRect(HDC hdc, int x, int y, int w, int h,
                                      COLORREF c_top, COLORREF c_mid, COLORREF c_bot,
                                      int vertical) {
    int i, span, mid;
    COLORREF old;
    RECT r;
    if (w <= 0 || h <= 0) return;
    if (c_top == c_mid && c_mid == c_bot) {
        old = SetBkColor(hdc, c_top); SetRect(&r, x, y, x+w, y+h);
        ExtTextOut(hdc, 0, 0, ETO_OPAQUE, &r, NULL, 0, NULL); SetBkColor(hdc, old); return;
    }
    span = vertical ? h : w;
    mid = span / 2;
    old = GetBkColor(hdc);
    for (i = 0; i < span; ++i) {
        COLORREF c = i < mid ? LerpColor(c_top, c_mid, i, mid) :
            LerpColor(c_mid, c_bot, i-mid, span-mid-1);
        SetBkColor(hdc, c);
        if (vertical) SetRect(&r,x,y+i,x+w,y+i+1);
        else SetRect(&r,x+i,y,x+i+1,y+h);
        ExtTextOut(hdc,0,0,ETO_OPAQUE,&r,NULL,0,NULL);
    }
    SetBkColor(hdc,old);
}

static void DrawBevelFrame(HDC hdc, int x, int y, int w, int h,
                           COLORREF hi, COLORREF lo, int sunken) {
    COLORREF tl = sunken ? lo : hi;
    COLORREF br = sunken ? hi : lo;
    HPEN p_tl = CreatePen(PS_SOLID, 1, tl);
    HPEN p_br = CreatePen(PS_SOLID, 1, br);
    HPEN old = (HPEN)SelectObject(hdc, p_tl);

    MoveToEx(hdc, x, y + h - 1, NULL);
    LineTo(hdc, x, y);
    LineTo(hdc, x + w - 1, y);

    SelectObject(hdc, p_br);
    MoveToEx(hdc, x + w - 1, y + 1);
    LineTo(hdc, x + w - 1, y + h - 1);
    LineTo(hdc, x, y + h - 1);

    SelectObject(hdc, old);
    DeleteObject(p_br);
    DeleteObject(p_tl);
}

static void DrawRealisticFallbackWallpaperDirect(HDC hdc, ThemeId theme) {
    if (theme == THEME_XP) {
        DrawMultiStopGradientRect(hdc, 0, 0, SCREEN_W, 148,
                                  RGB(24, 92, 214), RGB(84, 152, 240), RGB(166, 208, 252), 1);
        DrawMultiStopGradientRect(hdc, 0, 142, SCREEN_W, 44,
                                  RGB(110, 198, 62), RGB(68, 168, 36), RGB(44, 134, 24), 1);
        DrawMultiStopGradientRect(hdc, 0, 182, SCREEN_W, SCREEN_H - 182,
                                  RGB(56, 152, 32), RGB(34, 118, 22), RGB(22, 88, 18), 1);
    } else if (theme == THEME_WIN7) {
        DrawMultiStopGradientRect(hdc, 0, 0, SCREEN_W, 130,
                                  RGB(8, 22, 46), RGB(16, 56, 104), RGB(28, 112, 168), 1);
        DrawMultiStopGradientRect(hdc, 0, 118, SCREEN_W, 74,
                                  RGB(32, 168, 218), RGB(18, 92, 146), RGB(10, 34, 68), 1);
        DrawMultiStopGradientRect(hdc, 0, 190, SCREEN_W, SCREEN_H - 190,
                                  RGB(10, 28, 56), RGB(6, 16, 34), RGB(4, 10, 22), 1);
    } else if (theme == THEME_WIN8) {
        DrawMultiStopGradientRect(hdc, 0, 0, SCREEN_W, SCREEN_H,
                                  RGB(28, 14, 76), RGB(14, 62, 148), RGB(8, 28, 86), 0);
    } else {
        DrawMultiStopGradientRect(hdc, 0, 0, SCREEN_W, 125,
                                  RGB(18, 24, 42), RGB(36, 54, 96), RGB(68, 96, 168), 1);
        DrawMultiStopGradientRect(hdc, 0, 125, SCREEN_W, SCREEN_H - 125,
                                  RGB(26, 36, 62), RGB(16, 22, 38), RGB(11, 15, 28), 1);
    }
}

static void DrawCachedFallbackWallpaper(HDC hdc, LauncherState *st, ThemeId theme) {
    if (st && st->hBackDC) {
        if (!st->hFallbackWallBmp || st->fallback_wall_theme != theme) {
            DeleteSafeBitmap(&st->hFallbackWallBmp);
            st->hFallbackWallBmp = CreateCompatibleBitmap(hdc, SCREEN_W, SCREEN_H);
            if (st->hFallbackWallBmp) {
                HDC wDC = CreateCompatibleDC(hdc);
                if (wDC) {
                    HBITMAP oldW = (HBITMAP)SelectObject(wDC, st->hFallbackWallBmp);
                    DrawRealisticFallbackWallpaperDirect(wDC, theme);
                    SelectObject(wDC, oldW);
                    DeleteDC(wDC);
                    st->fallback_wall_theme = theme;
                }
            }
        }
        if (st->hFallbackWallBmp && st->fallback_wall_theme == theme) {
            HDC wDC = CreateCompatibleDC(hdc);
            if (wDC) {
                HBITMAP oldW = (HBITMAP)SelectObject(wDC, st->hFallbackWallBmp);
                BitBlt(hdc, 0, 0, SCREEN_W, SCREEN_H, wDC, 0, 0, SRCCOPY);
                SelectObject(wDC, oldW);
                DeleteDC(wDC);
                return;
            }
        }
    }
    DrawRealisticFallbackWallpaperDirect(hdc, theme);
}

static void DrawEllipsizedText(HDC hdc, int x, int y, int max_w, const TCHAR *text) {
    TCHAR buf[LABEL_LEN];
    SIZE sz;
    int len;

    if (!text || !text[0] || max_w <= 0) return;
    _tcsncpy(buf, text, LABEL_LEN - 1);
    buf[LABEL_LEN - 1] = 0;
    len = (int)_tcslen(buf);

    if (GetTextExtentPoint32(hdc, buf, len, &sz) && sz.cx <= max_w) {
        ExtTextOut(hdc, x, y, 0, NULL, buf, (UINT)len, NULL);
        return;
    }

    while (len > 1) {
        int keep = len - 1;
        if (keep > LABEL_LEN - 4) keep = LABEL_LEN - 4;
        buf[keep] = _T('.');
        buf[keep + 1] = _T('.');
        buf[keep + 2] = _T('.');
        buf[keep + 3] = 0;
        if (GetTextExtentPoint32(hdc, buf, keep + 3, &sz) && sz.cx <= max_w) {
            ExtTextOut(hdc, x, y, 0, NULL, buf, (UINT)(keep + 3), NULL);
            return;
        }
        len--;
    }

    if (GetTextExtentPoint32(hdc, _T("."), 1, &sz) && sz.cx <= max_w) {
        ExtTextOut(hdc, x, y, 0, NULL, _T("."), 1, NULL);
    }
}

static void DrawBitmapSkin(HDC hdc, LauncherState *st, HBITMAP hBmp,
                           int x, int y, int w, int h, int use_colorkey) {
    BITMAP bm;
    HDC memDC;
    HBITMAP oldBmp;
    BOOL used_trans = FALSE;

    if (!hBmp || w <= 0 || h <= 0) return;
    if (GetObject(hBmp, sizeof(BITMAP), &bm) != sizeof(BITMAP)) return;

    memDC = CreateCompatibleDC(hdc);
    if (!memDC) return;
    oldBmp = (HBITMAP)SelectObject(memDC, hBmp);

    if (use_colorkey) {
        if (st) InitDynamicApis(&st->api);
        if (st && st->api.pfnTransparentImage) {
            used_trans = st->api.pfnTransparentImage(
                hdc, x, y, w, h,
                memDC, 0, 0, bm.bmWidth, bm.bmHeight,
                TRANSPARENT_KEY
            );
        }
        if (!used_trans) {
            int dx, dy;
            for (dy=0; dy<h; ++dy) for (dx=0; dx<w; ++dx) {
                COLORREF c = GetPixel(memDC, dx*bm.bmWidth/w, dy*bm.bmHeight/h);
                if (c != CLR_INVALID && !(GetRValue(c)>=248 && GetGValue(c)<4 && GetBValue(c)>=248))
                    SetPixel(hdc,x+dx,y+dy,c);
            }
        }
    } else {
        if (bm.bmWidth == w && bm.bmHeight == h) {
            BitBlt(hdc, x, y, w, h, memDC, 0, 0, SRCCOPY);
        } else {
            StretchBlt(hdc, x, y, w, h, memDC, 0, 0, bm.bmWidth, bm.bmHeight, SRCCOPY);
        }
    }

    SelectObject(memDC, oldBmp);
    DeleteDC(memDC);
}

static void DrawFallbackIcon(HDC hdc, int x, int y, int sz, COLORREF accent, int idx) {
    int pad = (sz >= 24) ? 2 : 1;
    COLORREF hi = LerpColor(accent, RGB(255, 255, 255), 2, 5);
    COLORREF lo = LerpColor(accent, RGB(0, 0, 0), 2, 5);

    DrawMultiStopGradientRect(hdc, x + pad, y + pad, sz - pad * 2, sz - pad * 2,
                              hi, accent, lo, 1);
    DrawBevelFrame(hdc, x + pad, y + pad, sz - pad * 2, sz - pad * 2,
                   RGB(255, 255, 255), lo, 0);

    {
        HPEN pen = CreatePen(PS_SOLID, (sz >= 24) ? 2 : 1, RGB(255, 255, 255));
        HPEN old = (HPEN)SelectObject(hdc, pen);
        int cx = x + sz / 2;
        int cy = y + sz / 2;
        int r = (sz / 4) > 2 ? (sz / 4) : 2;
        int shape = idx % 5;

        if (shape == 0) {
            MoveToEx(hdc, cx - r, cy + r, NULL);
            LineTo(hdc, cx - r, cy - r);
            LineTo(hdc, cx + r, cy - r / 2);
            LineTo(hdc, cx - r, cy + 1);
        } else if (shape == 1) {
            Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
        } else if (shape == 2) {
            MoveToEx(hdc, cx - r, cy - r, NULL);
            LineTo(hdc, cx + r, cy + r);
            MoveToEx(hdc, cx + r, cy - r, NULL);
            LineTo(hdc, cx - r, cy + r);
        } else if (shape == 3) {
            MoveToEx(hdc, cx, cy - r, NULL);
            LineTo(hdc, cx + r, cy);
            LineTo(hdc, cx, cy + r);
            LineTo(hdc, cx - r, cy);
            LineTo(hdc, cx, cy - r);
        } else {
            Rectangle(hdc, cx - r, cy - r + 2, cx + r, cy + r);
        }
        SelectObject(hdc, old);
        DeleteObject(pen);
    }
}

static void DrawItemIcon(HDC hdc, LauncherState *st, int slot_idx, int x, int y, int sz, COLORREF fallback_col) {
    if (slot_idx >= 0 && slot_idx < MAX_ITEMS && st->skin.hItemIcons[slot_idx]) {
        DrawBitmapSkin(hdc, st, st->skin.hItemIcons[slot_idx], x, y, sz, sz, 1);
    } else {
        DrawFallbackIcon(hdc, x, y, sz, fallback_col, slot_idx);
    }
}

static void EnsureUiFonts(LauncherState *st, HDC hdc) {
    int scaled_pt;
    int log_h;
    int dpi_y;

    if (!st) return;
    scaled_pt = (st->font_pt * st->ui_scale_pct) / 100;
    if (scaled_pt < 7) scaled_pt = 7;
    if (scaled_pt > 12) scaled_pt = 12;

    dpi_y = GetDeviceCaps(hdc, LOGPIXELSY);
    if (dpi_y <= 0) dpi_y = 96;
    log_h = -MulDiv(scaled_pt, dpi_y, 72);

    if (st->hUiFont && st->hUiFontBold &&
        st->cached_font_h == log_h &&
        _tcscmp(st->cached_font_face, st->font_face) == 0) {
        return;
    }

    FreeCachedFonts(st);

    st->hUiFont = CreateFont(
        log_h, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, st->font_face
    );
    st->hUiFontBold = CreateFont(
        log_h, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, st->font_face
    );
    if (!st->hUiFont) st->hUiFont = (HFONT)GetStockObject(SYSTEM_FONT);
    if (!st->hUiFontBold) st->hUiFontBold = st->hUiFont;
    st->cached_font_h = log_h;
    _tcsncpy(st->cached_font_face, st->font_face, FONT_NAME_LEN - 1);
    st->cached_font_face[FONT_NAME_LEN - 1] = 0;
}

static int ClampTaskbarHeight(int h) {
    if (h < MIN_TASKBAR_H) return MIN_TASKBAR_H;
    if (h > MAX_TASKBAR_H) return MAX_TASKBAR_H;
    return h;
}

static int ClampUiScale(int pct) {
    if (pct <= 85) return 85;
    if (pct >= 125) return 125;
    return 100;
}

static int ClampIconSize(int sz) {
    if (sz <= 16) return 16;
    if (sz >= 32) return 32;
    return 24;
}

static void ComputeDesktopGrid(const LauncherState *st, DesktopGridMetrics *m) {
    int th = ClampTaskbarHeight(st->taskbar_height);
    int isz = ClampIconSize(st->icon_size);
    int pad_x = 4;
    int pad_y = 2;
    int label_h = (st->ui_scale_pct > 100) ? 12 : 10;
    int avail_w = SCREEN_W - pad_x * 2;
    int avail_h;

    ZeroMemory(m, sizeof(*m));
    m->work_top = 1;
    m->work_bottom = SCREEN_H - th;
    avail_h = m->work_bottom - m->work_top - pad_y;
    if (avail_h < 24) avail_h = 24;

    m->col_w = isz + ((st->ui_scale_pct * 48) / 100);
    if (m->col_w < 54) m->col_w = 54;
    if (m->col_w > 96) m->col_w = 96;

    m->row_h = isz + label_h + 4;
    if (m->row_h < 26) m->row_h = 26;

    m->cols = avail_w / m->col_w;
    if (m->cols < 1) m->cols = 1;
    if (m->cols > 4) m->cols = 4;

    m->rows = avail_h / m->row_h;
    if (m->rows < 1) m->rows = 1;

    if (m->rows * m->cols < MAX_ITEMS) {
        m->cols = 4;
        m->col_w = avail_w / m->cols;
    }

    m->col_w = avail_w / m->cols;
    m->start_x = pad_x;
    m->start_y = m->work_top + pad_y;
}

static void GetDesktopIconRect(const LauncherState *st, int index, RECT *out_cell, RECT *out_icon) {
    DesktopGridMetrics g;
    int r, c;
    ComputeDesktopGrid(st, &g);
    if (index < 0) index = 0;
    c = index % g.cols;
    r = index / g.cols;
    if (r >= g.rows) r = g.rows - 1;

    out_cell->left = g.start_x + c * g.col_w;
    out_cell->top = g.start_y + r * g.row_h;
    out_cell->right = out_cell->left + g.col_w - 2;
    out_cell->bottom = out_cell->top + g.row_h - 2;
    if (out_cell->bottom > g.work_bottom - 1) out_cell->bottom = g.work_bottom - 1;

    out_icon->left = out_cell->left + ((out_cell->right - out_cell->left - st->icon_size) / 2);
    out_icon->top = out_cell->top + 1;
    out_icon->right = out_icon->left + st->icon_size;
    out_icon->bottom = out_icon->top + st->icon_size;
    if (out_icon->bottom > out_cell->bottom) out_icon->bottom = out_cell->bottom;
}

static void AddDefaultSubItems(LauncherEntry *entry, int slot_idx) {
    if (!entry || entry->has_custom_subs) return;

    entry->sub_count = 0;
    if (slot_idx == 0) {
        _tcsncpy(entry->subitems[0].label, _T("Switch Theme"), LABEL_LEN - 1);
        entry->subitems[0].action_id = 1;
        _tcsncpy(entry->subitems[1].label, _T("Display & Scale"), LABEL_LEN - 1);
        entry->subitems[1].action_id = 2;
        _tcsncpy(entry->subitems[2].label, _T("App Drawer"), LABEL_LEN - 1);
        entry->subitems[2].action_id = 3;
        _tcsncpy(entry->subitems[3].label, _T("System & Battery"), LABEL_LEN - 1);
        entry->subitems[3].action_id = 5;
        entry->sub_count = 4;
    } else {
        TCHAR buf[LABEL_LEN];
        _sntprintf(buf, LABEL_LEN - 1, _T("Launch Slot %d EXE"), slot_idx + 1);
        buf[LABEL_LEN - 1] = 0;
        _tcsncpy(entry->subitems[0].label, buf, LABEL_LEN - 1);
        _tcsncpy(entry->subitems[0].target_path, entry->target_path, PATH_LEN - 1);
        entry->subitems[0].action_id = 0;
        _tcsncpy(entry->subitems[1].label, (slot_idx % 2 == 0) ? _T("System & Battery") : _T("Storage Browser"), LABEL_LEN - 1);
        entry->subitems[1].action_id = (slot_idx % 2 == 0) ? 5 : 4;
        entry->sub_count = 2;
    }
}

static void SetEntryDefaults(LauncherEntry *dst, const TCHAR *label, const TCHAR *subtitle,
                             const TCHAR *target_path, const TCHAR *icon_name, COLORREF accent) {
    ZeroMemory(dst, sizeof(*dst));
    if (label)       { _tcsncpy(dst->label, label, LABEL_LEN - 1); dst->label[LABEL_LEN - 1] = 0; }
    if (subtitle)    { _tcsncpy(dst->subtitle, subtitle, SUB_LEN - 1); dst->subtitle[SUB_LEN - 1] = 0; }
    if (target_path) { _tcsncpy(dst->target_path, target_path, PATH_LEN - 1); dst->target_path[PATH_LEN - 1] = 0; }
    if (icon_name)   { _tcsncpy(dst->icon_name, icon_name, ICON_NAME_LEN - 1); dst->icon_name[ICON_NAME_LEN - 1] = 0; }
    dst->accent = accent;
}

static void PopulateDefaultCatalog(ThemeId theme, ThemeCatalogData *out_cat) {
    int i;
    ZeroMemory(out_cat, sizeof(*out_cat));

    if (theme == THEME_XP) {
        SetEntryDefaults(&out_cat->items[0], _T("Start Menu"), _T("Luna 4:3 Shell"), NULL, _T("xp"), RGB(36, 98, 214));
        SetEntryDefaults(&out_cat->items[1], _T("CorePlayer"), _T("Media Slot 2"), _T("\\SDMMC\\CorePlayer\\PLAYER.EXE"), _T("gps"), RGB(42, 168, 82));
        SetEntryDefaults(&out_cat->items[2], _T("Games"), _T("Game Sub-Menu"), NULL, _T("games"), RGB(142, 68, 212));
        SetEntryDefaults(&out_cat->items[3], _T("Tools"), _T("Tool Sub-Menu"), NULL, _T("tools"), RGB(218, 138, 24));
        SetEntryDefaults(&out_cat->items[4], _T("Explorer"), _T("Device & SD"), _T("\\Windows\\explorer.exe"), _T("files"), RGB(58, 156, 238));
        SetEntryDefaults(&out_cat->items[5], _T("Slot 6"), _T("Custom Slot 6"), _T("\\SDMMC\\Programs\\App6\\App6.exe"), _T("tools"), RGB(32, 148, 196));
        SetEntryDefaults(&out_cat->items[6], _T("Slot 7"), _T("Custom Slot 7"), _T("\\SDMMC\\Programs\\App7\\App7.exe"), _T("games"), RGB(184, 72, 138));
        SetEntryDefaults(&out_cat->items[7], _T("Slot 8"), _T("Custom Slot 8"), _T("\\SDMMC\\Programs\\App8\\App8.exe"), _T("files"), RGB(92, 154, 56));
    } else if (theme == THEME_WIN7) {
        SetEntryDefaults(&out_cat->items[0], _T("Aero Orb"), _T("Aero Jump Shell"), NULL, _T("win7"), RGB(28, 156, 232));
        SetEntryDefaults(&out_cat->items[1], _T("CorePlayer"), _T("Media Slot 2"), _T("\\SDMMC\\CorePlayer\\PLAYER.EXE"), _T("gps"), RGB(24, 184, 152));
        SetEntryDefaults(&out_cat->items[2], _T("Games"), _T("Game Sub-Menu"), NULL, _T("games"), RGB(132, 92, 242));
        SetEntryDefaults(&out_cat->items[3], _T("Tools"), _T("Tool Sub-Menu"), NULL, _T("tools"), RGB(236, 156, 36));
        SetEntryDefaults(&out_cat->items[4], _T("Explorer"), _T("Device & SD"), _T("\\Windows\\explorer.exe"), _T("files"), RGB(58, 156, 238));
        SetEntryDefaults(&out_cat->items[5], _T("Slot 6"), _T("Custom Slot 6"), _T("\\SDMMC\\Programs\\App6\\App6.exe"), _T("tools"), RGB(44, 168, 212));
        SetEntryDefaults(&out_cat->items[6], _T("Slot 7"), _T("Custom Slot 7"), _T("\\SDMMC\\Programs\\App7\\App7.exe"), _T("games"), RGB(196, 88, 162));
        SetEntryDefaults(&out_cat->items[7], _T("Slot 8"), _T("Custom Slot 8"), _T("\\SDMMC\\Programs\\App8\\App8.exe"), _T("files"), RGB(72, 178, 128));
    } else if (theme == THEME_WIN8) {
        SetEntryDefaults(&out_cat->items[0], _T("Start Grid"), _T("Metro Live Tiles"), NULL, _T("win8"), RGB(0, 164, 228));
        SetEntryDefaults(&out_cat->items[1], _T("CorePlayer"), _T("Media Slot 2"), _T("\\SDMMC\\CorePlayer\\PLAYER.EXE"), _T("gps"), RGB(0, 175, 115));
        SetEntryDefaults(&out_cat->items[2], _T("Games"), _T("Game Sub-Menu"), NULL, _T("games"), RGB(125, 60, 215));
        SetEntryDefaults(&out_cat->items[3], _T("Tools"), _T("Tool Sub-Menu"), NULL, _T("tools"), RGB(215, 95, 25));
        SetEntryDefaults(&out_cat->items[4], _T("Explorer"), _T("Device & SD"), _T("\\Windows\\explorer.exe"), _T("files"), RGB(40, 130, 225));
        SetEntryDefaults(&out_cat->items[5], _T("Slot 6"), _T("Custom Slot 6"), _T("\\SDMMC\\Programs\\App6\\App6.exe"), _T("tools"), RGB(18, 145, 185));
        SetEntryDefaults(&out_cat->items[6], _T("Slot 7"), _T("Custom Slot 7"), _T("\\SDMMC\\Programs\\App7\\App7.exe"), _T("games"), RGB(165, 55, 145));
        SetEntryDefaults(&out_cat->items[7], _T("Slot 8"), _T("Custom Slot 8"), _T("\\SDMMC\\Programs\\App8\\App8.exe"), _T("files"), RGB(64, 158, 92));
    } else {
        SetEntryDefaults(&out_cat->items[0], _T("Fluent Dock"), _T("Fluent 4:3 Dock"), NULL, _T("win11"), RGB(76, 162, 255));
        SetEntryDefaults(&out_cat->items[1], _T("CorePlayer"), _T("Media Slot 2"), _T("\\SDMMC\\CorePlayer\\PLAYER.EXE"), _T("gps"), RGB(52, 204, 146));
        SetEntryDefaults(&out_cat->items[2], _T("Games"), _T("Game Sub-Menu"), NULL, _T("games"), RGB(168, 108, 255));
        SetEntryDefaults(&out_cat->items[3], _T("Tools"), _T("Tool Sub-Menu"), NULL, _T("tools"), RGB(248, 174, 52));
        SetEntryDefaults(&out_cat->items[4], _T("Explorer"), _T("Device & SD"), _T("\\Windows\\explorer.exe"), _T("files"), RGB(88, 178, 255));
        SetEntryDefaults(&out_cat->items[5], _T("Slot 6"), _T("Custom Slot 6"), _T("\\SDMMC\\Programs\\App6\\App6.exe"), _T("tools"), RGB(74, 192, 232));
        SetEntryDefaults(&out_cat->items[6], _T("Slot 7"), _T("Custom Slot 7"), _T("\\SDMMC\\Programs\\App7\\App7.exe"), _T("games"), RGB(218, 118, 188));
        SetEntryDefaults(&out_cat->items[7], _T("Slot 8"), _T("Custom Slot 8"), _T("\\SDMMC\\Programs\\App8\\App8.exe"), _T("files"), RGB(104, 206, 144));
    }

    if (theme == THEME_SIMS) {
        SetEntryDefaults(&out_cat->items[0], _T("Sims"), _T("Life & Play"), NULL, _T("sims"), RGB(40,190,85));
    }
    if (theme == THEME_ONEUI9) {
        SetEntryDefaults(&out_cat->items[0], _T("Apps"), _T("One UI"), NULL, _T("oneui9"), RGB(76,162,255));
    }
    out_cat->count = MAX_ITEMS;
    for (i = 0; i < MAX_ITEMS; ++i) {
        AddDefaultSubItems(&out_cat->items[i], i);
    }
}

static char *TrimAsciiInPlace(char *s) {
    char *end;
    if (!s) return s;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') ++s;
    if (*s == '\0') return s;
    end = s + strlen(s) - 1;
    while (end > s && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) {
        *end = '\0';
        --end;
    }
    return s;
}

static void ToLowerAsciiInPlace(char *s) {
    if (!s) return;
    for (; *s; ++s) {
        if (*s >= 'A' && *s <= 'Z') *s = (char)(*s - 'A' + 'a');
    }
}

static int ParseThemeNameAscii(const char *val, ThemeId *out_theme) {
    char buf[32];
    if (!val || !out_theme) return 0;
    strncpy(buf, val, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    TrimAsciiInPlace(buf);
    ToLowerAsciiInPlace(buf);

    if (strcmp(buf, "xp") == 0 || strcmp(buf, "0") == 0) { *out_theme = THEME_XP; return 1; }
    if (strcmp(buf, "win7") == 0 || strcmp(buf, "aero") == 0 || strcmp(buf, "7") == 0 || strcmp(buf, "1") == 0) { *out_theme = THEME_WIN7; return 1; }
    if (strcmp(buf, "win8") == 0 || strcmp(buf, "metro") == 0 || strcmp(buf, "8") == 0 || strcmp(buf, "2") == 0) { *out_theme = THEME_WIN8; return 1; }
    if (strcmp(buf, "win11") == 0 || strcmp(buf, "fluent") == 0 || strcmp(buf, "11") == 0 || strcmp(buf, "3") == 0) { *out_theme = THEME_WIN11; return 1; }
    if (strcmp(buf, "sims") == 0 || strcmp(buf, "5") == 0) { *out_theme = THEME_SIMS; return 1; }
    if (strcmp(buf, "oneui9") == 0 || strcmp(buf, "4") == 0) { *out_theme = THEME_ONEUI9; return 1; }
    return 0;
}

static int ParseColorAscii(const char *val, COLORREF *out_col) {
    char buf[64];
    unsigned int r = 0, g = 0, b = 0;
    if (!val || !out_col) return 0;
    strncpy(buf, val, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    TrimAsciiInPlace(buf);

    if (buf[0] == '#' && strlen(buf) == 7 && sscanf(buf + 1, "%2x%2x%2x", &r, &g, &b) == 3) {
        *out_col = RGB(r & 0xFF, g & 0xFF, b & 0xFF);
        return 1;
    }
    if (sscanf(buf, "%u , %u , %u", &r, &g, &b) == 3) {
        *out_col = RGB(r & 0xFF, g & 0xFF, b & 0xFF);
        return 1;
    }
    return 0;
}

static void CopyAsciiToTChar(TCHAR *dst, size_t dst_chars, const char *src) {
    if (!dst || dst_chars == 0) return;
    if (!src) { dst[0] = 0; return; }
#ifdef UNICODE
    MultiByteToWideChar(CP_ACP, 0, src, -1, dst, (int)dst_chars);
    dst[dst_chars - 1] = 0;
#else
    strncpy(dst, src, dst_chars - 1);
    dst[dst_chars - 1] = '\0';
#endif
}

static void ApplyKeyToCatalog(ThemeCatalogData *cat, const char *key_raw, const char *val_raw) {
    char key[64];
    char val[PATH_LEN];
    int slot = -1;
    const char *suffix = NULL;
    LauncherEntry *entry;

    if (!cat || !key_raw || !val_raw) return;
    strncpy(key, key_raw, sizeof(key) - 1); key[sizeof(key) - 1] = '\0';
    TrimAsciiInPlace(key); ToLowerAsciiInPlace(key);

    strncpy(val, val_raw, sizeof(val) - 1); val[sizeof(val) - 1] = '\0';
    TrimAsciiInPlace(val);

    if (strncmp(key, "item", 4) == 0 && key[4] >= '1' && key[4] <= ('0' + MAX_ITEMS) && key[5] == '_') {
        slot = key[4] - '1';
        suffix = key + 6;
    } else if (strncmp(key, "app", 3) == 0 && key[3] >= '1' && key[3] <= ('0' + MAX_ITEMS) && key[4] == '_') {
        slot = key[3] - '1';
        suffix = key + 5;
    } else {
        return;
    }

    if (slot < 0 || slot >= MAX_ITEMS) return;
    entry = &cat->items[slot];

    if (strncmp(suffix, "sub", 3) == 0 &&
        suffix[3] >= '1' && suffix[3] <= ('0' + MAX_SUBITEMS) &&
        suffix[4] == '_') {
        int sub_idx = suffix[3] - '1';
        const char *sub_field = suffix + 5;
        SubMenuEntry *sub;

        if (sub_idx < 0 || sub_idx >= MAX_SUBITEMS) return;

        if (!entry->has_custom_subs) {
            ZeroMemory(entry->subitems, sizeof(entry->subitems));
            entry->sub_count = 0;
            entry->has_custom_subs = 1;
        }

        sub = &entry->subitems[sub_idx];
        sub->action_id = 0;

        if (strcmp(sub_field, "label") == 0) {
            CopyAsciiToTChar(sub->label, LABEL_LEN, val);
            if (sub_idx + 1 > entry->sub_count) entry->sub_count = sub_idx + 1;
        } else if (strcmp(sub_field, "exe") == 0 || strcmp(sub_field, "path") == 0) {
            char low[32];
            strncpy(low, val, sizeof(low) - 1); low[sizeof(low) - 1] = '\0';
            ToLowerAsciiInPlace(low);
            if (val[0] == '\0' || strcmp(low, "none") == 0) sub->target_path[0] = 0;
            else CopyAsciiToTChar(sub->target_path, PATH_LEN, val);
            if (sub->label[0] == 0) {
                TCHAR fallback_lbl[LABEL_LEN];
                _sntprintf(fallback_lbl, LABEL_LEN - 1, _T("Sub %d"), sub_idx + 1);
                fallback_lbl[LABEL_LEN - 1] = 0;
                _tcsncpy(sub->label, fallback_lbl, LABEL_LEN - 1);
            }
            if (sub_idx + 1 > entry->sub_count) entry->sub_count = sub_idx + 1;
        }
        return;
    }

    if (strcmp(suffix, "label") == 0) {
        CopyAsciiToTChar(entry->label, LABEL_LEN, val);
    } else if (strcmp(suffix, "subtitle") == 0 || strcmp(suffix, "desc") == 0) {
        CopyAsciiToTChar(entry->subtitle, SUB_LEN, val);
    } else if (strcmp(suffix, "exe") == 0 || strcmp(suffix, "path") == 0) {
        char low[32];
        strncpy(low, val, sizeof(low) - 1); low[sizeof(low) - 1] = '\0';
        ToLowerAsciiInPlace(low);
        if (val[0] == '\0' || strcmp(low, "none") == 0) entry->target_path[0] = 0;
        else CopyAsciiToTChar(entry->target_path, PATH_LEN, val);
        if (!entry->has_custom_subs) AddDefaultSubItems(entry, slot);
    } else if (strcmp(suffix, "icon") == 0) {
        if (val[0] != '\0') CopyAsciiToTChar(entry->icon_name, ICON_NAME_LEN, val);
    } else if (strcmp(suffix, "color") == 0 || strcmp(suffix, "accent") == 0) {
        COLORREF col;
        if (ParseColorAscii(val, &col)) entry->accent = col;
    }
}

static void DetectBaseDirectory(LauncherState *st) {
    TCHAR exe_path[MAX_PATH];
    TCHAR *last_slash = NULL, *p;
    DWORD len;

    st->base_dir[0] = 0;
    len = GetModuleFileName(NULL, exe_path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return;

    for (p = exe_path; *p; ++p) {
        if (*p == _T('\\') || *p == _T('/')) last_slash = p;
    }
    if (last_slash) {
        *last_slash = 0;
        _tcsncpy(st->base_dir, exe_path, MAX_PATH - 1);
        st->base_dir[MAX_PATH - 1] = 0;
    }
}

static int ResolveIniPath(const LauncherState *st, TCHAR *out_path, size_t max_chars) {
    TCHAR cand[MAX_PATH];
    if (st->base_dir[0]) {
        _sntprintf(cand, max_chars - 1, _T("%s\\launcher.ini"), st->base_dir);
        cand[max_chars - 1] = 0;
        if (FileExistsT(cand)) {
            _tcsncpy(out_path, cand, max_chars - 1);
            out_path[max_chars - 1] = 0;
            return 1;
        }
    }
    if (FileExistsT(_T("\\SDMMC\\launcher.ini"))) {
        _tcsncpy(out_path, _T("\\SDMMC\\launcher.ini"), max_chars - 1);
        out_path[max_chars - 1] = 0;
        return 1;
    }
    if (FileExistsT(_T("\\My Flash Disk\\launcher.ini"))) {
        _tcsncpy(out_path, _T("\\My Flash Disk\\launcher.ini"), max_chars - 1);
        out_path[max_chars - 1] = 0;
        return 1;
    }
    if (st->base_dir[0]) {
        _sntprintf(out_path, max_chars - 1, _T("%s\\launcher.ini"), st->base_dir);
        out_path[max_chars - 1] = 0;
    } else {
        _tcsncpy(out_path, _T("launcher.ini"), max_chars - 1);
        out_path[max_chars - 1] = 0;
    }
    return 0;
}

static void WriteVisualSettings(FILE *f,LauncherState *st) {
    int i; char name[MAX_PATH*2];
    fprintf(f,"sims_moodlet = %d\r\nsound_enabled = %d\r\n",st->sims_moodlet,st->sound_enabled);
#ifdef UNICODE
    if(WideCharToMultiByte(CP_ACP,0,st->sims_avatar,-1,name,sizeof(name),NULL,NULL)) fprintf(f,"sims_avatar = %s\r\n",name);
#else
    fprintf(f,"sims_avatar = %s\r\n",st->sims_avatar);
#endif
    fprintf(f,"quality_level = %d\r\n",st->quality_level);
    for(i=0;i<THEME_COUNT;i++) {
#ifdef UNICODE
        if(!WideCharToMultiByte(CP_ACP,0,st->wallpaper[i],-1,name,sizeof(name),NULL,NULL)) continue;
#else
        strcpy(name,st->wallpaper[i]);
#endif
        fprintf(f,"%s = %s\r\n",wall_keys[i],name);
    }
}
static void SaveSettingsToIni(LauncherState *st) {
    TCHAR ini_tpath[MAX_PATH];
    char ini_path_a[MAX_PATH * 2];
    char font_a[FONT_NAME_LEN * 2];
    FILE *fp_in;
    FILE *fp_out;
    TCHAR tmp_tpath[MAX_PATH];
    char tmp_path_a[MAX_PATH * 2];
    char line[512];
    int in_settings = 0;
    int wrote_theme = 0, wrote_scale = 0, wrote_bar = 0, wrote_icon = 0;
    const char *theme_tag = (st->active_theme == THEME_XP) ? "xp" :
                            (st->active_theme == THEME_WIN7) ? "win7" :
                            (st->active_theme == THEME_WIN8) ? "win8" : (st->active_theme == THEME_SIMS ? "sims" : (st->active_theme == THEME_ONEUI9 ? "oneui9" : "win11"));

    ResolveIniPath(st, ini_tpath, MAX_PATH);
    _sntprintf(tmp_tpath, MAX_PATH - 1, _T("%s.tmp"), ini_tpath);
    tmp_tpath[MAX_PATH - 1] = 0;

#ifdef UNICODE
    WideCharToMultiByte(CP_ACP, 0, ini_tpath, -1, ini_path_a, sizeof(ini_path_a), NULL, NULL);
    WideCharToMultiByte(CP_ACP, 0, tmp_tpath, -1, tmp_path_a, sizeof(tmp_path_a), NULL, NULL);
    WideCharToMultiByte(CP_ACP, 0, st->font_face, -1, font_a, sizeof(font_a), NULL, NULL);
#else
    strncpy(ini_path_a, ini_tpath, sizeof(ini_path_a) - 1); ini_path_a[sizeof(ini_path_a) - 1] = '\0';
    strncpy(tmp_path_a, tmp_tpath, sizeof(tmp_path_a) - 1); tmp_path_a[sizeof(tmp_path_a) - 1] = '\0';
    strncpy(font_a, st->font_face, sizeof(font_a) - 1); font_a[sizeof(font_a) - 1] = '\0';
#endif

    fp_in = fopen(ini_path_a, "rb");
    fp_out = fopen(tmp_path_a, "wb");
    if (!fp_out) {
        if (fp_in) fclose(fp_in);
        return;
    }

    if (!fp_in) {
        fprintf(fp_out, "[settings]\r\ntheme = %s\r\nui_scale = %d\r\ntaskbar_height = %d\r\nicon_size = %d\r\nfont_name = %s\r\nfont_size = %d\r\n",
                theme_tag, st->ui_scale_pct, st->taskbar_height, st->icon_size, font_a, st->font_pt);
        WriteVisualSettings(fp_out,st);
        fclose(fp_out);
        DeleteFile(ini_tpath);
        MoveFile(tmp_tpath, ini_tpath);
        st->ini_loaded = 1;
        return;
    }

    while (fgets(line, sizeof(line), fp_in) != NULL) {
        char copy[512];
        char *s;
        strncpy(copy, line, sizeof(copy) - 1); copy[sizeof(copy) - 1] = '\0';
        s = TrimAsciiInPlace(copy);

        if (*s == '[') {
            char *cb = strchr(s, ']');
            if (in_settings) {
                if (!wrote_theme) { fprintf(fp_out, "theme = %s\r\n", theme_tag); wrote_theme = 1; }
                if (!wrote_scale) { fprintf(fp_out, "ui_scale = %d\r\n", st->ui_scale_pct); wrote_scale = 1; }
                if (!wrote_bar)   { fprintf(fp_out, "taskbar_height = %d\r\n", st->taskbar_height); wrote_bar = 1; }
                if (!wrote_icon)  { fprintf(fp_out, "icon_size = %d\r\n", st->icon_size); wrote_icon = 1; }
                WriteVisualSettings(fp_out,st);
                in_settings = 0;
            }
            if (cb) {
                char sec[32];
                *cb = '\0';
                strncpy(sec, s + 1, sizeof(sec) - 1); sec[sizeof(sec) - 1] = '\0';
                TrimAsciiInPlace(sec); ToLowerAsciiInPlace(sec);
                if (strcmp(sec, "settings") == 0) in_settings = 1;
            }
            fputs(line, fp_out);
            continue;
        }

        if (in_settings && *s != '\0' && *s != ';' && *s != '#') {
            char *eq = strchr(s, '=');
            if (eq) {
                char k[64];
                *eq = '\0';
                strncpy(k, s, sizeof(k) - 1); k[sizeof(k) - 1] = '\0';
                TrimAsciiInPlace(k); ToLowerAsciiInPlace(k);
                { int i; for(i=0;i<THEME_COUNT;i++) if(!strcmp(k,wall_keys[i])) break; if(i<THEME_COUNT || !strcmp(k,"quality_level") || !strcmp(k,"sims_moodlet") || !strcmp(k,"sims_avatar") || !strcmp(k,"sound_enabled")) continue; }
                if (strcmp(k, "theme") == 0) {
                    fprintf(fp_out, "theme = %s\r\n", theme_tag); wrote_theme = 1; continue;
                }
                if (strcmp(k, "ui_scale") == 0) {
                    fprintf(fp_out, "ui_scale = %d\r\n", st->ui_scale_pct); wrote_scale = 1; continue;
                }
                if (strcmp(k, "taskbar_height") == 0) {
                    fprintf(fp_out, "taskbar_height = %d\r\n", st->taskbar_height); wrote_bar = 1; continue;
                }
                if (strcmp(k, "icon_size") == 0) {
                    fprintf(fp_out, "icon_size = %d\r\n", st->icon_size); wrote_icon = 1; continue;
                }
            }
        }
        fputs(line, fp_out);
    }

    if (in_settings) {
        WriteVisualSettings(fp_out,st);
        if (!wrote_theme) fprintf(fp_out, "theme = %s\r\n", theme_tag);
        if (!wrote_scale) fprintf(fp_out, "ui_scale = %d\r\n", st->ui_scale_pct);
        if (!wrote_bar)   fprintf(fp_out, "taskbar_height = %d\r\n", st->taskbar_height);
        if (!wrote_icon)  fprintf(fp_out, "icon_size = %d\r\n", st->icon_size);
    }

    fclose(fp_in);
    fclose(fp_out);
    DeleteFile(ini_tpath);
    MoveFile(tmp_tpath, ini_tpath);
}

static void LoadLauncherIniIfPresent(LauncherState *st) {
    TCHAR ini_tpath[MAX_PATH];
    char ini_path_a[MAX_PATH * 2];
    FILE *fp;
    char line[512];
    int section_mode = -1;
    int found_any = 0;
    int t;

    st->quality_level=1; st->sound_enabled=1; st->sims_moodlet=0; _tcscpy(st->sims_avatar,_T("avatar_alex.bmp"));
    for(t=0;t<THEME_COUNT;t++) _tcscpy(st->wallpaper[t],_T("wallpaper.bmp"));
    st->active_theme = THEME_XP;
    st->ui_scale_pct = 100;
    st->taskbar_height = DEFAULT_TASKBAR_H;
    st->icon_size = 24;
    st->font_pt = 8;
    _tcsncpy(st->font_face, _T("Tahoma"), FONT_NAME_LEN - 1);
    st->font_face[FONT_NAME_LEN - 1] = 0;

    for (t = 0; t < THEME_COUNT; ++t) {
        PopulateDefaultCatalog((ThemeId)t, &st->catalogs[t]);
    }
    st->ini_loaded = 0;

    ResolveIniPath(st, ini_tpath, MAX_PATH);
#ifdef UNICODE
    WideCharToMultiByte(CP_ACP, 0, ini_tpath, -1, ini_path_a, sizeof(ini_path_a), NULL, NULL);
#else
    strncpy(ini_path_a, ini_tpath, sizeof(ini_path_a) - 1);
    ini_path_a[sizeof(ini_path_a) - 1] = '\0';
#endif

    fp = fopen(ini_path_a, "rb");
    if (!fp) return;

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *s = TrimAsciiInPlace(line);
        if (*s == '\0' || *s == ';' || *s == '#') continue;
        if (*s == '[') {
            char *cb = strchr(s, ']');
            if (cb) {
                char sec[32]; ThemeId th;
                *cb = '\0';
                strncpy(sec, s + 1, sizeof(sec) - 1); sec[sizeof(sec) - 1] = '\0';
                TrimAsciiInPlace(sec); ToLowerAsciiInPlace(sec);
                if (strcmp(sec, "settings") == 0) section_mode = 100;
                else if (strcmp(sec, "all") == 0) section_mode = 101;
                else if (ParseThemeNameAscii(sec, &th)) section_mode = (int)th;
                else section_mode = -1;
            }
            continue;
        }
        {
            char *eq = strchr(s, '=');
            if (!eq) continue;
            *eq = '\0';
            {
                char *k = TrimAsciiInPlace(s);
                char *v = TrimAsciiInPlace(eq + 1);
                char kl[64];
                strncpy(kl, k, sizeof(kl) - 1); kl[sizeof(kl) - 1] = '\0';
                ToLowerAsciiInPlace(kl);
                found_any = 1;

                if (section_mode == 100) {
                    int wi;
                    for(wi=0;wi<THEME_COUNT;wi++) if(!strcmp(kl,wall_keys[wi])) break;
                    if(wi<THEME_COUNT) { TCHAR n[MAX_PATH]; CopyAsciiToTChar(n,MAX_PATH,v); if(ValidWallpaper(n)) _tcscpy(st->wallpaper[wi],n); }
                    else if(!strcmp(kl,"sims_moodlet")) { int m=atoi(v); if(m>=0&&m<5) st->sims_moodlet=m; }
                    else if(!strcmp(kl,"sound_enabled")) st->sound_enabled=atoi(v)!=0;
                    else if(!strcmp(kl,"sims_avatar")) { TCHAR n[MAX_PATH]; CopyAsciiToTChar(n,MAX_PATH,v); if(ValidAvatar(n)) _tcscpy(st->sims_avatar,n); }
                    else if(!strcmp(kl,"quality_level")) { int q=atoi(v); if(q>=0&&q<=2) st->quality_level=q; }
                    else if (strcmp(kl, "theme") == 0) {
                        ThemeId th;
                        if (ParseThemeNameAscii(v, &th)) st->active_theme = th;
                    } else if (strcmp(kl, "ui_scale") == 0) {
                        int val = atoi(v);
                        if (val > 0) st->ui_scale_pct = ClampUiScale(val);
                    } else if (strcmp(kl, "taskbar_height") == 0) {
                        int val = atoi(v);
                        if (val > 0) st->taskbar_height = ClampTaskbarHeight(val);
                    } else if (strcmp(kl, "icon_size") == 0) {
                        int val = atoi(v);
                        if (val > 0) st->icon_size = ClampIconSize(val);
                    } else if (strcmp(kl, "font_size") == 0 || strcmp(kl, "font_pt") == 0) {
                        int val = atoi(v);
                        if (val >= 7 && val <= 12) st->font_pt = val;
                    } else if (strcmp(kl, "font_name") == 0 || strcmp(kl, "font") == 0) {
                        if (v[0] != '\0') CopyAsciiToTChar(st->font_face, FONT_NAME_LEN, v);
                    }
                } else if (section_mode == 101) {
                    for (t = 0; t < THEME_COUNT; ++t) ApplyKeyToCatalog(&st->catalogs[t], k, v);
                } else if (section_mode >= 0 && section_mode < THEME_COUNT) {
                    ApplyKeyToCatalog(&st->catalogs[section_mode], k, v);
                }
            }
        }
    }
    fclose(fp);
    if (found_any) {
        st->ini_loaded = 1;
        _tcsncpy(st->last_status, _T("INI loaded"), 127);
        st->last_status[127] = 0;
    }
}

static void OpenThemedModal(LauncherState *st, HWND hwnd, ModalType m) {
    st->active_modal = m;
    st->modal_scroll = 0;
    st->dragging_win = 0;
    st->win_maximized = 0;
    st->win_minimized = 0;

    if (m == MODAL_THEME_PICKER) {
        SetRect(&st->win_rect, 44, 18, SCREEN_W - 44, SCREEN_H - st->taskbar_height - 10);
        st->selected_index = (int)st->active_theme;
    } else if (m == MODAL_DISPLAY_SETTINGS) {
        SetRect(&st->win_rect, 24, 4, SCREEN_W - 24, SCREEN_H - MAX_TASKBAR_H - 4);
    } else if (m == MODAL_FILE_BROWSER) {
        SetRect(&st->win_rect, 24, 14, SCREEN_W - 24, SCREEN_H - st->taskbar_height - 8);
    } else if (m == MODAL_SYS_STATUS) {
        SetRect(&st->win_rect, 28, 16, SCREEN_W - 28, SCREEN_H - st->taskbar_height - 8);
    } else {
        SetRect(&st->win_rect, 26, 14, SCREEN_W - 26, SCREEN_H - st->taskbar_height - 8);
    }
    st->win_restore_rect = st->win_rect;
    InvalidateRect(hwnd, NULL, FALSE);
}

static void LaunchExternalProgram(LauncherState *st, HWND hwnd, const TCHAR *exe_path) {
    PROCESS_INFORMATION pi;
    STARTUPINFO si;
    BOOL ok;

    if (!exe_path || !exe_path[0]) {
        st->menu_open = !st->menu_open;
        st->submenu_open = 0;
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    FreeThemeBitmaps(st);
    st->suspended_for_child = 1;

    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    ok = CreateProcess(exe_path, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
    if (ok) {
        st->child_process = pi.hProcess;
        if (pi.hThread) CloseHandle(pi.hThread);
        _tcsncpy(st->last_status, _T("Launched EXE"), 127);
        st->last_status[127] = 0;
    } else {
        st->suspended_for_child = 0;
        /* Decorative pulse disabled: event-driven rendering. */
        _tcsncpy(st->last_status, _T("Missing EXE -> Files"), 127);
        st->last_status[127] = 0;
        OpenThemedModal(st, hwnd, MODAL_FILE_BROWSER);
    }
    InvalidateRect(hwnd, NULL, FALSE);
}

static void QueryBatteryPercentString(TCHAR *out_buf, size_t max_chars) {
    int pct = -1;
#ifdef _WIN32_WCE
    SYSTEM_POWER_STATUS_EX sps;
    if (GetSystemPowerStatusEx(&sps, TRUE) && sps.BatteryLifePercent <= 100) {
        pct = (int)sps.BatteryLifePercent;
    }
#else
    SYSTEM_POWER_STATUS sps;
    if (GetSystemPowerStatus(&sps) && sps.BatteryLifePercent <= 100) {
        pct = (int)sps.BatteryLifePercent;
    }
#endif
    if (pct >= 0) {
        _sntprintf(out_buf, max_chars - 1, _T("%d%%"), pct);
    } else {
        _tcsncpy(out_buf, _T("AC/OK"), max_chars - 1);
    }
    out_buf[max_chars - 1] = 0;
}

static void DrawSkinOrGradientButton(HDC hdc, LauncherState *st, HBITMAP hBmpSkin,
                                     RECT rc, const TCHAR *text, int pressed,
                                     COLORREF c_top, COLORREF c_mid, COLORREF c_bot, COLORREF txt_col) {
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    if (hBmpSkin) {
        DrawBitmapSkin(hdc, st, hBmpSkin, rc.left, rc.top, w, h, 1);
    } else {
        if (pressed) {
            DrawMultiStopGradientRect(hdc, rc.left, rc.top, w, h, c_bot, c_mid, c_top, 1);
            DrawBevelFrame(hdc, rc.left, rc.top, w, h, RGB(20, 24, 32), RGB(220, 232, 248), 1);
        } else {
            DrawMultiStopGradientRect(hdc, rc.left, rc.top, w, h, c_top, c_mid, c_bot, 1);
            DrawBevelFrame(hdc, rc.left, rc.top, w, h, RGB(230, 240, 255), RGB(32, 42, 60), 0);
        }
    }

    if (text && text[0]) {
        int off = pressed ? 1 : 0;
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, txt_col);
        DrawEllipsizedText(hdc, rc.left + 6 + off, rc.top + ((h - 11) / 2) + off, w - 10, text);
    }
}

static void GetWindowCaptionButtons(RECT win_r, int title_h, RECT *rc_min, RECT *rc_max, RECT *rc_close) {
    int bw = 12;
    int bh = title_h - 4;
    int y = win_r.top + 2;
    if (bh < 10) bh = 10;
    *rc_close = (RECT){ win_r.right - bw - 2, y, win_r.right - 2, y + bh };
    *rc_max   = (RECT){ rc_close->left - bw - 2, y, rc_close->left - 2, y + bh };
    *rc_min   = (RECT){ rc_max->left - bw - 2, y, rc_max->left - 2, y + bh };
}

static void DrawThemedWindowFrame(HDC hdc, LauncherState *st, const TCHAR *title) {
    RECT r = st->win_rect;
    int title_h = (st->ui_scale_pct > 100) ? 18 : 16;
    COLORREF frame_col, t_top, t_mid, t_bot, body_col, txt_col;
    RECT body, rc_min, rc_max, rc_close;

    if (st->win_minimized) return;

    if (st->active_theme == THEME_XP) {
        frame_col = RGB(0, 62, 196);
        t_top = RGB(56, 132, 248); t_mid = RGB(24, 96, 224); t_bot = RGB(12, 62, 176);
        body_col = RGB(244, 242, 234); txt_col = RGB(255, 255, 255);
    } else if (st->active_theme == THEME_WIN7) {
        frame_col = RGB(46, 98, 152);
        t_top = RGB(114, 198, 250); t_mid = RGB(52, 128, 206); t_bot = RGB(22, 64, 118);
        body_col = RGB(236, 244, 252); txt_col = RGB(255, 255, 255);
    } else if (st->active_theme == THEME_WIN8) {
        frame_col = RGB(0, 164, 228);
        t_top = RGB(0, 164, 228); t_mid = RGB(0, 142, 202); t_bot = RGB(0, 120, 176);
        body_col = RGB(20, 24, 40); txt_col = RGB(255, 255, 255);
    } else {
        frame_col = RGB(108, 158, 242);
        t_top = RGB(44, 56, 88); t_mid = RGB(34, 44, 70); t_bot = RGB(24, 32, 52);
        body_col = RGB(22, 28, 46); txt_col = RGB(255, 255, 255);
    }

    body = (RECT){ r.left, r.top + title_h, r.right, r.bottom };
    GetWindowCaptionButtons(r, title_h, &rc_min, &rc_max, &rc_close);

    if (st->skin.hWinFrame) {
        DrawBitmapSkin(hdc, st, st->skin.hWinFrame, r.left, r.top, r.right - r.left, r.bottom - r.top, 0);
    } else {
        HBRUSH bBr = CreateSolidBrush(body_col);
        HPEN fPen = CreatePen(PS_SOLID, (st->active_theme == THEME_WIN8) ? 2 : 1, frame_col);
        HBRUSH oBr = (HBRUSH)SelectObject(hdc, bBr);
        HPEN oPen = (HPEN)SelectObject(hdc, fPen);
        if (st->active_theme == THEME_WIN11 || st->active_theme == THEME_ONEUI9) {
            RoundRect(hdc, r.left, r.top, r.right, r.bottom, 8, 8);
        } else {
            Rectangle(hdc, r.left, r.top, r.right, r.bottom);
        }
        SelectObject(hdc, oBr);
        SelectObject(hdc, oPen);
        DeleteObject(fPen);
        DeleteObject(bBr);
    }

    if (st->skin.hWinTitlebar) {
        DrawBitmapSkin(hdc, st, st->skin.hWinTitlebar, r.left + 1, r.top + 1, (r.right - r.left) - 2, title_h - 1, 0);
    } else {
        DrawMultiStopGradientRect(hdc, r.left + 1, r.top + 1, (r.right - r.left) - 2, title_h - 1,
                                  t_top, t_mid, t_bot, 1);
    }

    SelectObject(hdc, st->hUiFontBold);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, txt_col);
    DrawEllipsizedText(hdc, r.left + 5, r.top + 3, (rc_min.left - r.left) - 8, title);

    if (st->skin.hBtnMin) {
        DrawBitmapSkin(hdc, st, st->skin.hBtnMin, rc_min.left, rc_min.top, rc_min.right - rc_min.left, rc_min.bottom - rc_min.top, 1);
    } else {
        DrawMultiStopGradientRect(hdc, rc_min.left, rc_min.top, rc_min.right - rc_min.left, rc_min.bottom - rc_min.top,
                                  RGB(220, 232, 248), RGB(170, 192, 220), RGB(128, 154, 188), 1);
        SetTextColor(hdc, RGB(16, 24, 36));
        ExtTextOut(hdc, rc_min.left + 3, rc_min.top + 1, 0, NULL, _T("_"), 1, NULL);
    }

    if (st->skin.hBtnMax) {
        DrawBitmapSkin(hdc, st, st->skin.hBtnMax, rc_max.left, rc_max.top, rc_max.right - rc_max.left, rc_max.bottom - rc_max.top, 1);
    } else {
        DrawMultiStopGradientRect(hdc, rc_max.left, rc_max.top, rc_max.right - rc_max.left, rc_max.bottom - rc_max.top,
                                  RGB(220, 232, 248), RGB(170, 192, 220), RGB(128, 154, 188), 1);
        SetTextColor(hdc, RGB(16, 24, 36));
        ExtTextOut(hdc, rc_max.left + 3, rc_max.top + 1, 0, NULL, _T("+"), 1, NULL);
    }

    if (st->skin.hBtnClose) {
        DrawBitmapSkin(hdc, st, st->skin.hBtnClose, rc_close.left, rc_close.top, rc_close.right - rc_close.left, rc_close.bottom - rc_close.top, 1);
    } else {
        DrawMultiStopGradientRect(hdc, rc_close.left, rc_close.top, rc_close.right - rc_close.left, rc_close.bottom - rc_close.top,
                                  RGB(238, 92, 74), RGB(204, 48, 34), RGB(154, 24, 18), 1);
        SetTextColor(hdc, RGB(255, 255, 255));
        ExtTextOut(hdc, rc_close.left + 3, rc_close.top + 1, 0, NULL, _T("x"), 1, NULL);
    }

    SelectObject(hdc, st->hUiFont);
    if (st->active_modal == MODAL_THEME_PICKER) {
        int i, row_h = (body.bottom - body.top - 10) / THEME_COUNT;
        if (row_h < 20) row_h = 20;
        for (i = 0; i < THEME_COUNT; ++i) {
            RECT row = { body.left + 6, body.top + 5 + i * row_h, body.right - 6, body.top + 3 + (i + 1) * row_h };
            int sel = (st->selected_index == i);
            if (row.bottom > body.bottom - 4) break;
            DrawSkinOrGradientButton(hdc, st, sel ? st->skin.hBtnPressed : st->skin.hBtnNormal,
                                     row, GetThemeDisplayName((ThemeId)i), sel,
                                     sel ? RGB(74, 152, 245) : RGB(78, 92, 124),
                                     sel ? RGB(42, 112, 208) : RGB(56, 68, 96),
                                     sel ? RGB(24, 76, 158) : RGB(38, 46, 68),
                                     RGB(255, 255, 255));
        }
    } else if (st->active_modal == MODAL_DISPLAY_SETTINGS) {
        TCHAR b_scale[48], b_bar[48], b_icon[48];
        RECT r_scale = { body.left + 6, body.top + 6, body.right - 6, body.top + 26 };
        RECT r_bar   = { body.left + 6, body.top + 30, body.right - 6, body.top + 50 };
        RECT r_icon  = { body.left + 6, body.top + 54, body.right - 6, body.top + 74 };
        RECT r_save  = { body.left + 6, body.top + 138, body.right - 6, body.top + 158 };

        _sntprintf(b_scale, 47, _T("Scale: %d%% [85/100/125]"), st->ui_scale_pct);
        _sntprintf(b_bar, 47, _T("Taskbar: %dpx [18..28px]"), st->taskbar_height);
        _sntprintf(b_icon, 47, _T("Icons: %dx%d [16/24/32]"), st->icon_size, st->icon_size);

        DrawSkinOrGradientButton(hdc, st, st->skin.hBtnNormal, r_scale, b_scale, 0,
                                 RGB(76, 94, 132), RGB(54, 68, 98), RGB(36, 46, 68), RGB(255, 255, 255));
        DrawSkinOrGradientButton(hdc, st, st->skin.hBtnNormal, r_bar, b_bar, 0,
                                 RGB(76, 94, 132), RGB(54, 68, 98), RGB(36, 46, 68), RGB(255, 255, 255));
        DrawSkinOrGradientButton(hdc, st, st->skin.hBtnNormal, r_icon, b_icon, 0,
                                 RGB(76, 94, 132), RGB(54, 68, 98), RGB(36, 46, 68), RGB(255, 255, 255));
        { RECT prev={body.left+6,body.top+94,body.left+65,body.top+114};
          RECT next={body.right-65,body.top+94,body.right-6,body.top+114};
          RECT q={body.left+6,body.top+116,body.right-6,body.top+136};
          const TCHAR *qs[]={_T("Quality: Performance"),_T("Quality: Optimized"),_T("Quality: Ultra")};
          SetTextColor(hdc,RGB(245,194,66));
          DrawEllipsizedText(hdc,body.left+8,body.top+77,body.right-body.left-16,st->wallpaper[st->active_theme]);
          DrawSkinOrGradientButton(hdc,st,st->skin.hBtnNormal,prev,_T("< Prev"),0,RGB(76,94,132),RGB(54,68,98),RGB(36,46,68),RGB(255,255,255));
          DrawSkinOrGradientButton(hdc,st,st->skin.hBtnNormal,next,_T("Next >"),0,RGB(76,94,132),RGB(54,68,98),RGB(36,46,68),RGB(255,255,255));
          DrawSkinOrGradientButton(hdc,st,st->skin.hBtnNormal,q,qs[st->quality_level],0,RGB(76,94,132),RGB(54,68,98),RGB(36,46,68),RGB(255,255,255)); }
        DrawSkinOrGradientButton(hdc, st, st->skin.hBtnPressed, r_save, _T("Save to launcher.ini"), 0,
                                 RGB(54, 152, 92), RGB(36, 118, 68), RGB(22, 84, 46), RGB(255, 255, 255));
    } else if (st->active_modal == MODAL_FILE_BROWSER) {
        const TCHAR *entries[4] = {
            _T("[DIR] \\SDMMC\\CorePlayer\\"),
            _T("[DIR] \\SDMMC\\Games\\"),
            _T("[DIR] \\SDMMC\\Tools\\"),
            _T("[CFG] launcher.ini")
        };
        int i;
        COLORREF fg = (st->active_theme == THEME_XP || st->active_theme == THEME_WIN7) ? RGB(18, 26, 42) : RGB(232, 240, 255);
        SetTextColor(hdc, fg);
        for (i = 0; i < 4; ++i) {
            int yy = body.top + 6 + i * 19;
            if (yy + 14 > body.bottom) break;
            DrawEllipsizedText(hdc, body.left + 8, yy, (body.right - body.left) - 14, entries[i]);
        }
    } else if (st->active_modal == MODAL_SYS_STATUS) {
        TCHAR bat[16], l1[96], l2[96], l3[96];
        COLORREF fg = (st->active_theme == THEME_XP || st->active_theme == THEME_WIN7) ? RGB(18, 26, 42) : RGB(232, 240, 255);
        QueryBatteryPercentString(bat, 16);
        _sntprintf(l1, 95, _T("Mio C710 | 320x240 | Bar:%dpx | %d%%"), st->taskbar_height, st->ui_scale_pct);
        _sntprintf(l2, 95, _T("Icons:%dpx | Slots:%d | Sub:%d"), st->icon_size, MAX_ITEMS, MAX_SUBITEMS);
        _sntprintf(l3, 95, _T("Bat:%s | %s"), bat, st->last_status);
        SetTextColor(hdc, fg);
        DrawEllipsizedText(hdc, body.left + 8, body.top + 8, (body.right - body.left) - 14, l1);
        DrawEllipsizedText(hdc, body.left + 8, body.top + 26, (body.right - body.left) - 14, l2);
        DrawEllipsizedText(hdc, body.left + 8, body.top + 44, (body.right - body.left) - 14, l3);
    } else {
        LauncherEntry *items = st->catalogs[st->active_theme].items;
        int count = st->catalogs[st->active_theme].count;
        int i, step = (st->icon_size < 24) ? 20 : 24;
        COLORREF fg = (st->active_theme == THEME_XP || st->active_theme == THEME_WIN7) ? RGB(18, 26, 42) : RGB(232, 240, 255);
        if (count > MAX_ITEMS) count = MAX_ITEMS;
        SetTextColor(hdc, fg);
        for (i = 0; i < count; ++i) {
            int yy = body.top + 4 + i * step;
            int isz = (st->icon_size > 20) ? 18 : st->icon_size;
            if (yy + isz > body.bottom - 2) break;
            DrawItemIcon(hdc, st, i, body.left + 6, yy, isz, items[i].accent);
            DrawEllipsizedText(hdc, body.left + 6 + isz + 6, yy + (isz - 10) / 2,
                               (body.right - body.left) - (isz + 18), items[i].label);
        }
    }
}

static void DrawSystemTray(HDC hdc, LauncherState *st, int bar_x, int bar_y, int bar_h,
                           COLORREF txt_col, COLORREF bg_top, COLORREF bg_bot) {
    SYSTEMTIME tm;
    TCHAR bat[16];
    TCHAR tray_buf[36];
    int tray_w = (st->ui_scale_pct > 100) ? 92 : 78;
    int tray_x = bar_x + SCREEN_W - tray_w - 2;
    int tray_y = bar_y + 2;
    int tray_h = bar_h - 4;

    if (tray_h < 10) tray_h = bar_h;
    GetLocalTime(&tm);
    QueryBatteryPercentString(bat, 16);
    _sntprintf(tray_buf, 35, _T("%02d:%02d %s"), tm.wHour, tm.wMinute, bat);
    tray_buf[35] = 0;

    DrawMultiStopGradientRect(hdc, tray_x, tray_y, tray_w, tray_h, bg_top, bg_bot, bg_bot, 1);
    DrawBevelFrame(hdc, tray_x, tray_y, tray_w, tray_h, RGB(180, 210, 245), RGB(20, 32, 52), 1);

    SelectObject(hdc, st->hUiFont);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, txt_col);
    DrawEllipsizedText(hdc, tray_x + 20, bar_y + (bar_h - 11) / 2, tray_w - 22, tray_buf);
    { int x=tray_x+3,y=bar_y+bar_h/2; POINT pts[6]={{x,y-2},{x+3,y-2},{x+7,y-5},{x+7,y+5},{x+3,y+2},{x,y+2}};
      HBRUSH b=CreateSolidBrush(txt_col); HGDIOBJ ob,op;
      if(b) { ob=SelectObject(hdc,b); op=SelectObject(hdc,GetStockObject(NULL_PEN)); Polygon(hdc,pts,6); SelectObject(hdc,op); SelectObject(hdc,ob); DeleteObject(b); }
      if(st->sound_enabled) { SetPixel(hdc,x+10,y-2,txt_col); SetPixel(hdc,x+11,y,txt_col); SetPixel(hdc,x+10,y+2,txt_col); }
      else { int i; for(i=0;i<5;i++){ SetPixel(hdc,x+9+i,y-2+i,txt_col); SetPixel(hdc,x+9+i,y+2-i,txt_col); } }
    }
}

static void DrawCascadingStartMenu(HDC hdc, LauncherState *st, LauncherEntry *items, int count, int menu_bottom_y) {
    int row_h = st->active_theme == THEME_SIMS ? 18 : ((st->icon_size <= 16) ? 18 : 21);
    int header_h = st->active_theme == THEME_SIMS ? 44 : 0;
    int menu_w = (st->ui_scale_pct > 100) ? 152 : 132;
    int menu_h;
    int menu_x = 3;
    int menu_y;
    int i;

    if (count > MAX_ITEMS) count = MAX_ITEMS;
    menu_h = count * row_h + 6 + header_h;
    menu_y = menu_bottom_y - menu_h - 1;
    if (menu_y < 2) menu_y = 2;
    if (menu_y + menu_h > menu_bottom_y) menu_h = menu_bottom_y - menu_y - 1;

    if (st->skin.hMenuPanel) {
        DrawBitmapSkin(hdc, st, st->skin.hMenuPanel, menu_x, menu_y, menu_w, menu_h, 0);
    } else {
        DrawMultiStopGradientRect(hdc, menu_x, menu_y, menu_w, menu_h,
                                  RGB(252, 254, 255), RGB(236, 242, 252), RGB(218, 228, 246), 1);
        DrawBevelFrame(hdc, menu_x, menu_y, menu_w, menu_h, RGB(255, 255, 255), RGB(42, 86, 178), 0);
    }

    if (header_h) {
        DrawMultiStopGradientRect(hdc, menu_x+2, menu_y+2, menu_w-4, 42, RGB(27,94,115), RGB(20,75,92), RGB(15,61,76), 1);
        if (st->skin.hAvatar) DrawBitmapSkin(hdc, st, st->skin.hAvatar, menu_x+4, menu_y+3, 32, 32, 0);
        SelectObject(hdc, st->hUiFontBold); SetBkMode(hdc, TRANSPARENT); SetTextColor(hdc, RGB(245,194,66));
        {
            TCHAR name[32], greeting[64]; SYSTEMTIME tm; int j=0; const TCHAR *n=st->sims_avatar+6;
            HBRUSH b; HGDIOBJ oldb,oldp;
            if(*n=='_') n++;
            while(*n && *n!='.' && j<30) { name[j++]=*n++; } name[j]=0;
            if(!j) _tcscpy(name,_T("Alex"));
            if(name[0]>='a'&&name[0]<='z') name[0]-=32;
            if(!_tcsicmp(name,_T("Leon"))) _tcscpy(name,_T("L\x00e9on"));
            GetLocalTime(&tm);
            _sntprintf(greeting,63,_T("%s"),name); greeting[63]=0;
            DrawEllipsizedText(hdc,menu_x+40,menu_y+3,menu_w-44,greeting);
            SelectObject(hdc,st->hUiFont);
            DrawEllipsizedText(hdc,menu_x+40,menu_y+15,menu_w-44,tm.wHour<6?_T("Night"):tm.wHour<12?_T("Good morning"):tm.wHour<17?_T("Afternoon"):tm.wHour<20?_T("Golden Hour"):_T("Evening"));
            b=CreateSolidBrush(mood_colors[st->sims_moodlet]);
            if(b) { oldb=SelectObject(hdc,b); oldp=SelectObject(hdc,GetStockObject(NULL_PEN)); RoundRect(hdc,menu_x+40,menu_y+27,menu_x+menu_w-4,menu_y+43,10,10); SelectObject(hdc,oldp); SelectObject(hdc,oldb); DeleteObject(b); }
            SetTextColor(hdc,RGB(255,255,255)); DrawEllipsizedText(hdc,menu_x+45,menu_y+29,menu_w-50,mood_names[st->sims_moodlet]);
        }
    }
    SelectObject(hdc, st->hUiFont);
    for (i = 0; i < count; ++i) {
        int iy = menu_y + header_h + 3 + i * row_h;
        int isz = (st->icon_size > 18) ? 16 : st->icon_size;
        int sel = (st->selected_index == i);

        if (iy + row_h > menu_y + menu_h - 1) break;

        if (sel) {
            RECT hi = { menu_x + 3, iy, menu_x + menu_w - 3, iy + row_h - 1 };
            DrawMultiStopGradientRect(hdc, hi.left, hi.top, hi.right - hi.left, hi.bottom - hi.top,
                                      (st->active_theme==THEME_SIMS?mood_colors[st->sims_moodlet]:RGB(78, 146, 236)), (st->active_theme==THEME_SIMS?mood_colors[st->sims_moodlet]:RGB(49, 106, 197)), (st->active_theme==THEME_SIMS?mood_colors[st->sims_moodlet]:RGB(32, 82, 168)), 1);
            SetTextColor(hdc, RGB(255, 255, 255));
        } else {
            SetTextColor(hdc, RGB(18, 24, 38));
        }

        SetBkMode(hdc, TRANSPARENT);
        DrawItemIcon(hdc, st, i, menu_x + 5, iy + (row_h - 1 - isz) / 2, isz, items[i].accent);
        DrawEllipsizedText(hdc, menu_x + 7 + isz + 3, iy + (row_h - 10) / 2, menu_w - (isz + 16), items[i].label);
    }

    if (st->submenu_open && count > 0) {
        LauncherEntry *cur = &items[st->selected_index % count];
        int sub_n = (cur->sub_count > 0) ? cur->sub_count : 1;
        int sub_row_h = 18;
        int sw = 142;
        int sh;
        int sx = menu_x + menu_w + 2;
        int sy;
        int s;

        if (sub_n > MAX_SUBITEMS) sub_n = MAX_SUBITEMS;
        sh = sub_n * sub_row_h + 6;
        sy = menu_y + header_h + (st->selected_index % count) * row_h;

        if (sx + sw > SCREEN_W - 2) sx = menu_x - sw - 2;
        if (sx < 2) sx = 2;
        if (sy + sh > menu_bottom_y - 1) sy = menu_bottom_y - sh - 1;
        if (sy < 2) sy = 2;

        if (st->skin.hMenuPanel) {
            DrawBitmapSkin(hdc, st, st->skin.hMenuPanel, sx, sy, sw, sh, 0);
        } else {
            DrawMultiStopGradientRect(hdc, sx, sy, sw, sh,
                                      RGB(246, 250, 255), RGB(228, 238, 252), RGB(208, 222, 244), 1);
            DrawBevelFrame(hdc, sx, sy, sw, sh, RGB(255, 255, 255), RGB(38, 104, 204), 0);
        }

        for (s = 0; s < sub_n; ++s) {
            int ry = sy + 3 + s * sub_row_h;
            int ssel = (st->sub_selected_index == s);
            if (ry + sub_row_h > sy + sh - 1) break;
            if (ssel) {
                RECT rhi = { sx + 3, ry, sx + sw - 3, ry + sub_row_h - 1 };
                DrawMultiStopGradientRect(hdc, rhi.left, rhi.top, rhi.right - rhi.left, rhi.bottom - rhi.top,
                                          (st->active_theme==THEME_SIMS?mood_colors[st->sims_moodlet]:RGB(64, 152, 242)), (st->active_theme==THEME_SIMS?mood_colors[st->sims_moodlet]:RGB(28, 114, 214)), (st->active_theme==THEME_SIMS?mood_colors[st->sims_moodlet]:RGB(20, 86, 174)), 1);
                SetTextColor(hdc, RGB(255, 255, 255));
            } else {
                SetTextColor(hdc, RGB(18, 24, 38));
            }
            SetBkMode(hdc, TRANSPARENT);
            DrawEllipsizedText(hdc, sx + 7, ry + (sub_row_h - 10) / 2, sw - 14, cur->subitems[s].label);
        }
    }
}

static void DrawTaskbarBase(HDC hdc, LauncherState *st, int bar_y, int bar_h,
                            COLORREF c_top, COLORREF c_mid, COLORREF c_bot) {
    if (st->skin.hTaskbar) {
        DrawBitmapSkin(hdc, st, st->skin.hTaskbar, 0, bar_y, SCREEN_W, bar_h, 0);
    } else {
        DrawMultiStopGradientRect(hdc, 0, bar_y, SCREEN_W, bar_h, c_top, c_mid, c_bot, 1);
        DrawBevelFrame(hdc, 0, bar_y, SCREEN_W, bar_h, c_mid, RGB(12, 18, 32), 0);
    }
}

static void DrawStartButton(HDC hdc, LauncherState *st, int x, int y, int w, int h,
                            const TCHAR *caption, int active,
                            COLORREF c_top, COLORREF c_mid, COLORREF c_bot, COLORREF txt_col) {
    HBITMAP hBtn = active ? st->skin.hStartBtnActive : st->skin.hStartBtn;
    if (!hBtn) hBtn = active ? st->skin.hStartBtn : st->skin.hStartBtnActive;

    if (st->active_theme == THEME_SIMS && !hBtn) {
        int cx=x+w/2, cy=y+h/2, r=h/4, k;
        int pulse=st->anim_phase<4?st->anim_phase:7-st->anim_phase;
        POINT v[6]={{cx, y+1},{cx+r,cy-2},{cx+r,cy+2},{cx,y+h-2},{cx-r,cy+2},{cx-r,cy-2}};
        COLORREF colors[6]={RGB(130,235,40),RGB(45,180,25),RGB(8,110,35),RGB(35,180,25),RGB(115,240,40),RGB(210,255,100)};
        colors[5]=RGB(210+pulse*10,255,100+pulse*20);
        HPEN pen=CreatePen(PS_SOLID,1,RGB(80+pulse*30,150+pulse*30,70));
        HPEN op=(HPEN)SelectObject(hdc,pen);
        HBRUSH ob=(HBRUSH)SelectObject(hdc,GetStockObject(NULL_BRUSH));
        Ellipse(hdc,cx-r-3,cy-h/2,cx+r+4,cy+h/2);
        for(k=0;k<6;k++) {
            POINT tri[3]={v[k],v[(k+1)%6],{cx,cy}};
            HBRUSH br=CreateSolidBrush(colors[k]);
            if(br){ SelectObject(hdc,br); Polygon(hdc,tri,3); SelectObject(hdc,ob); DeleteObject(br); }
        }
        SelectObject(hdc,GetStockObject(WHITE_PEN)); MoveToEx(hdc,cx,y+2,NULL); LineTo(hdc,cx-r+1,cy-2);
        SelectObject(hdc,op); SelectObject(hdc,ob); if(pen) DeleteObject(pen);
        return;
    }
    if (hBtn) {
        DrawBitmapSkin(hdc, st, hBtn, x, y, w, h, 1);
    } else {
        int pulse = (st->anim_phase % 2 == 0) ? 1 : 0;
        COLORREF t = active ? c_bot : (pulse ? LerpColor(c_top, RGB(255, 255, 255), 1, 6) : c_top);
        COLORREF b = active ? c_top : c_bot;
        DrawMultiStopGradientRect(hdc, x, y, w, h, t, c_mid, b, 1);
        DrawBevelFrame(hdc, x, y, w, h, RGB(230, 246, 255), RGB(20, 48, 36), active ? 1 : 0);
        if (st->active_theme == THEME_WIN7 || st->active_theme == THEME_WIN11) {
            int k, side = h / 4, cx = x + w/2 - side - 1, cy = y + h/2 - side - 1;
            COLORREF colors[4] = { RGB(240,75,45), RGB(112,190,54), RGB(50,155,235), RGB(250,198,45) };
            for (k=0;k<4;k++) {
                COLORREF c = st->active_theme == THEME_WIN11 ? RGB(76,184,255) : colors[k];
                DrawMultiStopGradientRect(hdc,cx+(k%2)*(side+1),cy+(k/2)*(side+1),side,side,c,c,c,1);
            }
        }
    }

    if (caption && caption[0]) {
        SelectObject(hdc, st->hUiFontBold);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, txt_col);
        DrawEllipsizedText(hdc, x + 7 + (active ? 1 : 0), y + (h - 11) / 2 + (active ? 1 : 0), w - 10, caption);
    }
}

static void RenderDesktopGridIcons(HDC hdc, LauncherState *st, LauncherEntry *items, int count) {
    int i;
    if (count > MAX_ITEMS) count = MAX_ITEMS;
    SelectObject(hdc, st->hUiFont);
    for (i = 0; i < count; ++i) {
        RECT cell, ic;
        int sel = (!st->menu_open && st->selected_index == i);
        GetDesktopIconRect(st, i, &cell, &ic);

        if (sel) {
            HBRUSH hiBr = CreateSolidBrush(RGB(49, 106, 197));
            HPEN hiPen = CreatePen(PS_SOLID, 1, RGB(180, 220, 255));
            HBRUSH oBr = (HBRUSH)SelectObject(hdc, hiBr);
            HPEN oPen = (HPEN)SelectObject(hdc, hiPen);
            Rectangle(hdc, cell.left, cell.top, cell.right, cell.bottom);
            SelectObject(hdc, oBr);
            SelectObject(hdc, oPen);
            DeleteObject(hiPen);
            DeleteObject(hiBr);
        }

        DrawItemIcon(hdc, st, i, ic.left, ic.top, ic.right - ic.left, items[i].accent);

        if (ic.bottom + 10 <= cell.bottom) {
            SetBkMode(hdc, TRANSPARENT);
            if (!sel) { SetTextColor(hdc, RGB(12, 16, 24));
                DrawEllipsizedText(hdc, cell.left + 4, ic.bottom + 2, (cell.right - cell.left) - 6, items[i].label); }
            SetTextColor(hdc, RGB(255, 255, 255));
            DrawEllipsizedText(hdc, cell.left + 3, ic.bottom + 1, (cell.right - cell.left) - 5, items[i].label);
        }
    }
}

static void DrawWallpaperLayer(HDC hdc, LauncherState *st, ThemeId theme) {
    if (st->skin.hWallpaper) DrawBitmapSkin(hdc, st, st->skin.hWallpaper, 0, 0, SCREEN_W, SCREEN_H, 0);
    else DrawCachedFallbackWallpaper(hdc, st, theme);
    if(st->scene && !st->menu_open && st->active_modal==MODAL_NONE) {
        int k,n=particle_count[st->quality_level], tick=st->ambient_step;
        static const int dx[8]={0,3,4,3,0,-3,-4,-3},dy[8]={-4,-3,0,3,4,3,0,-3};
        for(k=0;k<n;k++) {
            int x,y,j,phase=(tick+k*7)%80;
            COLORREF c;
            if(st->scene==1) {
                int group=k/8, ray=k%8, age=(tick+group*19)%80;
                int cx=40+(group*79)%240, cy=32+(group*13)%28;
                if(age<16) { x=cx; y=cy+40-age*2; }
                else { int rad=(age-16)/4; x=cx+dx[ray]*rad/2; y=cy+dy[ray]*rad/2+(age-16)*(age-16)/500; }
                if(age>65 && (k+tick)%3) continue;
                c=(group%2)?RGB(255,153,190):RGB(255,218,120);
                SetPixel(hdc,x,y,c);
                for(j=1;j<=st->quality_level;j++) SetPixel(hdc,x-dx[ray]*j/2,y-dy[ray]*j/2,RGB(190,120,65));
            } else if(st->scene==2) {
                x=8+(k*73+tick/2+dx[(tick/8+k)%8]*3)%304; y=8+(k*37+tick/2)%144;
                c=(k%5==0)?RGB(255,228,151):RGB(245,160,185);
                SetPixel(hdc,x,y,c); if(st->quality_level) SetPixel(hdc,x+1,y+1,RGB(255,210,220));
            } else {
                x=8+(k*67+tick/3)%300; y=110+(k*13)%48;
                if(phase<40) for(j=0;j<2+st->quality_level*2;j++) SetPixel(hdc,x+j,y,RGB(180+phase,220,245));
            }
        }
    }
}

static void RenderWindowsXP(HDC hdc, LauncherState *st) {
    LauncherEntry *items = st->catalogs[THEME_XP].items;
    int count = st->catalogs[THEME_XP].count;
    int bar_h = ClampTaskbarHeight(st->taskbar_height);
    int bar_y = SCREEN_H - bar_h;
    int sb_w = (st->ui_scale_pct > 100) ? 66 : 56;
    int sb_h = bar_h - 2;
    int active_btn = st->menu_open || st->start_pressed;

    DrawWallpaperLayer(hdc, st, THEME_XP);
    RenderDesktopGridIcons(hdc, st, items, count);
    if (st->menu_open) DrawCascadingStartMenu(hdc, st, items, count, bar_y);

    DrawTaskbarBase(hdc, st, bar_y, bar_h, RGB(58, 134, 244), RGB(34, 92, 212), RGB(20, 62, 168));
    DrawStartButton(hdc, st, 1, bar_y + 1, sb_w, sb_h, _T("start"), active_btn,
                    RGB(92, 206, 98), RGB(58, 168, 66), RGB(34, 128, 42), RGB(255, 255, 255));
    DrawSystemTray(hdc, st, 0, bar_y, bar_h, RGB(255, 255, 255), RGB(28, 152, 242), RGB(16, 114, 206));
}

static void RenderSims(HDC hdc, LauncherState *st) {
    LauncherEntry *items = st->catalogs[THEME_SIMS].items;
    int count = st->catalogs[THEME_SIMS].count;
    int bar_h = ClampTaskbarHeight(st->taskbar_height);
    int bar_y = SCREEN_H - bar_h;
    int sb_w = (st->ui_scale_pct > 100) ? 66 : 56;
    int sb_h = bar_h - 2;
    int active_btn = st->menu_open || st->start_pressed;

    DrawWallpaperLayer(hdc, st, THEME_SIMS);
    RenderDesktopGridIcons(hdc, st, items, count);
    if (st->menu_open) DrawCascadingStartMenu(hdc, st, items, count, bar_y);

    DrawTaskbarBase(hdc, st, bar_y, bar_h, RGB(27,94,115), RGB(20,75,92), RGB(15,61,76));
    DrawStartButton(hdc, st, 1, bar_y + 1, sb_w, sb_h, _T(""), active_btn,
                    RGB(92, 206, 98), RGB(58, 168, 66), RGB(34, 128, 42), RGB(255, 255, 255));
    DrawSystemTray(hdc, st, 0, bar_y, bar_h, RGB(255, 255, 255), RGB(28, 152, 242), RGB(16, 114, 206));
}

static void RenderWindows7(HDC hdc, LauncherState *st) {
    LauncherEntry *items = st->catalogs[THEME_WIN7].items;
    int count = st->catalogs[THEME_WIN7].count;
    int bar_h = ClampTaskbarHeight(st->taskbar_height);
    int bar_y = SCREEN_H - bar_h;
    int orb_sz = bar_h + 2;
    int orb_y = SCREEN_H - orb_sz;
    int ix_start = orb_sz + 4;
    int i;

    if (count > MAX_ITEMS) count = MAX_ITEMS;
    DrawWallpaperLayer(hdc, st, THEME_WIN7);
    RenderDesktopGridIcons(hdc, st, items, count);
    if (st->menu_open) DrawCascadingStartMenu(hdc, st, items, count, bar_y);

    DrawTaskbarBase(hdc, st, bar_y, bar_h, RGB(34, 78, 132), RGB(18, 46, 82), RGB(10, 26, 52));

    for (i = 0; i < count; ++i) {
        int isz = (st->icon_size > 20) ? 18 : st->icon_size;
        int step = isz + 4;
        int ix = ix_start + i * step;
        int iy = bar_y + (bar_h - isz) / 2;
        if (ix + isz > SCREEN_W - 84) break;
        if (st->selected_index == i) {
            DrawMultiStopGradientRect(hdc, ix - 2, iy - 1, isz + 4, isz + 2,
                                      RGB(142, 224, 255), RGB(72, 178, 242), RGB(36, 124, 192), 1);
        }
        DrawItemIcon(hdc, st, i, ix, iy, isz, items[i].accent);
    }

    DrawStartButton(hdc, st, 1, orb_y, orb_sz, orb_sz, _T(""), st->menu_open || st->start_pressed,
                    RGB(122, 218, 255), RGB(42, 152, 228), RGB(18, 86, 156), RGB(255, 255, 255));
    DrawSystemTray(hdc, st, 0, bar_y, bar_h, RGB(236, 248, 255), RGB(18, 48, 88), RGB(10, 28, 56));
}

static void RenderWindows8(HDC hdc, LauncherState *st) {
    LauncherEntry *items = st->catalogs[THEME_WIN8].items;
    int count = st->catalogs[THEME_WIN8].count;
    int bar_h = ClampTaskbarHeight(st->taskbar_height);
    int top_y = bar_h + 4;
    int avail_h = SCREEN_H - top_y - 6;
    int tile_h = (avail_h - 6) / 2;
    int tile_w = 104;
    int i;

    if (count > MAX_ITEMS) count = MAX_ITEMS;
    if (tile_h < 36) tile_h = 36;
    DrawWallpaperLayer(hdc, st, THEME_WIN8);

    DrawTaskbarBase(hdc, st, 0, bar_h, RGB(18, 24, 68), RGB(12, 16, 48), RGB(8, 12, 36));
    DrawStartButton(hdc, st, 2, 1, 52, bar_h - 2, _T("Start"), st->menu_open || st->start_pressed,
                    RGB(0, 174, 238), RGB(0, 142, 202), RGB(0, 112, 168), RGB(255, 255, 255));
    DrawSystemTray(hdc, st, 0, 0, bar_h, RGB(255, 255, 255), RGB(12, 18, 54), RGB(8, 12, 38));

    SelectObject(hdc, st->hUiFont);
    for (i = 0; i < count; ++i) {
        int col = i / 2;
        int row = i % 2;
        int x = 10 + col * (tile_w + 8) - st->metro_scroll_x;
        int y = top_y + row * (tile_h + 6);
        int isz = (st->icon_size > 20) ? 18 : st->icon_size;
        int sel = (st->selected_index == i);

        if (x + tile_w < 0 || x > SCREEN_W) continue;

        DrawMultiStopGradientRect(hdc, x, y, tile_w, tile_h, items[i].accent, items[i].accent, items[i].accent, 1);
        if (sel) {
            DrawBevelFrame(hdc, x, y, tile_w, tile_h, RGB(255, 255, 255), RGB(255, 255, 255), 0);
            DrawBevelFrame(hdc, x + 1, y + 1, tile_w - 2, tile_h - 2, RGB(255, 255, 255), RGB(255, 255, 255), 0);
        }

        DrawItemIcon(hdc, st, i, x + (tile_w - isz) / 2, y + (tile_h - isz - 14) / 2, isz, items[i].accent);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(255, 255, 255));
        DrawEllipsizedText(hdc, x + 6, y + tile_h - 15, tile_w - 10, items[i].label);
    }

    if (st->menu_open) DrawCascadingStartMenu(hdc, st, items, count, SCREEN_H - 4);
}

static int FluentDockStart(const LauncherState *st) {
    int n = st->catalogs[st->active_theme].count;
    int slot = (st->icon_size > 18 ? 16 : st->icon_size) + 6;
    int available = SCREEN_W - 94;
    int width = (n + 1) * slot;
    if (width > available) width = available;
    return (available - width) / 2 + 2;
}

static int StartHit(const LauncherState *st, int x, int y, int bar_h) {
    int left = 1, right;
    if (st->active_theme == THEME_WIN8) return y < bar_h && x >= 2 && x < 54;
    if (y < SCREEN_H - bar_h - (st->active_theme == THEME_WIN7 ? 2 : 0)) return 0;
    if (st->active_theme == THEME_WIN11 || st->active_theme == THEME_ONEUI9) {
        left = FluentDockStart(st); right = left + (st->icon_size > 18 ? 16 : st->icon_size) + 4;
    } else if (st->active_theme == THEME_WIN7) right = left + bar_h + 2;
    else right = left + (st->ui_scale_pct > 100 ? 66 : 56);
    return x >= left && x < right;
}

static void RenderWindows11(HDC hdc, LauncherState *st) {
    LauncherEntry *items = st->catalogs[st->active_theme].items;
    int count = st->catalogs[st->active_theme].count;
    int bar_h = ClampTaskbarHeight(st->taskbar_height);
    int bar_y = SCREEN_H - bar_h;
    int isz = (st->icon_size > 18) ? 16 : st->icon_size;
    int slot_w = isz + 6;
    int start_x = FluentDockStart(st);
    int i;

    if (count > MAX_ITEMS) count = MAX_ITEMS;
    DrawWallpaperLayer(hdc, st, st->active_theme);
    RenderDesktopGridIcons(hdc, st, items, count);
    if (st->menu_open) DrawCascadingStartMenu(hdc, st, items, count, bar_y);

    DrawTaskbarBase(hdc, st, bar_y, bar_h, RGB(32, 38, 51), RGB(32, 38, 51), RGB(32, 38, 51));

    DrawStartButton(hdc, st, start_x, bar_y + 2, isz + 4, bar_h - 4, _T(""), st->menu_open || st->start_pressed,
                    RGB(96, 178, 255), RGB(56, 134, 232), RGB(34, 92, 184), RGB(255, 255, 255));

    for (i = 0; i < count; ++i) {
        int ix = start_x + (i + 1) * slot_w + 2;
        int iy = bar_y + (bar_h - isz) / 2;
        if (ix + isz > SCREEN_W - 84) break;
        if (st->selected_index == i) {
            DrawMultiStopGradientRect(hdc, ix - 2, iy - 1, isz + 4, isz + 2,
                                      RGB(116, 186, 255), RGB(66, 142, 236), RGB(42, 106, 198), 1);
        }
        DrawItemIcon(hdc, st, i, ix, iy, isz, items[i].accent);
    }

    DrawSystemTray(hdc, st, 0, bar_y, bar_h, RGB(232, 242, 255), RGB(20, 28, 46), RGB(12, 18, 32));
}

static void RenderFrame(LauncherState *st, HDC targetDC, const RECT *dirty) {
    int saved;
    if (!st || !st->hBackDC || st->suspended_for_child) return;
    EnsureUiFonts(st, st->hBackDC);
    EnsureThemeSkinLoaded(st, st->hBackDC);

    saved=SaveDC(st->hBackDC);
    if(saved) IntersectClipRect(st->hBackDC,dirty->left,dirty->top,dirty->right,dirty->bottom);
    if (st->active_theme == THEME_XP)         RenderWindowsXP(st->hBackDC, st);
    else if (st->active_theme == THEME_WIN7) RenderWindows7(st->hBackDC, st);
    else if (st->active_theme == THEME_WIN8) RenderWindows8(st->hBackDC, st);
    else if (st->active_theme == THEME_SIMS) RenderSims(st->hBackDC, st);
    else                                     RenderWindows11(st->hBackDC, st);

    if (st->active_modal != MODAL_NONE && !st->win_minimized) {
        const TCHAR *wtitle = _T("Window");
        if (st->active_modal == MODAL_THEME_PICKER) wtitle = _T("Theme Selector");
        else if (st->active_modal == MODAL_DISPLAY_SETTINGS) wtitle = _T("Display & Grid");
        else if (st->active_modal == MODAL_FILE_BROWSER) wtitle = _T("Storage Browser");
        else if (st->active_modal == MODAL_SYS_STATUS) wtitle = _T("System & Battery");
        else wtitle = _T("App Drawer");
        DrawThemedWindowFrame(st->hBackDC, st, wtitle);
    }

    if(saved) RestoreDC(st->hBackDC,saved);
    BitBlt(targetDC,dirty->left,dirty->top,dirty->right-dirty->left,dirty->bottom-dirty->top,st->hBackDC,dirty->left,dirty->top,SRCCOPY);
}

static void ExecuteSubmenuAction(LauncherState *st, HWND hwnd, const SubMenuEntry *sub) {
    if (!sub) return;
    ThemeSound(st,_T("Sounds\\click.wav"));
    st->submenu_open = 0;
    st->menu_open = 0;

    switch (sub->action_id) {
        case 1: OpenThemedModal(st, hwnd, MODAL_THEME_PICKER); break;
        case 2: OpenThemedModal(st, hwnd, MODAL_DISPLAY_SETTINGS); break;
        case 3: OpenThemedModal(st, hwnd, MODAL_APP_DRAWER); break;
        case 4: OpenThemedModal(st, hwnd, MODAL_FILE_BROWSER); break;
        case 5: OpenThemedModal(st, hwnd, MODAL_SYS_STATUS); break;
        default:
            LaunchExternalProgram(st, hwnd, sub->target_path);
            break;
    }
}

static void ActivateSelection(LauncherState *st, HWND hwnd) {
    LauncherEntry *items;
    int count;

    if (st->active_modal == MODAL_THEME_PICKER) {
        if (st->selected_index >= 0 && st->selected_index < THEME_COUNT) {
            st->active_theme = (ThemeId)st->selected_index;
            st->selected_index = 0;
            st->metro_scroll_x = 0;
            SaveSettingsToIni(st);
        }
        st->active_modal = MODAL_NONE;
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (st->active_modal != MODAL_NONE) {
        st->active_modal = MODAL_NONE;
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    items = st->catalogs[st->active_theme].items;
    count = st->catalogs[st->active_theme].count;
    if (count > MAX_ITEMS) count = MAX_ITEMS;
    if (count > 0) {
        int idx = st->selected_index % count;
        if (st->submenu_open && items[idx].sub_count > 0) {
            int sub_n = items[idx].sub_count;
            int sidx;
            if (sub_n > MAX_SUBITEMS) sub_n = MAX_SUBITEMS;
            sidx = st->sub_selected_index % sub_n;
            ExecuteSubmenuAction(st, hwnd, &items[idx].subitems[sidx]);
            return;
        }

        if (!items[idx].target_path[0]) {
            st->submenu_open = !st->submenu_open;
            st->sub_selected_index = 0;
            InvalidateRect(hwnd, NULL, FALSE);
        } else {
            LaunchExternalProgram(st, hwnd, items[idx].target_path);
        }
    }
}

static int PtInRectInclusive(RECT r, int x, int y) {
    return (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom);
}

static LRESULT CALLBACK C710WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    LauncherState *st = (LauncherState *)GetWindowLongPtr(hwnd, GWLP_USERDATA);

    switch (msg) {
        case WM_CREATE: {
            HDC hdc = GetDC(hwnd);
            SYSTEMTIME tm;
            st = (LauncherState *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(LauncherState));
            if (!st) { ReleaseDC(hwnd, hdc); return -1; }
            st->active_theme = THEME_XP;
            st->ui_scale_pct = 100;
            st->taskbar_height = DEFAULT_TASKBAR_H;
            st->icon_size = 24;
            st->font_pt = 8;
            _tcsncpy(st->font_face, _T("Tahoma"), FONT_NAME_LEN - 1);
            st->skin.loaded_theme = (ThemeId)-1;
            st->fallback_wall_theme = (ThemeId)-1;

            InitDynamicApis(&st->api);

            st->hBackDC = CreateCompatibleDC(hdc);
            st->hBackBmp = CreateCompatibleBitmap(hdc, SCREEN_W, SCREEN_H);
            if (!st->hBackDC || !st->hBackBmp) {
                if (st->hBackDC) DeleteDC(st->hBackDC);
                if (st->hBackBmp) DeleteObject(st->hBackBmp);
                ReleaseDynamicApis(&st->api);
                HeapFree(GetProcessHeap(),0,st);
                ReleaseDC(hwnd,hdc);
                return -1;
            }
            SelectObject(st->hBackDC, st->hBackBmp);

            GetLocalTime(&tm);
            st->last_minute = tm.wMinute;
            _tcsncpy(st->last_status, _T("Ready"), 127);

            DetectBaseDirectory(st);
            LoadLauncherIniIfPresent(st);
#ifdef _WIN32_WCE
            if(st->api.hCoreDll) {
                st->play_sound=(BOOL (WINAPI *)(LPCTSTR,HMODULE,DWORD))GetProcAddress(st->api.hCoreDll,_T("PlaySoundW"));
                if(!st->play_sound) st->play_sound=(BOOL (WINAPI *)(LPCTSTR,HMODULE,DWORD))GetProcAddress(st->api.hCoreDll,_T("PlaySound"));
            }
#endif
            ThemeSound(st,_T("Sounds\\startup.wav"));
            SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)st);

            st->foreground = 1;
            SetTimer(hwnd, TIMER_CLOCK_ID, 1000, NULL);
            SetTimer(hwnd, TIMER_ANIM_ID, anim_ms[st->quality_level], NULL);
            /* Decorative pulse disabled: event-driven rendering. */
            ReleaseDC(hwnd, hdc);
            return 0;
        }

        case WM_ACTIVATE: {
            if (st) st->foreground = LOWORD(wParam) != WA_INACTIVE;
            if (st && LOWORD(wParam) != WA_INACTIVE && st->suspended_for_child) {
                HDC hdc = GetDC(hwnd);
                st->suspended_for_child = 0;
                if (st->child_process) { CloseHandle(st->child_process); st->child_process = NULL; }
                EnsureThemeSkinLoaded(st, hdc);
                /* Decorative pulse disabled: event-driven rendering. */
                ReleaseDC(hwnd, hdc);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;
        }

        case WM_TIMER: {
            if (!st) break;
            if (st->suspended_for_child) {
                if (wParam == TIMER_CLOCK_ID && st->child_process && WaitForSingleObject(st->child_process,0) == WAIT_OBJECT_0) {
                    CloseHandle(st->child_process); st->child_process = NULL;
                    st->suspended_for_child = 0;
                    InvalidateRect(hwnd,NULL,FALSE);
                }
                return 0;
            }
            if (wParam == TIMER_CLOCK_ID) {
                SYSTEMTIME tm;
                GetLocalTime(&tm);
                if (tm.wMinute != st->last_minute) {
                    st->last_minute = tm.wMinute;
                    InvalidateRect(hwnd, NULL, FALSE);
                }
            } else if (wParam == TIMER_ANIM_ID) {
                if (st->foreground && !st->suspended_for_child && (st->scene || st->active_theme == THEME_SIMS) && !st->dragging_win && !st->menu_open && st->active_modal == MODAL_NONE) {
                    st->anim_phase = (st->anim_phase + 1) % 8;
                    st->ambient_step = (st->ambient_step + anim_ms[st->quality_level]/50) % 24000;
                    if(st->scene) { RECT a={0,0,320,165}; InvalidateRect(hwnd,&a,FALSE); }
                    if(st->active_theme==THEME_SIMS) { RECT a={0,SCREEN_H-st->taskbar_height,70,SCREEN_H}; InvalidateRect(hwnd,&a,FALSE); }
                }
            }
            return 0;
        }

        case WM_KEYDOWN: {
            if (!st) break;
            if (wParam == VK_F1 || wParam == _T('1')) {
                st->active_theme = THEME_XP; st->selected_index = 0; SaveSettingsToIni(st);
                InvalidateRect(hwnd, NULL, FALSE); return 0;
            }
            if (wParam == _T('2')) {
                st->active_theme = THEME_WIN7; st->selected_index = 0; SaveSettingsToIni(st);
                InvalidateRect(hwnd, NULL, FALSE); return 0;
            }
            if (wParam == _T('3')) {
                st->active_theme = THEME_WIN8; st->selected_index = 0; st->metro_scroll_x = 0; SaveSettingsToIni(st);
                InvalidateRect(hwnd, NULL, FALSE); return 0;
            }
            if (wParam == VK_F4 || wParam == _T('4')) {
                st->active_theme = THEME_WIN11; st->selected_index = 0; SaveSettingsToIni(st);
                InvalidateRect(hwnd, NULL, FALSE); return 0;
            }
            if (wParam == _T('6')) { st->active_theme = THEME_SIMS; st->selected_index = 0; SaveSettingsToIni(st); InvalidateRect(hwnd,NULL,FALSE); return 0; }
            if (wParam == _T('5')) { st->active_theme = THEME_ONEUI9; st->selected_index = 0; SaveSettingsToIni(st); InvalidateRect(hwnd, NULL, FALSE); return 0; }
            if (wParam == _T('M') || wParam == _T('m') || wParam == VK_F2) {
                if (st->active_modal == MODAL_THEME_PICKER) st->active_modal = MODAL_NONE;
                else OpenThemedModal(st, hwnd, MODAL_THEME_PICKER);
                return 0;
            }
            if (wParam == _T('S') || wParam == _T('s') || wParam == VK_F3) {
                if (st->active_modal == MODAL_DISPLAY_SETTINGS) st->active_modal = MODAL_NONE;
                else OpenThemedModal(st, hwnd, MODAL_DISPLAY_SETTINGS);
                return 0;
            }
            if (wParam == VK_ESCAPE) {
                if (st->active_modal != MODAL_NONE) st->active_modal = MODAL_NONE;
                else if (st->submenu_open) st->submenu_open = 0;
                else st->menu_open = !st->menu_open;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (wParam == VK_UP) {
                if (st->active_modal == MODAL_THEME_PICKER) {
                    st->selected_index = (st->selected_index + THEME_COUNT - 1) % THEME_COUNT;
                } else if (st->submenu_open) {
                    int idx = st->selected_index % MAX_ITEMS;
                    int sub_n = st->catalogs[st->active_theme].items[idx].sub_count;
                    if (sub_n <= 0) sub_n = 1;
                    if (sub_n > MAX_SUBITEMS) sub_n = MAX_SUBITEMS;
                    st->sub_selected_index = (st->sub_selected_index + sub_n - 1) % sub_n;
                } else {
                    st->selected_index = (st->selected_index + MAX_ITEMS - 1) % MAX_ITEMS;
                }
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (wParam == VK_DOWN) {
                if (st->active_modal == MODAL_THEME_PICKER) {
                    st->selected_index = (st->selected_index + 1) % THEME_COUNT;
                } else if (st->submenu_open) {
                    int idx = st->selected_index % MAX_ITEMS;
                    int sub_n = st->catalogs[st->active_theme].items[idx].sub_count;
                    if (sub_n <= 0) sub_n = 1;
                    if (sub_n > MAX_SUBITEMS) sub_n = MAX_SUBITEMS;
                    st->sub_selected_index = (st->sub_selected_index + 1) % sub_n;
                } else {
                    st->selected_index = (st->selected_index + 1) % MAX_ITEMS;
                }
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (wParam == VK_RIGHT) {
                if (st->menu_open && !st->submenu_open) {
                    st->submenu_open = 1;
                    st->sub_selected_index = 0;
                } else if (st->active_theme == THEME_WIN8) {
                    st->selected_index = (st->selected_index + 1) % MAX_ITEMS;
                    if (st->selected_index >= 2) st->metro_scroll_x += 24;
                } else {
                    st->selected_index = (st->selected_index + 1) % MAX_ITEMS;
                }
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (wParam == VK_LEFT) {
                if (st->submenu_open) {
                    st->submenu_open = 0;
                } else if (st->active_theme == THEME_WIN8) {
                    st->selected_index = (st->selected_index + MAX_ITEMS - 1) % MAX_ITEMS;
                    if (st->metro_scroll_x > 0) {
                        st->metro_scroll_x -= 24;
                        if (st->metro_scroll_x < 0) st->metro_scroll_x = 0;
                    }
                } else {
                    st->selected_index = (st->selected_index + MAX_ITEMS - 1) % MAX_ITEMS;
                }
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (wParam == VK_RETURN) {
                ActivateSelection(st, hwnd);
                return 0;
            }
            break;
        }

        case WM_LBUTTONDOWN: {
            int x = (short)LOWORD(lParam);
            int y = (short)HIWORD(lParam);
            int bar_h;
            if (!st) break;
            bar_h = ClampTaskbarHeight(st->taskbar_height);

            if (st->active_modal != MODAL_NONE && !st->win_minimized) {
                RECT r = st->win_rect;
                int title_h = (st->ui_scale_pct > 100) ? 18 : 16;
                RECT rc_min, rc_max, rc_close;
                GetWindowCaptionButtons(r, title_h, &rc_min, &rc_max, &rc_close);

                if (PtInRectInclusive(rc_close, x, y)) {
                    st->active_modal = MODAL_NONE;
                    st->win_maximized = 0;
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }
                if (PtInRectInclusive(rc_max, x, y)) {
                    if (!st->win_maximized) {
                        st->win_restore_rect = st->win_rect;
                        SetRect(&st->win_rect, 2, 2, SCREEN_W - 2, SCREEN_H - bar_h - 2);
                        st->win_maximized = 1;
                    } else {
                        st->win_rect = st->win_restore_rect;
                        st->win_maximized = 0;
                    }
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }
                if (PtInRectInclusive(rc_min, x, y)) {
                    st->win_minimized = 1;
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }
                if (x >= r.left && x <= rc_min.left - 2 && y >= r.top && y <= r.top + title_h) {
                    st->dragging_win = 1;
                    st->drag_offset.x = x - r.left;
                    st->drag_offset.y = y - r.top;
                    SetCapture(hwnd);
                    return 0;
                }
            }

            if (StartHit(st, x, y, bar_h)) {
                st->start_pressed = 1;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            break;
        }

        case WM_MOUSEMOVE: {
            if (st && st->dragging_win && (wParam & MK_LBUTTON)) {
                int x = (short)LOWORD(lParam);
                int y = (short)HIWORD(lParam);
                int w = st->win_rect.right - st->win_rect.left;
                int h = st->win_rect.bottom - st->win_rect.top;
                int bar_h = ClampTaskbarHeight(st->taskbar_height);
                int nx = x - st->drag_offset.x;
                int ny = y - st->drag_offset.y;
                if (nx < 0) nx = 0;
                if (ny < 0) ny = 0;
                if (nx + w > SCREEN_W) nx = SCREEN_W - w;
                if (ny + h > SCREEN_H - bar_h) ny = SCREEN_H - bar_h - h;
                if (ny < 0) ny = 0;
                SetRect(&st->win_rect, nx, ny, nx + w, ny + h);
                st->win_maximized = 0;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            break;
        }

        case WM_LBUTTONUP: {
            int x = (short)LOWORD(lParam);
            int y = (short)HIWORD(lParam);
            int bar_h;
            int was_start_pressed;

            if (!st) break;
            if (GetCapture() == hwnd) ReleaseCapture();
            bar_h = ClampTaskbarHeight(st->taskbar_height);
            was_start_pressed = st->start_pressed;
            st->start_pressed = 0;

            if (st->dragging_win) {
                st->dragging_win = 0;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }

            if (st->active_modal != MODAL_NONE && st->win_minimized) {
                if (y >= SCREEN_H - bar_h && x > 84 && x < SCREEN_W - 84) {
                    st->win_minimized = 0;
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }
            }

            if (st->active_modal != MODAL_NONE && !st->win_minimized) {
                RECT r = st->win_rect;
                int title_h = (st->ui_scale_pct > 100) ? 18 : 16;
                int body_top = r.top + title_h;

                if (x < r.left || x > r.right || y < r.top || y > r.bottom) {
                    st->active_modal = MODAL_NONE;
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }

                if (st->active_modal == MODAL_THEME_PICKER) {
                    int row_h = (r.bottom - body_top - 10) / THEME_COUNT;
                    int idx;
                    if (row_h < 20) row_h = 20;
                    idx = (y - (body_top + 5)) / row_h;
                    if (idx >= 0 && idx < THEME_COUNT) {
                        st->selected_index = idx;
                        ActivateSelection(st, hwnd);
                    }
                    return 0;
                }

                if (st->active_modal == MODAL_DISPLAY_SETTINGS) {
                    if (y >= body_top + 6 && y <= body_top + 26) {
                        if (st->ui_scale_pct == 85) st->ui_scale_pct = 100;
                        else if (st->ui_scale_pct == 100) st->ui_scale_pct = 125;
                        else st->ui_scale_pct = 85;
                        _sntprintf(st->last_status, 127, _T("Scale %d%%"), st->ui_scale_pct);
                    } else if (y >= body_top + 30 && y <= body_top + 50) {
                        st->taskbar_height++;
                        if (st->taskbar_height > MAX_TASKBAR_H) st->taskbar_height = MIN_TASKBAR_H;
                        _sntprintf(st->last_status, 127, _T("Bar %dpx"), st->taskbar_height);
                    } else if (y >= body_top + 54 && y <= body_top + 74) {
                        if (st->icon_size == 16) st->icon_size = 24;
                        else if (st->icon_size == 24) st->icon_size = 32;
                        else st->icon_size = 16;
                        _sntprintf(st->last_status, 127, _T("Icons %dpx"), st->icon_size);
                    } else if(y>=body_top+94 && y<body_top+114) {
                        int dir=x<r.left+65?-1:(x>=r.right-65?1:0);
                        if(dir && CycleWallpaper(st,dir)) SaveSettingsToIni(st);
                    } else if(y>=body_top+116 && y<body_top+136) {
                        st->quality_level=(st->quality_level+1)%3;
                        KillTimer(hwnd,TIMER_ANIM_ID); SetTimer(hwnd,TIMER_ANIM_ID,anim_ms[st->quality_level],NULL); SaveSettingsToIni(st);
                    } else if (y >= body_top + 138 && y <= body_top + 158) {
                        SaveSettingsToIni(st);
                        _tcsncpy(st->last_status, _T("Saved to INI"), 127);
                        st->active_modal = MODAL_NONE;
                    }
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }

                return 0;
            }

            if (x >= SCREEN_W - 92 &&
                ((st->active_theme == THEME_WIN8 && y <= bar_h) ||
                 (st->active_theme != THEME_WIN8 && y >= SCREEN_H - bar_h))) {
                st->menu_open = 0;
                st->submenu_open = 0;
                OpenThemedModal(st, hwnd, MODAL_SYS_STATUS);
                return 0;
            }

            { int tx=SCREEN_W-((st->ui_scale_pct>100)?92:78)-2;
              int ty=st->active_theme==THEME_WIN8?0:SCREEN_H-bar_h;
              if(x>=tx && x<tx+19 && y>=ty && y<ty+bar_h) {
                  st->sound_enabled=!st->sound_enabled; if(!st->sound_enabled) StopThemeSound(st); else ThemeSound(st,_T("Sounds\\click.wav"));
                  SaveSettingsToIni(st); InvalidateRect(hwnd,NULL,FALSE); return 0;
              }
            }
            if (was_start_pressed ||
                StartHit(st, x, y, bar_h)) {
                st->menu_open = !st->menu_open;
                if(st->menu_open) ThemeSound(st,_T("Sounds\\menu.wav"));
                if (!st->menu_open) st->submenu_open = 0;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }

            if (st->menu_open) {
                LauncherEntry *items = st->catalogs[st->active_theme].items;
                int count = st->catalogs[st->active_theme].count;
                int row_h = st->active_theme == THEME_SIMS ? 18 : ((st->icon_size <= 16) ? 18 : 21);
    int header_h = st->active_theme == THEME_SIMS ? 44 : 0;
                int menu_w = (st->ui_scale_pct > 100) ? 152 : 132;
                int menu_h;
                int menu_bottom_y = (st->active_theme == THEME_WIN8) ? (SCREEN_H - 4) : (SCREEN_H - bar_h);
                int menu_y;

                if (count > MAX_ITEMS) count = MAX_ITEMS;
                menu_h = count * row_h + 6 + header_h;
                menu_y = menu_bottom_y - menu_h - 1;
                if (menu_y < 2) menu_y = 2;

                if(header_h && x>=7 && x<39 && y>=menu_y+3 && y<menu_y+35) {
                    if(CycleAvatar(st,1)) { SaveSettingsToIni(st); ThemeSound(st,_T("Sounds\\click.wav")); }
                    InvalidateRect(hwnd,NULL,FALSE); return 0;
                }
                if(header_h && x>=43 && x<3+menu_w-4 && y>=menu_y+27 && y<menu_y+43) {
                    st->sims_moodlet=(st->sims_moodlet+1)%5; SaveSettingsToIni(st); PlaySimsMoodletSound(st); InvalidateRect(hwnd,NULL,FALSE); return 0;
                }
                if (st->submenu_open && x > 3 + menu_w) {
                    int idx = st->selected_index % (count > 0 ? count : 1);
                    int sub_n = (items[idx].sub_count > 0) ? items[idx].sub_count : 1;
                    int sub_row_h = 18;
                    int sw = 142;
                    int sh;
                    int sx = 3 + menu_w + 2;
                    int sy = menu_y + header_h + idx * row_h;
                    int sidx;

                    if (sub_n > MAX_SUBITEMS) sub_n = MAX_SUBITEMS;
                    sh = sub_n * sub_row_h + 6;
                    if (sx + sw > SCREEN_W - 2) sx = 3 - sw - 2;
                    if (sx < 2) sx = 2;
                    if (sy + sh > menu_bottom_y - 1) sy = menu_bottom_y - sh - 1;
                    if (sy < 2) sy = 2;

                    if (x >= sx && x <= sx + sw && y >= sy + 3 && y <= sy + 3 + sub_n * sub_row_h) {
                        sidx = (y - (sy + 3)) / sub_row_h;
                        if (sidx >= 0 && sidx < sub_n) {
                            st->sub_selected_index = sidx;
                            ExecuteSubmenuAction(st, hwnd, &items[idx].subitems[sidx]);
                            return 0;
                        }
                    }
                }

                if (x >= 3 && x <= 3 + menu_w && y >= menu_y + header_h + 3 && y < menu_y + header_h + 3 + count * row_h) {
                    int idx = (y - (menu_y + header_h + 3)) / row_h;
                    if (idx >= 0 && idx < count) {
                        st->selected_index = idx;
                        if (items[idx].sub_count > 0) {
                            st->submenu_open = 1;
                            st->sub_selected_index = 0;
                        } else if (items[idx].target_path[0]) {
                            st->menu_open = 0;
                            LaunchExternalProgram(st, hwnd, items[idx].target_path);
                        } else {
                            st->submenu_open = 1;
                            st->sub_selected_index = 0;
                        }
                        InvalidateRect(hwnd, NULL, FALSE);
                        return 0;
                    }
                }

                st->menu_open = 0;
                st->submenu_open = 0;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }

            {
                int i, count = st->catalogs[st->active_theme].count;
                if (count > MAX_ITEMS) count = MAX_ITEMS;
                for (i = 0; i < count; ++i) {
                    RECT cell, ic;
                    GetDesktopIconRect(st, i, &cell, &ic);
                    if (PtInRectInclusive(cell, x, y)) {
                        st->selected_index = i;
                        ActivateSelection(st, hwnd);
                        return 0;
                    }
                }
            }
            break;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (st && st->hBackDC) RenderFrame(st, hdc, &ps.rcPaint);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DESTROY: {
            if (GetCapture() == hwnd) ReleaseCapture();
            KillTimer(hwnd, TIMER_CLOCK_ID);
            KillTimer(hwnd, TIMER_ANIM_ID);
            if (st) {
                StopThemeSound(st);
                FreeThemeBitmaps(st);
                FreeCachedFonts(st);
                ReleaseDynamicApis(&st->api);
                if (st->child_process) CloseHandle(st->child_process);
                if (st->hBackDC) DeleteDC(st->hBackDC);
                if (st->hBackBmp) DeleteObject(st->hBackBmp);
                HeapFree(GetProcessHeap(), 0, st);
                SetWindowLongPtr(hwnd, GWLP_USERDATA, 0);
            }
            PostQuitMessage(0);
            return 0;
        }
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

#ifdef _WIN32_WCE
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow)
#else
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
#endif
{
    const TCHAR CLASS_NAME[] = _T("C710MultiThemeLauncherClass");
    WNDCLASS wc;
    HWND hwnd;
    MSG msg;

    (void)hPrevInstance;
    (void)lpCmdLine;

    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = C710WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);

    if (!RegisterClass(&wc)) return 1;

    hwnd = CreateWindowEx(
        0, CLASS_NAME, _T("C710 Multi-Theme Launcher"),
        WS_VISIBLE | WS_POPUP, 0, 0, SCREEN_W, SCREEN_H,
        NULL, NULL, hInstance, NULL
    );
    if (!hwnd) return 1;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    while (GetMessage(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}