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
#include "C710_Arrange.h"

#define SCREEN_W          320
#define SCREEN_H          240
#define MAX_ITEMS         8
#define MAX_SUBITEMS      8
#define LABEL_LEN         48
#define SUB_LEN           64
#define PATH_LEN          260
#define ICON_NAME_LEN     48
#define FONT_NAME_LEN     32

#include "C710_Layout.h"

#define TIMER_CLOCK_ID    1
#define TIMER_ANIM_ID     2
#define TIMER_HOME_ID     3
#define BROWSER_LIMIT     512
#define ROOT_COUNT        10

#ifdef _WIN32_WCE
#ifndef GWLP_USERDATA
#define GWLP_USERDATA GWL_USERDATA
#define GetWindowLongPtr GetWindowLong
#define SetWindowLongPtr SetWindowLong
#define LONG_PTR LONG
#endif
#endif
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
    MODAL_DISPLAY_SETTINGS = 5,
    MODAL_KEY_LEARN = 6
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
    HBITMAP hSubPanel;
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
#ifndef _WIN32_WCE
    HMODULE hMsimg;
#endif
    PFN_TRANSPARENTIMAGE pfnTransparentImage;
    int apis_resolved;
} DynamicApiTable;

typedef struct { TCHAR name[MAX_PATH]; int directory; } BrowserEntry;
typedef struct {TCHAR id[48],name[48];ThemeId layout;} C710ThemeInfo;
typedef struct {HANDLE process;DWORD pid;HWND window;DWORD started;int hidden;TCHAR path[MAX_PATH];} C710Task;
typedef SHORT (WINAPI *PFN_ASYNC_KEY)(int);
#ifdef _WIN32_WCE
typedef DWORD C710_WAVE_HANDLE;
#else
typedef UINT_PTR C710_WAVE_HANDLE;
#endif
typedef UINT (WINAPI *PFN_WAVE_GET)(C710_WAVE_HANDLE, DWORD *);
typedef UINT (WINAPI *PFN_WAVE_SET)(C710_WAVE_HANDLE, DWORD);

typedef struct {
    ThemeId active_theme;
    TCHAR custom_theme[48];C710ThemeInfo custom_list[64];int custom_count;
    int widget_mask,show_date,tray_text_set,menu_text_set,selection_set;
    COLORREF desktop_text,widget_text,widget_background,tray_text,menu_text,selection;
    int desk_custom,desk_pos[11],desk_edit,desk_drag,desk_drag_dx,desk_target,desk_focus,desk_items_open;
    int text_set[10]; COLORREF text_colors[10];
    HBITMAP selection_bitmap,menu_selection_bitmap,tray_strip;
    C710Task tasks[6];int task_count,task_overflow,tray_open,start_caption;
    HBITMAP widget_panel,tray_panel,task_button;
    int ui_scale_pct;      /* derived from height */
    int taskbar_height;    /* 24, 27, 30 */
    int preset_override;
    int icon_size;         /* follows height */
    int font_pt;           /* base pt, e.g. 8 or 9 */
    TCHAR font_face[FONT_NAME_LEN];

    int menu_open;
    int submenu_open;
    int start_pressed;
    int selected_index;
    int sub_selected_index;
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
    int child_terminating, home_key, home_event, home_button, autostart_hotkey;
    HANDLE home_event_handle;
    PFN_ASYNC_KEY async_key;
    unsigned char keyprev[256];
    int home_polling, learn_ready;
    DWORD saved_volume;
    int muted;
    int audio_ready,audio_stereo,audio_open,audio_drag,audio_pressed;
    DWORD audio_pair,audio_balance;
    UINT audio_device;
    HMODULE audio_lib;
    PFN_WAVE_GET wave_get;
    PFN_WAVE_SET wave_set;
    TCHAR browser_dir[MAX_PATH], free_text[32];
    BrowserEntry *browser_entries;
    int browser_count, browser_truncated;


    /* Draggable / closable / min-max themed window state */
    ModalType active_modal;
    RECT win_rect;
    RECT win_restore_rect;
    int win_maximized;
    int win_minimized;
    int dragging_win;
    int caption_click;
    POINT drag_offset;
    int modal_scroll;

    /* Backbuffer, cached fallback wallpaper, cached fonts, dynamic APIs, and theme skin handles */
    void *back_pixels;
    HBITMAP hBackBmp;
    HDC hBackDC;
    HBITMAP hFallbackWallBmp;
    ThemeId fallback_wall_theme;
    HFONT hUiFont;
    HFONT hUiFontBold;
    HFONT hXpFont;
    int xp_font_bar;
    int cached_font_h;
    TCHAR cached_font_face[FONT_NAME_LEN];
    DynamicApiTable api;
    SkinAssetSet skin;
    HANDLE skin_log; /* only open during a theme load */
    int taskbar_skin_drawn;
    int skin_draw_error_logged;

    int ini_loaded;
    TCHAR base_dir[MAX_PATH];
    ThemeCatalogData catalogs[THEME_COUNT];
    TCHAR last_status[128];
} LauncherState;



typedef struct {HBITMAP bmp;void *bits;unsigned char *a;int w,h,stride,legacy;unsigned bytes;} C710AlphaAsset;
static C710AlphaAsset c710_alpha[32];static unsigned c710_alpha_bytes;
static void C710ForgetAlpha(HBITMAP bmp);
#ifndef _WIN32_WCE
static int c710_preview_mode;
#endif
/* BAKED_ASSETS_HERE */

static int ResolveToolPath(const LauncherState *st, const TCHAR *rel, TCHAR *out, size_t cap);
static void InitDynamicApis(LauncherState *st) {
    DynamicApiTable *api=&st->api;
    if (!api || api->apis_resolved) return;
    ZeroMemory(api, sizeof(*api));

    api->hCoreDll = LoadLibrary(_T("coredll.dll"));
    if (api->hCoreDll) {
#ifdef _WIN32_WCE
        api->pfnTransparentImage = (PFN_TRANSPARENTIMAGE)GetProcAddress(api->hCoreDll, _T("TransparentImage"));
#else
        api->pfnTransparentImage = (PFN_TRANSPARENTIMAGE)GetProcAddress(api->hCoreDll, "TransparentImage");
#endif
    }

#ifndef _WIN32_WCE
    api->hMsimg=LoadLibrary(_T("msimg32.dll"));
    if(api->hMsimg)api->pfnTransparentImage=(PFN_TRANSPARENTIMAGE)GetProcAddress(api->hMsimg,"TransparentBlt");
#endif
    api->apis_resolved = 1;
}

static void ReleaseDynamicApis(DynamicApiTable *api) {
    if (!api) return;
#ifndef _WIN32_WCE
    if(api->hMsimg)FreeLibrary(api->hMsimg);api->hMsimg=NULL;
#endif
    api->pfnTransparentImage = NULL;
    if (api->hCoreDll) FreeLibrary(api->hCoreDll);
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

static const TCHAR *ActiveThemeFolder(const LauncherState *st,ThemeId t){return t==st->active_theme&&st->custom_theme[0]?st->custom_theme:GetThemeFolderName(t);}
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
        C710ForgetAlpha(*phBmp);
        DeleteObject(*phBmp);
        *phBmp = NULL;
    }
}

static void FreeThemeBitmaps(LauncherState *st) {
    int i;
    if (!st) return;
    DeleteSafeBitmap(&st->selection_bitmap);DeleteSafeBitmap(&st->menu_selection_bitmap);DeleteSafeBitmap(&st->tray_strip);
    DeleteSafeBitmap(&st->widget_panel);DeleteSafeBitmap(&st->tray_panel);DeleteSafeBitmap(&st->task_button);
    DeleteSafeBitmap(&st->skin.hWallpaper);
    DeleteSafeBitmap(&st->skin.hAvatar);
    DeleteSafeBitmap(&st->skin.hTaskbar);
    DeleteSafeBitmap(&st->skin.hStartBtn);
    DeleteSafeBitmap(&st->skin.hStartBtnActive);
    DeleteSafeBitmap(&st->skin.hMenuPanel);
    DeleteSafeBitmap(&st->skin.hSubPanel);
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
    if(st->hXpFont){DeleteObject(st->hXpFont);st->hXpFont=NULL;}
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

static const TCHAR *RootAt(const LauncherState *st, int i) {
    static const TCHAR *roots[] = {_T("\\Storage Card"), _T("\\Storage Card\\WinLauncher"),
        _T("\\SDMMC"), _T("\\SDMMC\\WinLauncher"), _T("\\My Flash Disk"), _T("\\My Flash Disk\\WinLauncher"),
        _T("\\Storage Card\\Launcher"), _T("\\SDMMC\\Launcher"), _T("\\My Flash Disk\\Launcher")};
    return i == 0 ? st->base_dir : roots[i-1];
}
static int JoinPath(const TCHAR *root, const TCHAR *rel, TCHAR *out, size_t cap) {
    size_t a,b; int slash;
    if (!root || !root[0] || !rel || !rel[0] || !out || !cap) return 0;
    a=_tcslen(root); b=_tcslen(rel); slash=root[a-1]!=_T('\\');
    if (a+b+slash>=cap) {out[0]=0;return 0;}
    _tcscpy(out,root); if(slash) _tcscat(out,_T("\\")); _tcscat(out,rel); return 1;
}
static int ResolveToolPath(const LauncherState *st, const TCHAR *rel, TCHAR *out, size_t cap) {
    int r; if (!out || !cap) return 0; out[0]=0;
    if (!rel || !rel[0]) return 0;
    if (rel[0]==_T('\\') || rel[0]==_T('/') || (rel[1]==_T(':'))) {
        if (_tcslen(rel)<cap && FileExistsT(rel)) { _tcscpy(out,rel); return 1; } return 0;
    }
    for(r=0;r<ROOT_COUNT;r++) if(JoinPath(RootAt(st,r),rel,out,cap) && FileExistsT(out)) return 1;
    out[0]=0;return 0;
}
static int PersistentPath(const LauncherState *st,const TCHAR *name,TCHAR *out,size_t cap) {
#ifdef _WIN32_WCE
    if (_tcsnicmp(st->base_dir,_T("\\Windows"),8)!=0 && st->base_dir[0] && _tcscmp(st->base_dir,_T("\\")) && JoinPath(st->base_dir,name,out,cap)) return 1;
    return JoinPath(_T("\\Storage Card"),name,out,cap);
#else
    return JoinPath(st->base_dir,name,out,cap);
#endif
}
/* C710_BMP_DECODER_BEGIN: portable file parser; host tests extract this block. */
#define SKIN_MAX_DIM 640U
#define SKIN_MAX_PIXELS (640U * 480U)
#define SKIN_MAX_FILE (2U * 1024U * 1024U)
typedef struct {
    unsigned int width, height, src_stride, dst_stride, offset, bpp;
    unsigned int masks[3];
    int top_down;
} C710BmpInfo;
static unsigned int BmpU16(const unsigned char *p) {
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}
static unsigned int BmpU32(const unsigned char *p) {
    return BmpU16(p) | (BmpU16(p+2) << 16);
}
/* Return a precise diagnostic, or NULL for success. Only bounded arithmetic. */
static const char *BmpInspect(const unsigned char *b, size_t n, C710BmpInfo *i) {
    unsigned int dib,w,h,rawh,compression,required,palette=0,used,declared;
    if (!b || !i || n<54 || n>SKIN_MAX_FILE) return "file length outside supported range";
    if (b[0]!='B' || b[1]!='M') return "not a BMP file";
    dib=BmpU32(b+14); declared=BmpU32(b+2);
    if (dib!=40 && dib!=52 && dib!=56 && dib!=108 && dib!=124) return "unsupported DIB header";
    if (dib>n-14) return "truncated DIB header";
    if (declared && (declared>n || declared<14+dib)) return "invalid BMP file size";
    memset(i,0,sizeof(*i));
    w=BmpU32(b+18); rawh=BmpU32(b+22);
    i->top_down=(rawh & 0x80000000U)!=0;
    h=i->top_down ? 0U-rawh : rawh;
    if (!w || !h || w>SKIN_MAX_DIM || h>SKIN_MAX_DIM || w*h>SKIN_MAX_PIXELS) return "dimensions exceed 640 x 640 / 307200 pixel limit";
    if (BmpU16(b+26)!=1) return "invalid plane count";
    i->width=w; i->height=h; i->bpp=BmpU16(b+28); compression=BmpU32(b+30);
    required=14+dib; i->offset=BmpU32(b+10);
    if (compression==0) {
        switch(i->bpp) {
        case 1: case 4: case 8:
            used=BmpU32(b+46); palette=used?used:(1U<<i->bpp);
            if (palette>(1U<<i->bpp)) return "invalid palette size";
            required+=palette*4; break;
        case 16: i->masks[0]=0x7c00; i->masks[1]=0x03e0; i->masks[2]=0x001f; break;
        case 24: case 32: break;
        default: return "unsupported RGB bit depth";
        }
    } else if (compression==3 && (i->bpp==16 || i->bpp==32)) {
        if (dib==40) required+=12;
        if (required>n || n<66) return "missing bit masks";
        i->masks[0]=BmpU32(b+54); i->masks[1]=BmpU32(b+58); i->masks[2]=BmpU32(b+62);
        if (i->bpp==16) {
            if (i->masks[0]!=0xf800 || i->masks[1]!=0x07e0 || i->masks[2]!=0x001f) {
                if (i->masks[0]!=0x7c00 || i->masks[1]!=0x03e0 || i->masks[2]!=0x001f) return "unsupported 16-bit masks (use 565 or 555)";
            }
        } else if (i->masks[0]!=0x00ff0000 || i->masks[1]!=0x0000ff00 || i->masks[2]!=0x000000ff) return "unsupported 32-bit masks";
    } else return "compressed or unsupported BMP encoding";
    i->src_stride=((w*i->bpp+31U)/32U)*4U;
    i->dst_stride=((w*16U+31U)/32U)*4U;
    if (i->offset<required || i->offset>n || i->src_stride*h>n-i->offset) return "truncated or invalid pixel data";
    if (declared && (i->offset>declared || i->src_stride*h>declared-i->offset)) return "pixel data exceeds declared file size";
    /* biSizeImage is advisory for uncompressed BMPs; actual padded rows are authoritative. */
    if (palette) {
        unsigned int y,x,index; const unsigned char *row;
        for(y=0;y<h;y++) {
            row=b+i->offset+y*i->src_stride;
            for(x=0;x<w;x++) {
                index=i->bpp==8 ? row[x] : i->bpp==4 ? ((row[x/2]>>((1-x%2)*4))&15U) : ((row[x/8]>>(7-x%8))&1U);
                if(index>=palette) return "pixel index exceeds palette";
            }
        }
    }
    return NULL;
}
static unsigned int BmpRGB565(unsigned int r,unsigned int g,unsigned int bl) {
    return ((r>>3)<<11) | ((g>>2)<<5) | (bl>>3);
}
static void BmpDecode565(const unsigned char *b,const C710BmpInfo *i,unsigned char *out) {
    unsigned int y,x,v,r,g,bl,index;
    const unsigned char *src,*p,*pal=b+14+BmpU32(b+14);
    unsigned char *dst;
    for(y=0;y<i->height;y++) {
        src=b+i->offset+(i->top_down ? i->height-1-y : y)*i->src_stride;
        dst=out+y*i->dst_stride;
        memset(dst,0,i->dst_stride);
        for(x=0;x<i->width;x++) {
            if(i->bpp==16) {
                v=BmpU16(src+2*x);
                if(i->masks[0]==0xf800) { /* preserve original 565 values exactly */ }
                else { g=(v>>5)&31U; v=((v&0x7c00)<<1)|(((g<<1)|(g>>4))<<5)|(v&31U); }
            } else {
                if(i->bpp>=24) p=src+x*(i->bpp/8);
                else {
                    index=i->bpp==8 ? src[x] : i->bpp==4 ? ((src[x/2]>>((1-x%2)*4))&15U) : ((src[x/8]>>(7-x%8))&1U);
                    p=pal+4*index;
                }
                bl=p[0]; g=p[1]; r=p[2]; v=BmpRGB565(r,g,bl);
            }
            dst[2*x]=(unsigned char)v; dst[2*x+1]=(unsigned char)(v>>8);
        }
    }
}
/* C710_BMP_DECODER_END */
#include "C710_Images.h"

/* Theme diagnostics are best effort; never prevent the launcher from opening. */
static void SkinLog(LauncherState *st,const TCHAR *status,const TCHAR *path,const char *detail) {
    char line[1024], p[600], a[96]; DWORD written;
    if (!st->skin_log || st->skin_log==INVALID_HANDLE_VALUE) return;
#ifdef UNICODE
    if(!WideCharToMultiByte(CP_ACP,0,path,-1,p,sizeof(p),NULL,NULL)) strcpy(p,"(path conversion failed)");
    if(!WideCharToMultiByte(CP_ACP,0,status,-1,a,sizeof(a),NULL,NULL)) strcpy(a,"STATUS");
#else
    strncpy(p,path,sizeof(p)-1);p[sizeof(p)-1]=0;
    strncpy(a,status,sizeof(a)-1);a[sizeof(a)-1]=0;
#endif
    /* Inputs are bounded by MAX_PATH, short status literals and decoder messages. */
    sprintf(line,"%s | %s | %.250s\r\n",a,p,detail?detail:"");
    line[sizeof(line)-1]=0;
    WriteFile(st->skin_log,line,(DWORD)strlen(line),&written,NULL);
}
static const TCHAR *SkinRootAt(const LauncherState *st,int i) {
    /* EXE folder, named Launcher folders, then legacy roots. */
    static const int order[ROOT_COUNT]={0,7,8,9,1,2,3,4,5,6};
    return RootAt(st,order[i]);
}
static void BeginSkinLog(LauncherState *st) {
    TCHAR path[MAX_PATH]; int i;
    st->skin_log=INVALID_HANDLE_VALUE;
    if(PersistentPath(st,_T("theme_debug.txt"),path,MAX_PATH))
        st->skin_log=CreateFile(path,GENERIC_WRITE,FILE_SHARE_READ,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
#ifdef _WIN32_WCE
    if(st->skin_log==INVALID_HANDLE_VALUE && JoinPath(_T("\\Storage Card"),_T("theme_debug.txt"),path,MAX_PATH))
        st->skin_log=CreateFile(path,GENERIC_WRITE,FILE_SHARE_READ,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
#endif
    SkinLog(st,_T("THEME"),ActiveThemeFolder(st,st->active_theme),"C710 Universal Skin v3 (RGB565 + alpha)");
    SkinLog(st,_T("EXE DIR"),st->base_dir,"");
    for(i=0;i<ROOT_COUNT;i++) SkinLog(st,_T("SEARCH ROOT"),SkinRootAt(st,i),"");
}
static void EndSkinLog(LauncherState *st) {
    if(st->skin_log && st->skin_log!=INVALID_HANDLE_VALUE) CloseHandle(st->skin_log);
    st->skin_log=INVALID_HANDLE_VALUE;
}
static void SkinDrawFailure(LauncherState *st) {
    TCHAR path[MAX_PATH];
    if(!st || st->skin_draw_error_logged) return;
    st->skin_draw_error_logged=1;
    if(PersistentPath(st,_T("theme_debug.txt"),path,MAX_PATH))
        st->skin_log=CreateFile(path,GENERIC_WRITE,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
#ifdef _WIN32_WCE
    if(st->skin_log==INVALID_HANDLE_VALUE && JoinPath(_T("\\Storage Card"),_T("theme_debug.txt"),path,MAX_PATH))
        st->skin_log=CreateFile(path,GENERIC_WRITE,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
#endif
    if(st->skin_log && st->skin_log!=INVALID_HANDLE_VALUE) {
        SetFilePointer(st->skin_log,0,NULL,FILE_END);
        SkinLog(st,_T("DRAW FAILED"),ActiveThemeFolder(st,st->active_theme),"GDI draw failure; affected element uses fallback (first failure only)");
    }
    EndSkinLog(st);
}
static HBITMAP LoadExternalBmpFile(LauncherState *st,const TCHAR *full_path) {
    HANDLE f; DWORD size,got=0; unsigned char *raw=NULL; void *bits=NULL;
    HBITMAP bmp=NULL; C710BmpInfo info; const char *err="could not open file";
    struct { BITMAPINFOHEADER h; DWORD masks[3]; } bi;
    HDC dc=NULL; int release_dc=0;
    if(!st || !full_path || !full_path[0]) return NULL;
    f=CreateFile(full_path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE) goto done;
    size=GetFileSize(f,NULL);
    if(size<8 || size>SKIN_MAX_FILE) {err="file length outside supported range";goto done;}
    raw=(unsigned char*)HeapAlloc(GetProcessHeap(),0,size);
    if(!raw) {err="out of memory reading BMP";goto done;}
    if(!ReadFile(f,raw,size,&got,NULL) || got!=size) {err="file read failed or short read";goto done;}
    if(raw[0]!='B'||raw[1]!='M') {bmp=C710DecodeOther(st,raw,got);err=bmp?NULL:"unsupported/corrupt compressed image or memory limit";goto done;}
    err=BmpInspect(raw,got,&info);
    if(err) goto done;
    if(info.dst_stride*info.height>C710_ASSET_CAP-c710_alpha_bytes||C710FreeImageSlot()<0){err="decoded asset cache limit";goto done;}
    ZeroMemory(&bi,sizeof(bi));
    bi.h.biSize=sizeof(BITMAPINFOHEADER);bi.h.biWidth=info.width;bi.h.biHeight=info.height;
    bi.h.biPlanes=1;bi.h.biBitCount=16;bi.h.biCompression=BI_BITFIELDS;
    bi.h.biSizeImage=info.dst_stride*info.height;
    bi.masks[0]=0xf800;bi.masks[1]=0x07e0;bi.masks[2]=0x001f;
    dc=st->hBackDC;
    if(!dc) {dc=GetDC(NULL);release_dc=dc!=NULL;}
    if(!dc) {err="GetDC failed";goto done;}
    bmp=CreateDIBSection(dc,(BITMAPINFO*)&bi,DIB_RGB_COLORS,&bits,NULL,0);
    if(!bmp || !bits) {if(bmp) DeleteObject(bmp);bmp=NULL;err="CreateDIBSection RGB565 failed";goto done;}
    BmpDecode565(raw,&info,(unsigned char*)bits);
    if(!C710RegisterLegacy(bmp,bits,info.width,info.height,info.dst_stride)){DeleteObject(bmp);bmp=NULL;err="decoded asset cache limit";goto done;}
    err=NULL;
done:
    if(release_dc) ReleaseDC(NULL,dc);
    if(raw) HeapFree(GetProcessHeap(),0,raw);
    if(f!=INVALID_HANDLE_VALUE) CloseHandle(f);
    if(bmp) {
        BITMAP bm;
        if(!GetObject(bmp,sizeof(bm),&bm) || bm.bmWidth<=0 || bm.bmHeight<=0) {
            C710ForgetAlpha(bmp);DeleteObject(bmp);bmp=NULL;err="invalid GDI bitmap handle";
        }
    }
    SkinLog(st,bmp?_T("LOADED"):_T("FAILED"),full_path,err?err:"bitmap ready");
    return bmp;
}
static int ResolveSkinVariant(const TCHAR *root,const TCHAR *rel,TCHAR *out,size_t cap) {
    static const TCHAR *ext[]={_T(".c7a"),_T(".png"),_T(".jpg"),_T(".jpeg"),_T(".gif"),_T(".tga"),_T(".bmp")};
    TCHAR alt[MAX_PATH];size_t n=_tcslen(rel);int i;
    if(n>=4&&n<MAX_PATH-2&&!_tcsicmp(rel+n-4,_T(".bmp"))) {
        for(i=0;i<7;i++){_tcscpy(alt,rel);_tcscpy(alt+n-4,ext[i]);if(JoinPath(root,alt,out,cap)&&FileExistsT(out))return 1;}
        return 0;
    }
    return JoinPath(root,rel,out,cap)&&FileExistsT(out);
}
static int ResolveSkinBmpPath(const LauncherState *st,ThemeId theme,const TCHAR *rel_file,TCHAR *out_path,size_t out_chars) {
    TCHAR rel[MAX_PATH],dir[MAX_PATH]; int r;
    if(!JoinPath(_T("Themes"),ActiveThemeFolder(st,theme),dir,MAX_PATH) || !JoinPath(dir,rel_file,rel,MAX_PATH)) return 0;
    for(r=0;r<ROOT_COUNT;r++) if(ResolveSkinVariant(SkinRootAt(st,r),rel,out_path,out_chars)) return 1;
    out_path[0]=0;
    return 0;
}
static HBITMAP LoadThemeAsset(LauncherState *st,const TCHAR *file) {
    TCHAR path[MAX_PATH];
    if(ResolveSkinBmpPath(st,st->active_theme,file,path,MAX_PATH)) return LoadExternalBmpFile(st,path);
    SkinLog(st,_T("MISSING"),file,"using fallback if this element is drawn");return NULL;
}
static int ResolveAppIconBmpPath(const LauncherState *st,ThemeId theme,const TCHAR *icon_name,TCHAR *out_path,size_t out_chars) {
    TCHAR rel[MAX_PATH],name[ICON_NAME_LEN+5]; int r;size_t len;
    if(!icon_name || !icon_name[0] || _tcslen(icon_name)>=ICON_NAME_LEN || _tcschr(icon_name,_T('\\')) || _tcschr(icon_name,_T('/')) || _tcschr(icon_name,_T(':'))) return 0;
    len=_tcslen(icon_name);_tcscpy(name,icon_name);
    {TCHAR *dot=_tcsrchr(name,_T('.'));if(dot&&(!_tcsicmp(dot,_T(".png"))||!_tcsicmp(dot,_T(".jpg"))||!_tcsicmp(dot,_T(".jpeg"))||!_tcsicmp(dot,_T(".gif"))||!_tcsicmp(dot,_T(".tga"))||!_tcsicmp(dot,_T(".c7a"))))_tcscpy(dot,_T(".bmp"));else if(len<4||_tcsicmp(name+len-4,_T(".bmp")))_tcscat(name,_T(".bmp"));}
    if(!JoinPath(_T("Icons"),name,rel,MAX_PATH)) return 0;
    if(ResolveSkinBmpPath(st,theme,rel,out_path,out_chars)) return 1;
    /* Legacy common icons remain supported, but never shadow theme-specific icons. */
    for(r=0;r<ROOT_COUNT;r++) if(ResolveSkinVariant(SkinRootAt(st,r),rel,out_path,out_chars)) return 1;
    out_path[0]=0;
    return 0;
}
static const char *wall_keys[THEME_COUNT]={"xp_wallpaper","win7_wallpaper","win8_wallpaper","win11_wallpaper","oneui9_wallpaper","sims_wallpaper"};
static const int anim_ms[3]={500,100,50};
static const int particle_count[3]={6,16,30};
/* Keep legacy logical BMP names in INI while allowing newer on-disk formats. */
static int C710LogicalBmpName(TCHAR *out,const TCHAR *name){
    const TCHAR *dot=_tcsrchr(name,_T('.'));size_t n;
    if(!dot)return 0;
    if(_tcsicmp(dot,_T(".bmp"))&&_tcsicmp(dot,_T(".c7a"))&&_tcsicmp(dot,_T(".png"))&&_tcsicmp(dot,_T(".jpg"))&&_tcsicmp(dot,_T(".jpeg"))&&_tcsicmp(dot,_T(".gif"))&&_tcsicmp(dot,_T(".tga")))return 0;
    n=(size_t)(dot-name);if(n+5>MAX_PATH)return 0;memcpy(out,name,n*sizeof(TCHAR));_tcscpy(out+n,_T(".bmp"));return 1;
}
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
    TCHAR rel[MAX_PATH];
    TCHAR pattern[MAX_PATH], first[MAX_PATH], next[MAX_PATH], path[MAX_PATH];
    TCHAR *cur=st->wallpaper[st->active_theme]; int r;
    WIN32_FIND_DATA fd; HANDLE h; HBITMAP bmp;
    first[0]=next[0]=0;
    for(r=0;r<ROOT_COUNT;r++) {
        _sntprintf(rel,MAX_PATH-1,_T("Themes\\%s\\wallpaper*"),ActiveThemeFolder(st,st->active_theme)); rel[MAX_PATH-1]=0;
        if(!JoinPath(SkinRootAt(st,r),rel,pattern,MAX_PATH)) continue;
        h=FindFirstFile(pattern,&fd); if(h==INVALID_HANDLE_VALUE) continue;
        do {
            TCHAR n[MAX_PATH];
            if((fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||!C710LogicalBmpName(n,fd.cFileName)||!ValidWallpaper(n)) continue;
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
    TCHAR rel[MAX_PATH];
    TCHAR pattern[MAX_PATH], first[MAX_PATH], next[MAX_PATH], path[MAX_PATH];
    TCHAR *cur=st->sims_avatar; int r;
    WIN32_FIND_DATA fd; HANDLE h; HBITMAP bmp;
    first[0]=next[0]=0;
    for(r=0;r<ROOT_COUNT;r++) {
        _sntprintf(rel,MAX_PATH-1,_T("Themes\\%s\\avatar*"),ActiveThemeFolder(st,st->active_theme)); rel[MAX_PATH-1]=0;
        if(!JoinPath(SkinRootAt(st,r),rel,pattern,MAX_PATH)) continue;
        h=FindFirstFile(pattern,&fd); if(h==INVALID_HANDLE_VALUE) continue;
        do {
            TCHAR n[MAX_PATH];
            if((fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||!C710LogicalBmpName(n,fd.cFileName)||!ValidAvatar(n)) continue;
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
    BeginSkinLog(st);
    st->skin_draw_error_logged=0;

    st->skin.hWallpaper = LoadThemeAsset(st,st->wallpaper[st->active_theme]);
    if (!st->skin.hWallpaper && _tcsicmp(st->wallpaper[st->active_theme],_T("wallpaper.bmp"))) {
        _tcscpy(st->wallpaper[st->active_theme],_T("wallpaper.bmp"));
        st->skin.hWallpaper=LoadThemeAsset(st,_T("wallpaper.bmp"));
    }
    st->scene=st->skin.hWallpaper?SceneFor(st->active_theme,st->wallpaper[st->active_theme]):0;
    if (st->active_theme == THEME_SIMS && ResolveSkinBmpPath(st, st->active_theme, st->sims_avatar, path_buf, MAX_PATH))
        st->skin.hAvatar = LoadExternalBmpFile(st, path_buf);
    if(st->active_theme==THEME_SIMS && !st->skin.hAvatar) {
        if(ResolveSkinBmpPath(st,THEME_SIMS,_T("avatar.bmp"),path_buf,MAX_PATH)) st->skin.hAvatar=LoadExternalBmpFile(st,path_buf);
        if(st->skin.hAvatar) _tcscpy(st->sims_avatar,_T("avatar.bmp")); else CycleAvatar(st,1);
    }
    if(st->active_theme==THEME_XP) {
        if(ResolveSkinBmpPath(st,THEME_XP,_T("avatar.bmp"),path_buf,MAX_PATH)) st->skin.hAvatar=LoadExternalBmpFile(st,path_buf);
        if(!st->skin.hAvatar && ResolveSkinBmpPath(st,THEME_XP,_T("avatar_alex.bmp"),path_buf,MAX_PATH)) st->skin.hAvatar=LoadExternalBmpFile(st,path_buf);
        if(!st->skin.hAvatar) SkinLog(st,_T("OPTIONAL"),_T("avatar.bmp / avatar_alex.bmp"),"using Start icon in XP header");
    }
    st->selection_bitmap=LoadThemeAsset(st,_T("desktop_selection.bmp"));
    st->menu_selection_bitmap=LoadThemeAsset(st,_T("menu_selection.bmp"));
    st->tray_strip=LoadThemeAsset(st,_T("tray_strip.bmp"));
    st->widget_panel=LoadThemeAsset(st,_T("widget_panel.bmp"));
    st->tray_panel=LoadThemeAsset(st,_T("tray_panel.bmp"));
    st->task_button=LoadThemeAsset(st,_T("task_button.bmp"));
    st->skin.hTaskbar = LoadThemeAsset(st,_T("taskbar.bmp"));
    st->skin.hStartBtn = LoadThemeAsset(st,_T("start_btn.bmp"));
    st->skin.hStartBtnActive = LoadThemeAsset(st,_T("start_btn_active.bmp"));
    st->skin.hMenuPanel = LoadThemeAsset(st,_T("menu_panel.bmp"));
    if(st->active_theme==THEME_XP)st->skin.hSubPanel=LoadThemeAsset(st,_T("submenu_panel.bmp"));
    st->skin.hWinTitlebar = LoadThemeAsset(st,_T("win_titlebar.bmp"));
    st->skin.hWinFrame = LoadThemeAsset(st,_T("win_frame.bmp"));
    st->skin.hBtnClose = LoadThemeAsset(st,_T("btn_close.bmp"));
    st->skin.hBtnMin = LoadThemeAsset(st,_T("btn_min.bmp"));
    st->skin.hBtnMax = LoadThemeAsset(st,_T("btn_max.bmp"));
    st->skin.hBtnNormal = LoadThemeAsset(st,_T("btn_normal.bmp"));
    st->skin.hBtnPressed = LoadThemeAsset(st,_T("btn_pressed.bmp"));

    count = st->catalogs[st->active_theme].count;
    if (count > MAX_ITEMS) count = MAX_ITEMS;
    for (i = 0; i < count; ++i) {
        if (ResolveAppIconBmpPath(st, st->active_theme, st->catalogs[st->active_theme].items[i].icon_name, path_buf, MAX_PATH)) {
            st->skin.hItemIcons[i] = LoadExternalBmpFile(st, path_buf);
        } else {
            SkinLog(st,_T("MISSING ICON"),st->catalogs[st->active_theme].items[i].icon_name,"no themed or legacy icon");
        }
    }

    st->skin.loaded_theme = st->active_theme;
    EndSkinLog(st);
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
    MoveToEx(hdc, x + w - 1, y + 1, NULL);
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

static int DrawBitmapSkin(HDC hdc, LauncherState *st, HBITMAP hBmp,
                           int x, int y, int w, int h, int use_colorkey) {
    BITMAP bm;
    HDC memDC;
    HBITMAP oldBmp;
    BOOL used_trans = FALSE, ok = FALSE;

    if (!hBmp || w <= 0 || h <= 0) return 0;
    {int a=C710DrawAlpha(st,hdc,hBmp,x,y,w,h,use_colorkey);if(a==-2)use_colorkey=0;if(a>=0){if(!a)SkinDrawFailure(st);return a;}}
    if (GetObject(hBmp, sizeof(BITMAP), &bm) == 0 || bm.bmWidth<=0 || bm.bmHeight<=0) {SkinDrawFailure(st);return 0;}

    memDC = CreateCompatibleDC(hdc);
    if (!memDC) {SkinDrawFailure(st);return 0;}
    oldBmp = (HBITMAP)SelectObject(memDC, hBmp);
    if(!oldBmp || oldBmp==(HBITMAP)(LONG_PTR)-1) {DeleteDC(memDC);SkinDrawFailure(st);return 0;}

    if (use_colorkey) {
        if (st) InitDynamicApis(st);
        if (!used_trans && st && st->api.pfnTransparentImage) {
            used_trans = st->api.pfnTransparentImage(
                hdc, x, y, w, h,
                memDC, 0, 0, bm.bmWidth, bm.bmHeight,
                TRANSPARENT_KEY
            );
        }
        if (!used_trans) {
            int dx,dy,left=0,top=0,right=w,bottom=h;
            RECT clip;
            int region=GetClipBox(hdc,&clip);
            ok=TRUE;
            if(region==NULLREGION) {right=0;bottom=0;}
            else if(region!=ERROR) {
                if(clip.left>x) left=clip.left-x;
                if(clip.top>y) top=clip.top-y;
                if(clip.right<x+w) right=clip.right-x;
                if(clip.bottom<y+h) bottom=clip.bottom-y;
            }
            for(dy=top;dy<bottom;++dy) for(dx=left;dx<right;++dx) {
                COLORREF c=GetPixel(memDC,dx*bm.bmWidth/w,dy*bm.bmHeight/h);
                if(c==CLR_INVALID) {ok=FALSE;continue;}
                if(!(GetRValue(c)>=248 && GetGValue(c)<4 && GetBValue(c)>=248)) {
                    /* A complex clipping region can discard individual pixels. */
                    if(SetPixel(hdc,x+dx,y+dy,c)==CLR_INVALID && region==SIMPLEREGION) ok=FALSE;
                }
            }
        } else ok=TRUE;
    } else {
        if (bm.bmWidth == w && bm.bmHeight == h) {
            ok=BitBlt(hdc, x, y, w, h, memDC, 0, 0, SRCCOPY);
        } else {
            ok=StretchBlt(hdc, x, y, w, h, memDC, 0, 0, bm.bmWidth, bm.bmHeight, SRCCOPY);
        }
    }

    SelectObject(memDC, oldBmp);
    DeleteDC(memDC);
    if(!ok) SkinDrawFailure(st);
    return ok!=FALSE;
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
    if (slot_idx >= 0 && slot_idx < MAX_ITEMS && st->skin.hItemIcons[slot_idx] && DrawBitmapSkin(hdc, st, st->skin.hItemIcons[slot_idx], x, y, sz, sz, 1)) {
        /* artwork drawn */
    } else {
        DrawFallbackIcon(hdc, x, y, sz, fallback_col, slot_idx);
    }
}

static int C710_MulDiv(int a, int b, int c) {
    if (c == 0) return -1;
    return (int)(((long long)a * (long long)b + (c >= 0 ? c / 2 : -c / 2)) / c);
}

static HFONT C710_CreateFontHelper(int height, int weight, LPCTSTR face) {
    LOGFONT lf;
    ZeroMemory(&lf, sizeof(lf));
    lf.lfHeight = height;
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = OUT_DEFAULT_PRECIS;
    lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
    lf.lfQuality = DEFAULT_QUALITY;
    lf.lfPitchAndFamily = DEFAULT_PITCH | FF_SWISS;
    if (face && face[0]) {
        _tcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
        lf.lfFaceName[LF_FACESIZE - 1] = 0;
    }
    return CreateFontIndirect(&lf);
}

static void EnsureUiFonts(LauncherState *st, HDC hdc) {
    int log_h;
    if (!st) return;
    (void)hdc;
    /* Fixed device pixels even in the Windows preview at high DPI. */
    log_h = C710_MulDiv(st->font_pt,4*st->taskbar_height,81);
    if(log_h<9)log_h=9;
    if(log_h>12)log_h=12;
    log_h=-log_h;

    if (st->hUiFont && st->hUiFontBold && st->xp_font_bar==st->taskbar_height &&
        st->cached_font_h == log_h &&
        _tcscmp(st->cached_font_face, st->font_face) == 0) {
        return;
    }

    FreeCachedFonts(st);

    st->hUiFont = C710_CreateFontHelper(log_h, FW_NORMAL, st->font_face);
    st->hUiFontBold = C710_CreateFontHelper(log_h, FW_BOLD, st->font_face);
    st->xp_font_bar=st->taskbar_height;
    st->hXpFont=C710_CreateFontHelper(-(st->xp_font_bar/3+1),FW_NORMAL,st->font_face);
    if (!st->hUiFont) st->hUiFont = (HFONT)GetStockObject(SYSTEM_FONT);
    if (!st->hUiFontBold) st->hUiFontBold = st->hUiFont;
    st->cached_font_h = log_h;
    _tcsncpy(st->cached_font_face, st->font_face, FONT_NAME_LEN - 1);
    st->cached_font_face[FONT_NAME_LEN - 1] = 0;
}

static void C710SetPreset(LauncherState *st, int h) {
    h=ClampTaskbarHeight(h);
    st->taskbar_height=st->icon_size=h;
    st->ui_scale_pct=C710ScalePct(h);
}


static void GetDesktopIconRect(const LauncherState *st,int index,RECT *cell,RECT *icon){
    int r[4],size=ClampTaskbarHeight(st->taskbar_height);
    int top=st->active_theme==THEME_WIN8?size:0;
    int x,y;
    C710DeskRect(index,st->desk_pos[index],top,top+SCREEN_H-size,r);
    SetRect(cell,r[0],r[1],r[2],r[3]);
    x=r[0]+(C710_CELL_W-size)/2;
    y=r[1]+(C710_CELL_H-size-15)/2; /* 3 px gap and 12 px caption */
    SetRect(icon,x,y,x+size,y+size);
}

static void AddDefaultSubItems(LauncherEntry *entry, int slot_idx) {
    SubMenuEntry *sub; if (!entry || entry->has_custom_subs) return;
    ZeroMemory(entry->subitems,sizeof(entry->subitems)); entry->sub_count=0;
    switch(slot_idx) {
    case 0:
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Switch Theme")); sub->action_id=1; _tcscpy(sub->target_path,_T(""));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Display & Backlight")); sub->action_id=2; _tcscpy(sub->target_path,_T(""));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("App Drawer")); sub->action_id=3; _tcscpy(sub->target_path,_T(""));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Storage Browser")); sub->action_id=4; _tcscpy(sub->target_path,_T(""));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("System & Power")); sub->action_id=5; _tcscpy(sub->target_path,_T(""));
        break;
    case 1:
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("CorePlayer (Skinnable)")); sub->action_id=0; _tcscpy(sub->target_path,_T("Programs\\CorePlayer\\player.exe"));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("YouTube PC Stream")); sub->action_id=6; _tcscpy(sub->target_path,_T(""));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("WinamPAQ Audio")); sub->action_id=0; _tcscpy(sub->target_path,_T("Programs\\WinamPAQ\\AppMain.exe"));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Volume")); sub->action_id=10; _tcscpy(sub->target_path,_T(""));
        break;
    case 2:
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Solitaire")); sub->action_id=0; _tcscpy(sub->target_path,_T("Games\\Solitaire\\Solitaire2.exe"));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Browse Games Folder")); sub->action_id=7; _tcscpy(sub->target_path,_T(""));
        break;
    case 3:
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Total Commander")); sub->action_id=0; _tcscpy(sub->target_path,_T("Programs\\TotalCommander\\cecmd.exe"));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Notepad")); sub->action_id=0; _tcscpy(sub->target_path,_T("Programs\\Notepad\\notepad.exe"));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Task Manager")); sub->action_id=0; _tcscpy(sub->target_path,_T("Utilities\\ITaskMgr.exe"));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Registry Editor")); sub->action_id=0; _tcscpy(sub->target_path,_T("Utilities\\Regedit.exe"));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("System Info")); sub->action_id=8; _tcscpy(sub->target_path,_T(""));
        break;
    case 4:
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Storage Browser")); sub->action_id=4; _tcscpy(sub->target_path,_T(""));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Total Commander")); sub->action_id=0; _tcscpy(sub->target_path,_T("Programs\\TotalCommander\\cecmd.exe"));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("WinCE Explorer")); sub->action_id=0; _tcscpy(sub->target_path,_T("\\Windows\\explorer.exe"));
        break;
    case 5:
        break;
    case 6:
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Sync Clock via GPS")); sub->action_id=0; _tcscpy(sub->target_path,_T("Utilities\\GPSTimeSync.exe"));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Switch GPS to NMEA")); sub->action_id=0; _tcscpy(sub->target_path,_T("Utilities\\GPSSwitchToNMEA.exe"));
        break;
    case 7:
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Display & Backlight")); sub->action_id=2; _tcscpy(sub->target_path,_T(""));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Switch Theme")); sub->action_id=1; _tcscpy(sub->target_path,_T(""));
        sub=&entry->subitems[entry->sub_count++]; _tcscpy(sub->label,_T("Bind Home Button")); sub->action_id=9; _tcscpy(sub->target_path,_T(""));
        break;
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
        SetEntryDefaults(&out_cat->items[0], _T("Start"), _T("Shell"), NULL, _T("xp"), RGB(36, 98, 214));
        SetEntryDefaults(&out_cat->items[1], _T("CorePlayer"), _T("Media"), _T("Programs\\CorePlayer\\player.exe"), _T("music"), RGB(42, 168, 82));
        SetEntryDefaults(&out_cat->items[2], _T("Games"), _T("Games"), _T("Games\\Solitaire\\Solitaire2.exe"), _T("games"), RGB(142, 68, 212));
        SetEntryDefaults(&out_cat->items[3], _T("Tools"), _T("Utilities"), _T("Programs\\TotalCommander\\cecmd.exe"), _T("tools"), RGB(218, 138, 24));
        SetEntryDefaults(&out_cat->items[4], _T("Files"), _T("Storage"), NULL, _T("files"), RGB(58, 156, 238));
        SetEntryDefaults(&out_cat->items[5], _T("PocketArtist"), _T("Image editor"), _T("Programs\\PocketArtist\\PocketArtist.exe"), _T("photos"), RGB(32, 148, 196));
        SetEntryDefaults(&out_cat->items[6], _T("GPS & Time"), _T("GPS"), _T("Utilities\\GPSTimeSync.exe"), _T("gps"), RGB(184, 72, 138));
        SetEntryDefaults(&out_cat->items[7], _T("Settings"), _T("Display"), NULL, _T("settings"), RGB(92, 154, 56));
    } else if (theme == THEME_WIN7) {
        SetEntryDefaults(&out_cat->items[0], _T("Start"), _T("Shell"), NULL, _T("win7"), RGB(28, 156, 232));
        SetEntryDefaults(&out_cat->items[1], _T("CorePlayer"), _T("Media"), _T("Programs\\CorePlayer\\player.exe"), _T("gps"), RGB(24, 184, 152));
        SetEntryDefaults(&out_cat->items[2], _T("Games"), _T("Games"), _T("Games\\Solitaire\\Solitaire2.exe"), _T("games"), RGB(132, 92, 242));
        SetEntryDefaults(&out_cat->items[3], _T("Tools"), _T("Utilities"), _T("Programs\\TotalCommander\\cecmd.exe"), _T("tools"), RGB(236, 156, 36));
        SetEntryDefaults(&out_cat->items[4], _T("Files"), _T("Storage"), NULL, _T("files"), RGB(58, 156, 238));
        SetEntryDefaults(&out_cat->items[5], _T("PocketArtist"), _T("Image editor"), _T("Programs\\PocketArtist\\PocketArtist.exe"), _T("tools"), RGB(44, 168, 212));
        SetEntryDefaults(&out_cat->items[6], _T("GPS & Time"), _T("GPS"), _T("Utilities\\GPSTimeSync.exe"), _T("games"), RGB(196, 88, 162));
        SetEntryDefaults(&out_cat->items[7], _T("Settings"), _T("Display"), NULL, _T("files"), RGB(72, 178, 128));
    } else if (theme == THEME_WIN8) {
        SetEntryDefaults(&out_cat->items[0], _T("Start"), _T("Shell"), NULL, _T("win8"), RGB(0, 164, 228));
        SetEntryDefaults(&out_cat->items[1], _T("CorePlayer"), _T("Media"), _T("Programs\\CorePlayer\\player.exe"), _T("gps"), RGB(0, 175, 115));
        SetEntryDefaults(&out_cat->items[2], _T("Games"), _T("Games"), _T("Games\\Solitaire\\Solitaire2.exe"), _T("games"), RGB(125, 60, 215));
        SetEntryDefaults(&out_cat->items[3], _T("Tools"), _T("Utilities"), _T("Programs\\TotalCommander\\cecmd.exe"), _T("tools"), RGB(215, 95, 25));
        SetEntryDefaults(&out_cat->items[4], _T("Files"), _T("Storage"), NULL, _T("files"), RGB(40, 130, 225));
        SetEntryDefaults(&out_cat->items[5], _T("PocketArtist"), _T("Image editor"), _T("Programs\\PocketArtist\\PocketArtist.exe"), _T("tools"), RGB(18, 145, 185));
        SetEntryDefaults(&out_cat->items[6], _T("GPS & Time"), _T("GPS"), _T("Utilities\\GPSTimeSync.exe"), _T("games"), RGB(165, 55, 145));
        SetEntryDefaults(&out_cat->items[7], _T("Settings"), _T("Display"), NULL, _T("files"), RGB(64, 158, 92));
    } else {
        SetEntryDefaults(&out_cat->items[0], _T("Start"), _T("Shell"), NULL, _T("win11"), RGB(76, 162, 255));
        SetEntryDefaults(&out_cat->items[1], _T("CorePlayer"), _T("Media"), _T("Programs\\CorePlayer\\player.exe"), _T("gps"), RGB(52, 204, 146));
        SetEntryDefaults(&out_cat->items[2], _T("Games"), _T("Games"), _T("Games\\Solitaire\\Solitaire2.exe"), _T("games"), RGB(168, 108, 255));
        SetEntryDefaults(&out_cat->items[3], _T("Tools"), _T("Utilities"), _T("Programs\\TotalCommander\\cecmd.exe"), _T("tools"), RGB(248, 174, 52));
        SetEntryDefaults(&out_cat->items[4], _T("Files"), _T("Storage"), NULL, _T("files"), RGB(88, 178, 255));
        SetEntryDefaults(&out_cat->items[5], _T("PocketArtist"), _T("Image editor"), _T("Programs\\PocketArtist\\PocketArtist.exe"), _T("tools"), RGB(74, 192, 232));
        SetEntryDefaults(&out_cat->items[6], _T("GPS & Time"), _T("GPS"), _T("Utilities\\GPSTimeSync.exe"), _T("games"), RGB(218, 118, 188));
        SetEntryDefaults(&out_cat->items[7], _T("Settings"), _T("Display"), NULL, _T("files"), RGB(104, 206, 144));
    }

    if (theme == THEME_SIMS) {
        SetEntryDefaults(&out_cat->items[0], _T("Start"), _T("Shell"), NULL, _T("sims"), RGB(40,190,85));
    }
    if (theme == THEME_ONEUI9) {
        SetEntryDefaults(&out_cat->items[0], _T("Start"), _T("Shell"), NULL, _T("oneui9"), RGB(76,162,255));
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
        if (strcmp(sub_field,"action")==0) { int a=atoi(val); if(a>=0&&a<=10) sub->action_id=a; if(sub_idx+1>entry->sub_count) entry->sub_count=sub_idx+1; }
        else if (strcmp(sub_field, "label") == 0) {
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

#include "C710_Theme.h"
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
        if(last_slash==exe_path) last_slash[1]=0;
        else *last_slash = 0;
        _tcsncpy(st->base_dir, exe_path, MAX_PATH - 1);
        st->base_dir[MAX_PATH - 1] = 0;
    }
}

static int ResolveIniPath(const LauncherState *st, TCHAR *out_path, size_t max_chars) {
    TCHAR local[MAX_PATH],bak[MAX_PATH];
    if(PersistentPath(st,_T("launcher.ini"),local,MAX_PATH) && _tcslen(local)+4<MAX_PATH && !FileExistsT(local)) {
        _tcscpy(bak,local);_tcscat(bak,_T(".bak"));if(FileExistsT(bak)) MoveFile(bak,local);
    }
    if(ResolveToolPath(st,_T("launcher.ini"),out_path,max_chars)) return 1;
    if(!PersistentPath(st,_T("launcher.ini"),out_path,max_chars))out_path[0]=0;
    return 0;
}

static void WriteVisualSettings(FILE *f,LauncherState *st) {
    int i; char name[MAX_PATH*2];
    fprintf(f,"home_key = 0x%02X\r\nhome_event = %d\r\nhome_button = %d\r\nautostart_hotkey = %d\r\n",st->home_key,st->home_event,st->home_button,st->autostart_hotkey);
    fprintf(f,"sims_moodlet = %d\r\nsound_enabled = %d\r\n",st->sims_moodlet,st->sound_enabled);
#ifdef UNICODE
    if(WideCharToMultiByte(CP_ACP,0,st->sims_avatar,-1,name,sizeof(name),NULL,NULL)) fprintf(f,"sims_avatar = %s\r\n",name);
#else
    fprintf(f,"sims_avatar = %s\r\n",st->sims_avatar);
#endif
#ifdef UNICODE
    if(WideCharToMultiByte(CP_ACP,0,st->custom_theme,-1,name,sizeof(name),NULL,NULL))fprintf(f,"custom_theme = %s\r\n",name);
#else
    fprintf(f,"custom_theme = %s\r\n",st->custom_theme);
#endif
    fprintf(f,"preset_override = %d\r\n",st->preset_override);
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
static int CommitFile(const TCHAR *tmp,const TCHAR *dest) {
    TCHAR bak[MAX_PATH]; if(_tcslen(dest)+4>=MAX_PATH) return 0;
    _tcscpy(bak,dest); _tcscat(bak,_T(".bak"));
    if(FileExistsT(dest)) { DeleteFile(bak); if(!MoveFile(dest,bak)) return 0; }
    if(!MoveFile(tmp,dest)) { if(FileExistsT(bak)) MoveFile(bak,dest); return 0; }
    DeleteFile(bak); return 1;
}
static int SaveSettingsToIni(LauncherState *st) {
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

    if(!PersistentPath(st,_T("launcher.ini"),ini_tpath,MAX_PATH) || _tcslen(ini_tpath)+4>=MAX_PATH) return 0;
    _sntprintf(tmp_tpath, MAX_PATH - 1, _T("%s.tmp"), ini_tpath);
    tmp_tpath[MAX_PATH - 1] = 0;

#ifdef UNICODE
    if(!WideCharToMultiByte(CP_ACP, 0, ini_tpath, -1, ini_path_a, sizeof(ini_path_a), NULL, NULL) ||
       !WideCharToMultiByte(CP_ACP, 0, tmp_tpath, -1, tmp_path_a, sizeof(tmp_path_a), NULL, NULL) ||
       !WideCharToMultiByte(CP_ACP, 0, st->font_face, -1, font_a, sizeof(font_a), NULL, NULL)) return 0;
#else
    strncpy(ini_path_a, ini_tpath, sizeof(ini_path_a) - 1); ini_path_a[sizeof(ini_path_a) - 1] = '\0';
    strncpy(tmp_path_a, tmp_tpath, sizeof(tmp_path_a) - 1); tmp_path_a[sizeof(tmp_path_a) - 1] = '\0';
    strncpy(font_a, st->font_face, sizeof(font_a) - 1); font_a[sizeof(font_a) - 1] = '\0';
#endif

    fp_in = fopen(ini_path_a, "rb");
    if(!fp_in) {TCHAR source[MAX_PATH];char a[MAX_PATH*2];if(ResolveIniPath(st,source,MAX_PATH)) {
#ifdef UNICODE
        if(WideCharToMultiByte(CP_ACP,0,source,-1,a,sizeof(a),NULL,NULL)) fp_in=fopen(a,"rb");
#else
        fp_in=fopen(source,"rb"); (void)a;
#endif
    }}
    fp_out = fopen(tmp_path_a, "wb");
    if (!fp_out) {
        if (fp_in) fclose(fp_in);
        return 0;
    }

    if (!fp_in) {
        fprintf(fp_out, "[settings]\r\ntheme = %s\r\nui_scale = %d\r\ntaskbar_height = %d\r\nicon_size = %d\r\nfont_name = %s\r\nfont_size = %d\r\n",
                theme_tag, st->ui_scale_pct, st->taskbar_height, st->icon_size, font_a, st->font_pt);
        WriteVisualSettings(fp_out,st);
        {int bad=ferror(fp_out); if(fclose(fp_out)) bad=1; if(!bad && CommitFile(tmp_tpath,ini_tpath)) {st->ini_loaded=1;return 1;} DeleteFile(tmp_tpath);return 0;}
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
                { int i; for(i=0;i<THEME_COUNT;i++) if(!strcmp(k,wall_keys[i])) break; if(i<THEME_COUNT || !strcmp(k,"preset_override") || !strcmp(k,"custom_theme") || !strcmp(k,"quality_level") || !strcmp(k,"sims_moodlet") || !strcmp(k,"sims_avatar") || !strcmp(k,"sound_enabled") || !strcmp(k,"home_key") || !strcmp(k,"home_event") || !strcmp(k,"home_button") || !strcmp(k,"autostart_hotkey")) continue; }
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

    {int bad=ferror(fp_in)||ferror(fp_out); fclose(fp_in); if(fclose(fp_out)) bad=1; if(bad || !CommitFile(tmp_tpath,ini_tpath)) {DeleteFile(tmp_tpath);return 0;} return 1;}
}

static void LoadLauncherIniIfPresent(LauncherState *st) {
    TCHAR ini_tpath[MAX_PATH];
    char ini_path_a[MAX_PATH * 2];
    FILE *fp;
    char line[512];
    int section_mode = -1;
    int found_any = 0;
    int t;

    st->home_key=0x5B; st->home_event=1; st->home_button=1; st->autostart_hotkey=0;
    st->quality_level=1; st->sound_enabled=1; st->sims_moodlet=0; _tcscpy(st->sims_avatar,_T("avatar_alex.bmp"));
    for(t=0;t<THEME_COUNT;t++) _tcscpy(st->wallpaper[t],_T("wallpaper.bmp"));
    st->active_theme = THEME_XP;
    st->ui_scale_pct = 100;
    st->taskbar_height = DEFAULT_TASKBAR_H;
    st->icon_size = DEFAULT_TASKBAR_H;
    st->font_pt = 8;
    _tcsncpy(st->font_face, _T("Tahoma"), FONT_NAME_LEN - 1);
    st->font_face[FONT_NAME_LEN - 1] = 0;

    for (t = 0; t < THEME_COUNT; ++t) {
        PopulateDefaultCatalog((ThemeId)t, &st->catalogs[t]);
    }
    st->ini_loaded = 0;

    ResolveIniPath(st, ini_tpath, MAX_PATH);
#ifdef UNICODE
    if(!WideCharToMultiByte(CP_ACP, 0, ini_tpath, -1, ini_path_a, sizeof(ini_path_a), NULL, NULL)) return;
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
                    else if(!strcmp(kl,"home_key")) { long k=strtol(v,NULL,0); if(k>=8&&k<255) st->home_key=(int)k; }
                    else if(!strcmp(kl,"home_event")) st->home_event=atoi(v)!=0;
                    else if(!strcmp(kl,"home_button")) st->home_button=atoi(v)!=0;
                    else if(!strcmp(kl,"autostart_hotkey")) st->autostart_hotkey=atoi(v)!=0;
                    else if(!strcmp(kl,"sound_enabled")) st->sound_enabled=atoi(v)!=0;
                    else if(!strcmp(kl,"sims_avatar")) { TCHAR n[MAX_PATH]; CopyAsciiToTChar(n,MAX_PATH,v); if(ValidAvatar(n)) _tcscpy(st->sims_avatar,n); }
                    else if(!strcmp(kl,"quality_level")) { int q=atoi(v); if(q>=0&&q<=2) st->quality_level=q; }
                    else if(!strcmp(kl,"custom_theme")){TCHAR n[48];CopyAsciiToTChar(n,48,v);if(C710ValidThemeId(n))_tcscpy(st->custom_theme,n);}
                    else if (strcmp(kl, "theme") == 0) {
                        ThemeId th;
                        if (ParseThemeNameAscii(v, &th)) st->active_theme = th;
                    } else if (!strcmp(kl,"preset_override")) {
                        st->preset_override = atoi(v)!=0;
                    } else if (!strcmp(kl,"taskbar_height")) {
                        C710SetPreset(st,atoi(v));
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

static void SyncHomeTimer(LauncherState *st, HWND hwnd);
static void FreeBrowser(LauncherState *st) {
    if(st->browser_entries) HeapFree(GetProcessHeap(),0,st->browser_entries);
    st->browser_entries=NULL; st->browser_count=0;
}
static int BrowserCompare(const void *a,const void *b) {
    const BrowserEntry *x=(const BrowserEntry*)a,*y=(const BrowserEntry*)b;
    if(x->directory!=y->directory) return y->directory-x->directory;
    return _tcsicmp(x->name,y->name);
}
/* Query only while navigating, never during repaint or normal tray polling. */
static const TCHAR c710Inbox[]=_T("\\My Flash Disk\\Bluetooth_Inbox");
static void C710Space(LauncherState *st,const TCHAR *dir) {
    st->free_text[0]=0;
#ifdef _WIN32_WCE
    typedef BOOL (WINAPI *Space)(LPCWSTR,PULARGE_INTEGER,PULARGE_INTEGER,PULARGE_INTEGER);
    HMODULE core=GetModuleHandleW(L"coredll.dll");
    Space query=core?(Space)GetProcAddress(core,L"GetDiskFreeSpaceExW"):NULL;
    ULARGE_INTEGER available,total,freeBytes;
    WCHAR folder[MAX_PATH];size_t n=wcslen(dir);
    if(!query||!n||n+2>MAX_PATH)return;
    wcscpy(folder,dir);
    if(folder[n-1]!=L'\\')wcscat(folder,L"\\");
    if(query(folder,&available,&total,&freeBytes)){
        _sntprintf(st->free_text,31,_T("%lu MiB free"),(unsigned long)(available.QuadPart>>20));
        st->free_text[31]=0;
    }
#else
    (void)dir;
#endif
}
static void ScanBrowser(LauncherState *st,const TCHAR *dir) {
    WIN32_FIND_DATA fd; HANDLE h; TCHAR pattern[MAX_PATH], local[MAX_PATH];
    if(!dir || !dir[0] || _tcslen(dir)>=MAX_PATH) return;
    _tcscpy(local,dir); FreeBrowser(st); st->modal_scroll=0; st->browser_truncated=0;
    _tcscpy(st->browser_dir,local);C710Space(st,local);
    if(!JoinPath(local,_T("*"),pattern,MAX_PATH)) return;
    h=FindFirstFile(pattern,&fd); if(h==INVALID_HANDLE_VALUE) return;
    st->browser_entries=(BrowserEntry*)HeapAlloc(GetProcessHeap(),0,BROWSER_LIMIT*sizeof(BrowserEntry));
    if(!st->browser_entries) {FindClose(h);return;}
    do {
        BrowserEntry *e;
        if(!_tcscmp(fd.cFileName,_T(".")) || !_tcscmp(fd.cFileName,_T(".."))) continue;
        if(st->browser_count==BROWSER_LIMIT) {st->browser_truncated=1;break;}
        e=&st->browser_entries[st->browser_count++]; _tcscpy(e->name,fd.cFileName);
        e->directory=(fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0;
    } while(FindNextFile(h,&fd)); FindClose(h);
    qsort(st->browser_entries,st->browser_count,sizeof(BrowserEntry),BrowserCompare);
}
static void BrowserParent(LauncherState *st) {
    TCHAR path[MAX_PATH],*p; _tcscpy(path,st->browser_dir);
    p=_tcsrchr(path,_T('\\')); if(p && p!=path) {if(p==path+2 && path[1]==_T(':')) p[1]=0; else *p=0;} else if(p==path) path[1]=0; else return;
    ScanBrowser(st,path);
}
static int BrowserRows(int top,int bottom) {int n=(bottom-top-66)/20;return n>0?n:1;}
static void BrowseGames(LauncherState *st) {
    int i;TCHAR path[MAX_PATH];DWORD a;
    for(i=0;i<ROOT_COUNT;i++) if(JoinPath(RootAt(st,i),_T("Games"),path,MAX_PATH)) { a=GetFileAttributes(path); if(a!=0xFFFFFFFF && (a&FILE_ATTRIBUTE_DIRECTORY)) {ScanBrowser(st,path);return;} }
}
static void OpenThemedModal(LauncherState *st, HWND hwnd, ModalType m) {
    if(m!=MODAL_FILE_BROWSER) FreeBrowser(st);
    st->menu_open=st->submenu_open=st->tray_open=0;
    st->active_modal = m;
    st->modal_scroll = 0;
    st->dragging_win = 0;
    st->win_maximized = 0;
    st->win_minimized = 0;

    if(m==MODAL_FILE_BROWSER) ScanBrowser(st,st->base_dir[0]?st->base_dir:_T("\\Storage Card"));
    if (m == MODAL_THEME_PICKER) {
        SetRect(&st->win_rect, 44, 18, SCREEN_W - 44, SCREEN_H - st->taskbar_height - 10);
        C710DiscoverThemes(st);st->selected_index=C710CurrentThemeIndex(st);st->modal_scroll=(st->selected_index/6)*6;
    } else if (m == MODAL_DISPLAY_SETTINGS) {
        SetRect(&st->win_rect, 8, 2, SCREEN_W - 8, SCREEN_H - st->taskbar_height - 2);
    } else if (m == MODAL_FILE_BROWSER) {
        SetRect(&st->win_rect, 5, 2, SCREEN_W - 5, SCREEN_H - st->taskbar_height - 2);
    } else if (m == MODAL_SYS_STATUS) {
        SetRect(&st->win_rect, 28, 16, SCREEN_W - 28, SCREEN_H - st->taskbar_height - 8);
    } else {
        SetRect(&st->win_rect, 26, 14, SCREEN_W - 26, SCREEN_H - st->taskbar_height - 8);
    }
    if(st->active_theme==THEME_WIN8) {st->win_rect.top=st->taskbar_height+2;st->win_rect.bottom=SCREEN_H-2;}
    st->win_restore_rect = st->win_rect;
    SyncHomeTimer(st,hwnd);
    InvalidateRect(hwnd, NULL, FALSE);
}

static int ProtectedExe(const TCHAR *path) {
    static const TCHAR *names[]={_T("explorer.exe"),_T("ST.exe"),_T("gwes.exe"),_T("device.exe"),_T("filesys.exe"),_T("nk.exe"),_T("services.exe"),_T("rapisrv.exe"),_T("repllog.exe"),_T("BlueSoleil.exe"),_T("MioAlert.exe"),_T("C710_Windows_Launcher.exe"),_T("TaskbarShow.exe"),_T("HotKey1.2.exe"),_T("Off.exe"),_T("Restart.exe")};
    const TCHAR *n=path,*p;unsigned i;
    for(p=path;*p;p++) if(*p==_T('\\')||*p==_T('/')) n=p+1;
    for(i=0;i<sizeof(names)/sizeof(names[0]);i++) if(!_tcsicmp(n,names[i])) return 1;
    return 0;
}
#include "C710_Tasks.h"
static void C710AudioOpen(LauncherState *st,HWND hwnd);
static void ToggleMute(LauncherState *st,HWND hwnd);
static int C710AudioProbe(LauncherState *st);
enum { HH_NONE, HH_LIGHT, HH_USB, HH_LOCK };
static void HhOpen(LauncherState *st,HWND wnd,int page);
static void FinishChild(LauncherState *st,HWND hwnd) {
    {int i=C710TaskIndex(st,st->child_process);if(i>=0)C710RemoveTask(st,i);else if(st->child_process)CloseHandle(st->child_process);}
    st->child_process=NULL;st->child_terminating=0;st->suspended_for_child=0;
    st->menu_open=st->submenu_open=0;
    SyncHomeTimer(st,hwnd);ShowWindow(hwnd,SW_SHOW);SetForegroundWindow(hwnd);InvalidateRect(hwnd,NULL,FALSE);
}
static int SpawnProgram(LauncherState *st,HWND hwnd,const TCHAR *exe,const TCHAR *arg,int detached,int quiet) {
    PROCESS_INFORMATION pi; TCHAR path[MAX_PATH],cmd[MAX_PATH*2+8]; BOOL ok;
#ifndef _WIN32_WCE
    STARTUPINFO si;
#endif
    if(st->child_process) return 0;
    /* Legacy launch shortcuts must not suspend the shell for system controls. */
    if(exe && !arg) {
        const TCHAR *name=C710BaseName(exe),*sep=_tcsrchr(name,_T('/'));
        if(sep)name=sep+1;
        if(!_tcsicmp(name,_T("VolumeCtrl.exe"))||!_tcsicmp(name,_T("soundwidget.exe"))){C710AudioOpen(st,hwnd);return 1;}
        if(!_tcsicmp(name,_T("BackLight.exe"))){HhOpen(st,hwnd,HH_LIGHT);return 0;}
    }
    if(!ResolveToolPath(st,exe,path,MAX_PATH)) { if(!quiet) MessageBox(hwnd,exe,_T("Executable not found"),MB_OK|MB_ICONEXCLAMATION); return 0; }
    if(ProtectedExe(path)) detached=1;
#ifdef _WIN32_WCE
    if(!_tcsnicmp(path,_T("\\Windows\\"),9)) detached=1;
#endif
    {TCHAR self[MAX_PATH];const TCHAR *n=_tcsrchr(path,_T('\\')); DWORD len=GetModuleFileName(NULL,self,MAX_PATH);
      if(!_tcsicmp(n?n+1:path,_T("C710_Windows_Launcher.exe")) || (len && len<MAX_PATH && !_tcsicmp(self,path))) {
          if(!quiet) MessageBox(hwnd,_T("The launcher is already running."),_T("Protected process"),MB_OK);return 0;
      }}
    cmd[0]=0;
#ifdef _WIN32_WCE
    if(arg) {_sntprintf(cmd,sizeof(cmd)/sizeof(cmd[0])-1,_T("\"%s\""),arg);cmd[sizeof(cmd)/sizeof(cmd[0])-1]=0;}
#else
    _sntprintf(cmd,sizeof(cmd)/sizeof(cmd[0])-1,_T("\"%s\" %s%s%s"),path,arg?_T("\""):_T(""),arg?arg:_T(""),arg?_T("\""):_T(""));cmd[sizeof(cmd)/sizeof(cmd[0])-1]=0;
    ZeroMemory(&si,sizeof(si));si.cb=sizeof(si);
#endif
    if(!detached){int i;C710ReapTasks(st);for(i=0;i<st->task_count;i++)if(!_tcsicmp(st->tasks[i].path,path)&&!arg)return C710RestoreTask(st,hwnd,i);
        if(st->task_count>=6){if(!quiet)MessageBox(hwnd,_T("Six programs are already running. Close one before opening another."),_T("Taskbar full"),MB_OK);return 0;}}
    StopThemeSound(st); FreeThemeBitmaps(st); ZeroMemory(&pi,sizeof(pi));
#ifdef _WIN32_WCE
    ok=CreateProcessW(path,arg?cmd:NULL,NULL,NULL,FALSE,0,NULL,NULL,NULL,&pi);
#else
    ok=CreateProcess(path,cmd,NULL,NULL,FALSE,0,NULL,NULL,&si,&pi);
#endif
    if(!ok) { if(!quiet) { TCHAR msg[MAX_PATH+48]; _sntprintf(msg,MAX_PATH+47,_T("Error %lu: %s"),GetLastError(),path);msg[MAX_PATH+47]=0;MessageBox(hwnd,msg,_T("Launch failed"),MB_OK|MB_ICONEXCLAMATION);} InvalidateRect(hwnd,NULL,FALSE);return 0; }
    if(pi.hThread) CloseHandle(pi.hThread);
    FreeBrowser(st);st->active_modal=MODAL_NONE;st->menu_open=st->submenu_open=st->tray_open=0;
    if(detached) {if(pi.hProcess) CloseHandle(pi.hProcess);SyncHomeTimer(st,hwnd);InvalidateRect(hwnd,NULL,FALSE);}
    else {C710Task *task=&st->tasks[st->task_count++];ZeroMemory(task,sizeof(*task));task->process=pi.hProcess;task->pid=pi.dwProcessId;task->started=GetTickCount();_tcscpy(task->path,path);st->child_process=pi.hProcess;st->suspended_for_child=1;st->child_terminating=0;SyncHomeTimer(st,hwnd);}
    return 1;
}
static void LaunchExternalProgram(LauncherState *st, HWND hwnd, const TCHAR *exe_path) {
    if(exe_path && exe_path[0]) SpawnProgram(st,hwnd,exe_path,NULL,0,0);
}
static void LaunchFallback(LauncherState *st,HWND hwnd,const TCHAR *a,const TCHAR *b) {
    TCHAR p[MAX_PATH]; LaunchExternalProgram(st,hwnd,ResolveToolPath(st,a,p,MAX_PATH)?a:b);
}
static void LaunchStream(LauncherState *st,HWND hwnd) {
    TCHAR path[MAX_PATH];
    if(!ResolveToolPath(st,_T("Music\\YouTube_Live.m3u"),path,MAX_PATH) && !ResolveToolPath(st,_T("Music\\Mio_Peer.m3u"),path,MAX_PATH)) {MessageBox(hwnd,_T("Put a working PC stream playlist in Music."),_T("Playlist missing"),MB_OK);return;}
    SpawnProgram(st,hwnd,_T("Programs\\CorePlayer\\player.exe"),path,0,0);
}
static void LoadHomeKey(LauncherState *st) {
    TCHAR p[MAX_PATH];HANDLE h;char b[32];DWORD n=0;long k;
    if(!PersistentPath(st,_T("launcher_key.txt"),p,MAX_PATH) || !FileExistsT(p)) {
        if(!FileExistsT(_T("\\Storage Card\\launcher_key.txt"))) return;
        _tcscpy(p,_T("\\Storage Card\\launcher_key.txt"));
    }
    h=CreateFile(p,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);if(h==INVALID_HANDLE_VALUE)return;
    if(ReadFile(h,b,sizeof(b)-1,&n,NULL)) {b[n]=0;k=strtol(b,NULL,0);if(k>=8&&k<255)st->home_key=(int)k;}CloseHandle(h);
}
static int SaveHomeKey(LauncherState *st) {
    TCHAR p[MAX_PATH],tmp[MAX_PATH];HANDLE h;char b[32];DWORD n,len;int attempt;
    sprintf(b,"0x%02X\r\n",st->home_key);len=(DWORD)strlen(b);
    for(attempt=0;attempt<2;attempt++) {
        if(attempt==0) {if(!PersistentPath(st,_T("launcher_key.txt"),p,MAX_PATH)) continue;} else _tcscpy(p,_T("\\Storage Card\\launcher_key.txt"));
        if(_tcslen(p)+4>=MAX_PATH)continue;_tcscpy(tmp,p);_tcscat(tmp,_T(".tmp"));
        h=CreateFile(tmp,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);if(h==INVALID_HANDLE_VALUE)continue;
        n=0; if(!WriteFile(h,b,len,&n,NULL))n=0;CloseHandle(h);
        if(n==len && CommitFile(tmp,p))return 1;DeleteFile(tmp);
    }return 0;
}
static void SyncHomeTimer(LauncherState *st, HWND hwnd) {
    int i,need=st->child_process!=NULL || (st->active_modal==MODAL_KEY_LEARN&&!st->win_minimized);
    if(need && !st->home_polling) {
        if(st->home_event_handle) WaitForSingleObject(st->home_event_handle,0);
        for(i=8;i<255;i++)st->keyprev[i]=st->async_key && (st->async_key(i)&0x8000)?1:0;
        st->learn_ready=0;st->home_polling=SetTimer(hwnd,TIMER_HOME_ID,40,NULL)!=0;
    } else if(!need && st->home_polling) {KillTimer(hwnd,TIMER_HOME_ID);st->home_polling=0;}
}
static void LearnKey(LauncherState *st,HWND hwnd,int k) {
    if(k) {st->home_key=k;st->home_button=1;st->home_event=0;}
    else {st->home_event=1;st->home_button=0;}
    if(!SaveHomeKey(st)) MessageBox(hwnd,_T("Could not save key file. Check storage."),_T("Home button"),MB_OK);
    if(!SaveSettingsToIni(st)) MessageBox(hwnd,_T("Home mode could not be saved to launcher.ini."),_T("Home button"),MB_OK);
    st->active_modal=MODAL_SYS_STATUS;SyncHomeTimer(st,hwnd);InvalidateRect(hwnd,NULL,FALSE);
}
static void PollHome(LauncherState *st,HWND hwnd) {
    int ev=0,down,k,edge=0;
    if(st->child_process && WaitForSingleObject(st->child_process,0)==WAIT_OBJECT_0) {FinishChild(st,hwnd);return;}
    if(st->home_event_handle) ev=WaitForSingleObject(st->home_event_handle,0)==WAIT_OBJECT_0;
    if(st->active_modal==MODAL_KEY_LEARN && !st->child_process) {
        if(!st->learn_ready) {st->learn_ready=1;return;}
        if(ev) {LearnKey(st,hwnd,0);return;}
        if(st->async_key)for(k=8;k<255;k++) {down=(st->async_key(k)&0x8000)!=0;if(down&&!st->keyprev[k]&&!edge)edge=k;st->keyprev[k]=(unsigned char)down;}
        if(edge)LearnKey(st,hwnd,edge);
        return;
    }
    if(st->child_process && st->home_button && st->async_key) {k=st->home_key;down=(st->async_key(k)&0x8000)!=0;edge=down&&!st->keyprev[k];st->keyprev[k]=(unsigned char)down;}
    if(st->child_process && !st->child_terminating && (edge || (ev&&st->home_event))) {
        C710ShowDesktop(st,hwnd);
    }
}
static void PowerAction(LauncherState *st,HWND hwnd,int action) {
    static const TCHAR *const questions[]={
        _T("Put the Mio to sleep now?"),_T("Restart the Mio now?"),
        _T("Exit the launcher and return to Windows CE?")
    };
    if(action<0||action>2)return;
    InvalidateRect(hwnd,NULL,FALSE);
    if(MessageBox(hwnd,questions[action],_T("Confirm"),MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
    if(action==0) SpawnProgram(st,hwnd,_T("Utilities\\Off.exe"),NULL,1,0);
    else if(action==1)SpawnProgram(st,hwnd,_T("Utilities\\Restart.exe"),NULL,1,0);
    else {SpawnProgram(st,hwnd,_T("Utilities\\TaskbarShow.exe"),NULL,1,1);if(SpawnProgram(st,hwnd,_T("\\Windows\\explorer.exe"),NULL,1,0))DestroyWindow(hwnd);}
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
        _tcsncpy(out_buf, _T("?"), max_chars - 1);
    }
    out_buf[max_chars - 1] = 0;
}

/* Text roles: normal button, pressed button, title, window body, selected, Start.
 * Automatic black/white chooses contrast from the rendered text region (no image decode). */
static COLORREF C710AutoText(LauncherState *st,HDC dc,RECT r,COLORREF fallback){int i,j,n=0;unsigned long sum=0;
    if(r.right<=r.left||r.bottom<=r.top)return fallback;
#ifndef _WIN32_WCE
    if(st->back_pixels&&dc==st->hBackDC)GdiFlush();
#endif
    for(j=0;j<3;j++)for(i=0;i<5;i++){int x=r.left+(r.right-r.left)*(2*i+1)/10,y=r.top+(r.bottom-r.top)*(2*j+1)/6;COLORREF c;
        if(x<0||x>=SCREEN_W||y<0||y>=SCREEN_H)continue;
        if(st->back_pixels&&dc==st->hBackDC){unsigned v=((unsigned short*)st->back_pixels)[(SCREEN_H-1-y)*SCREEN_W+x],rr=v>>11,gg=(v>>5)&63,bb=v&31;c=RGB((rr<<3)|(rr>>2),(gg<<2)|(gg>>4),(bb<<3)|(bb>>2));}else c=GetPixel(dc,x,y);
        if(c!=CLR_INVALID){sum+=299*GetRValue(c)+587*GetGValue(c)+114*GetBValue(c);n++;}}
    return n?(sum/n>=117000?RGB(0,0,0):RGB(255,255,255)):fallback;
}
static COLORREF C710Text(LauncherState *st,HDC dc,int role,RECT r,COLORREF fallback){return st->text_set[role]==1?st->text_colors[role]:st->text_set[role]==2||role<6?C710AutoText(st,dc,r,fallback):fallback;}
static void DrawSkinOrGradientButton(HDC hdc, LauncherState *st, HBITMAP hBmpSkin,
                                     RECT rc, const TCHAR *text, int pressed,
                                     COLORREF c_top, COLORREF c_mid, COLORREF c_bot, COLORREF txt_col) {
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    if (!hBmpSkin) hBmpSkin=pressed?st->skin.hBtnNormal:st->skin.hBtnPressed;
    if (hBmpSkin && DrawBitmapSkin(hdc, st, hBmpSkin, rc.left, rc.top, w, h, 1)) {
        /* artwork drawn */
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
        {RECT tr={rc.left+6,rc.top+(h-11)/2,rc.right-4,rc.top+(h-11)/2+11};SetTextColor(hdc,C710Text(st,hdc,(pressed||hBmpSkin==st->skin.hBtnPressed)?1:0,tr,txt_col));}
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

static void CompactButton(HDC hdc,LauncherState *st,RECT r,const TCHAR *label) {
    DrawSkinOrGradientButton(hdc,st,st->skin.hBtnNormal,r,label,0,RGB(76,94,132),RGB(54,68,98),RGB(36,46,68),RGB(255,255,255));
}
static RECT SplitRect(int left,int right,int y,int h,int i,int count) {
    RECT r;int w=right-left;SetRect(&r,left+w*i/count+1,y,right-w*(count-i-1)/count-1,y+h);return r;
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

    if (st->skin.hWinFrame && DrawBitmapSkin(hdc, st, st->skin.hWinFrame, r.left, r.top, r.right - r.left, r.bottom - r.top, 0)) {
        /* artwork drawn */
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

    if (st->skin.hWinTitlebar && DrawBitmapSkin(hdc, st, st->skin.hWinTitlebar, r.left + 1, r.top + 1, (r.right - r.left) - 2, title_h - 1, 0)) {
        /* artwork drawn */
    } else {
        DrawMultiStopGradientRect(hdc, r.left + 1, r.top + 1, (r.right - r.left) - 2, title_h - 1,
                                  t_top, t_mid, t_bot, 1);
    }

    SelectObject(hdc, st->hUiFontBold);
    SetBkMode(hdc, TRANSPARENT);
    {RECT tr={r.left+5,r.top+3,rc_min.left-2,r.top+title_h};SetTextColor(hdc,C710Text(st,hdc,2,tr,txt_col));}
    DrawEllipsizedText(hdc, r.left + 5, r.top + 3, (rc_min.left - r.left) - 8, title);

    if (st->skin.hBtnMin && DrawBitmapSkin(hdc, st, st->skin.hBtnMin, rc_min.left, rc_min.top, rc_min.right - rc_min.left, rc_min.bottom - rc_min.top, 1)) {
        /* artwork drawn */
    } else {
        DrawMultiStopGradientRect(hdc, rc_min.left, rc_min.top, rc_min.right - rc_min.left, rc_min.bottom - rc_min.top,
                                  RGB(220, 232, 248), RGB(170, 192, 220), RGB(128, 154, 188), 1);
        SetTextColor(hdc, RGB(16, 24, 36));
        ExtTextOut(hdc, rc_min.left + 3, rc_min.top + 1, 0, NULL, _T("_"), 1, NULL);
    }

    if (st->skin.hBtnMax && DrawBitmapSkin(hdc, st, st->skin.hBtnMax, rc_max.left, rc_max.top, rc_max.right - rc_max.left, rc_max.bottom - rc_max.top, 1)) {
        /* artwork drawn */
    } else {
        DrawMultiStopGradientRect(hdc, rc_max.left, rc_max.top, rc_max.right - rc_max.left, rc_max.bottom - rc_max.top,
                                  RGB(220, 232, 248), RGB(170, 192, 220), RGB(128, 154, 188), 1);
        SetTextColor(hdc, RGB(16, 24, 36));
        ExtTextOut(hdc, rc_max.left + 3, rc_max.top + 1, 0, NULL, _T("+"), 1, NULL);
    }

    if (st->skin.hBtnClose && DrawBitmapSkin(hdc, st, st->skin.hBtnClose, rc_close.left, rc_close.top, rc_close.right - rc_close.left, rc_close.bottom - rc_close.top, 1)) {
        /* artwork drawn */
    } else {
        DrawMultiStopGradientRect(hdc, rc_close.left, rc_close.top, rc_close.right - rc_close.left, rc_close.bottom - rc_close.top,
                                  RGB(238, 92, 74), RGB(204, 48, 34), RGB(154, 24, 18), 1);
        SetTextColor(hdc, RGB(255, 255, 255));
        ExtTextOut(hdc, rc_close.left + 3, rc_close.top + 1, 0, NULL, _T("x"), 1, NULL);
    }

    SelectObject(hdc, st->hUiFont);
    if (st->active_modal == MODAL_THEME_PICKER) {
        int i, row_h=(body.bottom-body.top-28)/6;
        for(i=0;i<6&&st->modal_scroll+i<C710ThemeCount(st);i++) {
            int idx=st->modal_scroll+i;RECT row={body.left+6,body.top+4+i*row_h,body.right-6,body.top+2+(i+1)*row_h};
            DrawSkinOrGradientButton(hdc,st,idx==st->selected_index?st->skin.hBtnPressed:st->skin.hBtnNormal,row,C710ThemeLabel(st,idx),idx==st->selected_index,RGB(74,152,245),RGB(42,112,208),RGB(24,76,158),RGB(255,255,255));
        }
        CompactButton(hdc,st,SplitRect(body.left+4,body.right-4,body.bottom-22,20,0,2),_T("< Previous"));
        CompactButton(hdc,st,SplitRect(body.left+4,body.right-4,body.bottom-22,20,1,2),_T("Next >"));
    } else if (st->active_modal == MODAL_DISPLAY_SETTINGS) {
        TCHAR b_scale[48], b_bar[48], b_icon[48];
        RECT r_scale = { body.left + 6, body.top + 6, body.right - 6, body.top + 26 };
        RECT r_bar   = { body.left + 6, body.top + 30, body.right - 6, body.top + 50 };
        RECT r_icon  = { body.left + 6, body.top + 54, body.right - 6, body.top + 74 };
        RECT r_save  = { body.left + 6, body.top + 138, body.right - 6, body.top + 158 };

        _sntprintf(b_scale,47,_T("%sSmall   24 px"),st->taskbar_height==24?_T("[x] "):_T(""));
        _sntprintf(b_bar,47,_T("%sMedium   27 px"),st->taskbar_height==27?_T("[x] "):_T(""));
        _sntprintf(b_icon,47,_T("%sLarge   30 px"),st->taskbar_height==30?_T("[x] "):_T(""));
        { int k; RECT rows[3]={r_scale,r_bar,r_icon}; TCHAR *labels[3]={b_scale,b_bar,b_icon};
          for(k=0;k<3;k++){
            int chosen=st->taskbar_height==24+3*k;
            DrawSkinOrGradientButton(hdc,st,chosen?st->skin.hBtnPressed:st->skin.hBtnNormal,
              rows[k],labels[k],chosen,RGB(76,94,132),RGB(54,68,98),RGB(36,46,68),RGB(255,255,255));
          }
        }
        { RECT prev={body.left+6,body.top+94,body.left+65,body.top+114};
          RECT next={body.right-65,body.top+94,body.right-6,body.top+114};
          RECT q={body.left+6,body.top+116,body.right-6,body.top+136};
          const TCHAR *qs[]={_T("Quality: Performance"),_T("Quality: Optimized"),_T("Quality: Ultra")};
          SetTextColor(hdc,RGB(245,194,66));

          DrawSkinOrGradientButton(hdc,st,st->skin.hBtnNormal,prev,_T("< Prev"),0,RGB(76,94,132),RGB(54,68,98),RGB(36,46,68),RGB(255,255,255));
          DrawSkinOrGradientButton(hdc,st,st->skin.hBtnNormal,next,_T("Next >"),0,RGB(76,94,132),RGB(54,68,98),RGB(36,46,68),RGB(255,255,255));
          DrawSkinOrGradientButton(hdc,st,st->skin.hBtnNormal,q,qs[st->quality_level],0,RGB(76,94,132),RGB(54,68,98),RGB(36,46,68),RGB(255,255,255)); }
        r_save.right=(body.left+body.right)/2-2;
        CompactButton(hdc,st,SplitRect(body.left+4,body.right-4,body.top+138,20,1,2),_T("Brightness"));
        CompactButton(hdc,st,SplitRect(body.left+4,body.right-4,body.top+76,17,0,2),_T("Theme"));
        CompactButton(hdc,st,SplitRect(body.left+4,body.right-4,body.top+76,17,1,2),_T("Bind Home"));
        DrawSkinOrGradientButton(hdc, st, st->skin.hBtnPressed, r_save, _T("Save"), 0,
                                 RGB(54, 152, 92), RGB(36, 118, 68), RGB(22, 84, 46), RGB(255, 255, 255));
    } else if (st->active_modal == MODAL_FILE_BROWSER) {
        const TCHAR *jumps[]={_T("Home"),_T("SD card"),_T("Flash"),_T("BT inbox"),_T("Up")} ;
        int i,top=body.top,rows=BrowserRows(top,body.bottom); TCHAR text[MAX_PATH+10];
        for(i=0;i<5;i++) CompactButton(hdc,st,SplitRect(body.left,body.right,top+2,20,i,5),jumps[i]);
        SetTextColor(hdc,C710Text(st,hdc,3,body,st->active_theme<=THEME_WIN7?RGB(18,26,42):RGB(232,240,255)));
        DrawEllipsizedText(hdc,body.left+4,top+25,body.right-body.left-8-(st->free_text[0]?92:0),st->browser_dir);
        if(st->free_text[0])DrawEllipsizedText(hdc,body.right-94,top+25,90,st->free_text);
        for(i=0;i<rows && i+st->modal_scroll<st->browser_count;i++) {
            BrowserEntry *e=&st->browser_entries[i+st->modal_scroll];
            _sntprintf(text,MAX_PATH+9,_T("%s%s"),e->directory?_T("[DIR] "):_T(""),e->name);text[MAX_PATH+9]=0;
            DrawEllipsizedText(hdc,body.left+6,top+40+i*20,body.right-body.left-12,text);
        }
        if(!st->browser_count)DrawEllipsizedText(hdc,body.left+6,top+40,body.right-body.left-12,_T("Empty or unavailable"));
        CompactButton(hdc,st,SplitRect(body.left,body.right,body.bottom-22,20,0,3),_T("< Prev"));
        _sntprintf(text,MAX_PATH+9,_T("%d/%d%s"),st->browser_count?st->modal_scroll+1:0,st->browser_count,st->browser_truncated?_T("+"):_T(""));
        CompactButton(hdc,st,SplitRect(body.left,body.right,body.bottom-22,20,1,3),text);
        CompactButton(hdc,st,SplitRect(body.left,body.right,body.bottom-22,20,2,3),_T("Next >"));
    } else if (st->active_modal == MODAL_SYS_STATUS) {
        TCHAR bat[16],line[96];MEMORYSTATUS ms;int i;
        const TCHAR *buttons[]={_T("Task Manager"),_T("System Info"),_T("Registry Editor"),_T("Screenshot"),_T("Bind Home Button")};
        ZeroMemory(&ms,sizeof(ms));ms.dwLength=sizeof(ms);GlobalMemoryStatus(&ms);QueryBatteryPercentString(bat,16);
        SetTextColor(hdc,C710Text(st,hdc,3,body,st->active_theme<=THEME_WIN7?RGB(18,26,42):RGB(232,240,255)));
        _sntprintf(line,95,_T("RAM: %lu / %lu MB free"),(unsigned long)(ms.dwAvailPhys/1048576),(unsigned long)(ms.dwTotalPhys/1048576));line[95]=0;
        DrawEllipsizedText(hdc,body.left+6,body.top+4,body.right-body.left-12,line);
        _sntprintf(line,95,_T("Battery: %s | Home: 0x%02X"),bat,st->home_key);line[95]=0;
        DrawEllipsizedText(hdc,body.left+6,body.top+20,body.right-body.left-12,line);
        for(i=0;i<5;i++) CompactButton(hdc,st,SplitRect(body.left+4,body.right-4,body.top+36+(i/2)*25,23,i%2,i==4?1:2),buttons[i]);
        DrawEllipsizedText(hdc,body.left+6,body.top+116,body.right-body.left-12,st->last_status);
    } else if(st->active_modal==MODAL_KEY_LEARN) {
        SetTextColor(hdc,C710Text(st,hdc,3,body,st->active_theme<=THEME_WIN7?RGB(18,26,42):RGB(232,240,255)));
        DrawEllipsizedText(hdc,body.left+6,body.top+12,body.right-body.left-12,_T("Press the desired hardware button."));
        DrawEllipsizedText(hdc,body.left+6,body.top+32,body.right-body.left-12,_T("Event or virtual key is saved."));
        DrawEllipsizedText(hdc,body.left+6,body.top+52,body.right-body.left-12,_T("Home returns to the desktop."));
        CompactButton(hdc,st,SplitRect(body.left+4,body.right-4,body.top+78,24,0,1),_T("Cancel"));
    } else {
        LauncherEntry *items=st->catalogs[st->active_theme].items;int i,count=st->catalogs[st->active_theme].count;
        int row_h=(body.bottom-body.top-8)/4;
        if(count>MAX_ITEMS)count=MAX_ITEMS;
        for(i=0;i<count;i++) {RECT cell=SplitRect(body.left+4,body.right-4,body.top+4+(i/2)*row_h,row_h-3,i%2,2);
            CompactButton(hdc,st,cell,_T(""));DrawItemIcon(hdc,st,i,cell.left+5,cell.top+(row_h-3-18)/2,18,items[i].accent);
            SetTextColor(hdc,C710Text(st,hdc,0,cell,RGB(255,255,255)));DrawEllipsizedText(hdc,cell.left+27,cell.top+(row_h-3-11)/2,cell.right-cell.left-30,items[i].label);
        }
    }
}

static void DrawSystemTray(HDC hdc, LauncherState *st, int bar_x, int bar_y, int bar_h,
                           COLORREF txt_col, COLORREF bg_top, COLORREF bg_bot) {
    SYSTEMTIME tm;
    TCHAR tray_buf[36];
    int tray_w = C710TrayW(bar_h);
    int tray_x = bar_x + SCREEN_W - tray_w;
    int tray_y = bar_y;
    int tray_h = bar_h;

    GetLocalTime(&tm);
    _sntprintf(tray_buf,35,_T("%02d:%02d"),tm.wHour,tm.wMinute);if(st->tray_text_set)txt_col=st->tray_text;
    tray_buf[35] = 0;

    if (!DrawBitmapSkin(hdc,st,st->tray_strip,tray_x,tray_y,tray_w,tray_h,0) && !st->taskbar_skin_drawn) {
        DrawMultiStopGradientRect(hdc, tray_x, tray_y, tray_w, tray_h, bg_top, bg_bot, bg_bot, 1);
        DrawBevelFrame(hdc, tray_x, tray_y, tray_w, tray_h, RGB(180, 210, 245), RGB(20, 32, 52), 1);
    }

    SelectObject(hdc, st->hUiFont);
    SetBkMode(hdc, TRANSPARENT);
    {RECT tr={tray_x,tray_y,tray_x+tray_w,tray_y+tray_h};txt_col=C710Text(st,hdc,8,tr,txt_col);}
    SetTextColor(hdc, txt_col);
    if(st->show_date){
        int line=bar_h/2;
        RECT clip={tray_x+20,bar_y,tray_x+tray_w,bar_y+line};
        if(st->hXpFont)SelectObject(hdc,st->hXpFont);
        ExtTextOut(hdc,clip.left,clip.top,ETO_CLIPPED,&clip,tray_buf,5,NULL);
        _sntprintf(tray_buf,35,_T("%02d/%02d"),tm.wDay,tm.wMonth);
        clip.top+=line;clip.bottom=bar_y+bar_h;
        ExtTextOut(hdc,clip.left,clip.top,ETO_CLIPPED,&clip,tray_buf,5,NULL);
        SelectObject(hdc,st->hUiFont);
    }
    else DrawEllipsizedText(hdc,tray_x+20,bar_y+(bar_h-11)/2,tray_w-22,tray_buf);
    SetTextColor(hdc,txt_col);DrawEllipsizedText(hdc,tray_x+3,bar_y+(bar_h-11)/2,16,_T("^"));
}

/* Keep paint and stylus geometry in sync for the optional XP avatar header. */
static int StartMenuHeaderHeight(const LauncherState *st) {
    if(st->active_theme==THEME_SIMS) return 44;

    return 0;
}
static int StartMenuRowHeight(const LauncherState *st) {
    if(st->active_theme==THEME_SIMS) return 16;
    return StartMenuHeaderHeight(st)?16:19;
}
static void DrawCascadingStartMenu(HDC hdc, LauncherState *st, LauncherEntry *items, int count, int menu_bottom_y) {
    int row_h = StartMenuRowHeight(st);
    int header_h = StartMenuHeaderHeight(st);
    int menu_w = (st->ui_scale_pct > 100) ? 152 : 132;
    int menu_h;
    int menu_x = 3;
    int menu_y;
    int i;

    if (count > MAX_ITEMS) count = MAX_ITEMS;
    menu_h = count * row_h + 6 + header_h + 24;
    menu_y = menu_bottom_y - menu_h - 1;
    if (menu_y < 2) menu_y = 2;
    if (menu_y + menu_h > menu_bottom_y) menu_h = menu_bottom_y - menu_y - 1;

    if (st->skin.hMenuPanel && DrawBitmapSkin(hdc, st, st->skin.hMenuPanel, menu_x, menu_y, menu_w, menu_h, 0)) {
        /* artwork drawn */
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
            if(!DrawBitmapSkin(hdc,st,st->menu_selection_bitmap,hi.left,hi.top,hi.right-hi.left,hi.bottom-hi.top,0)) DrawMultiStopGradientRect(hdc, hi.left, hi.top, hi.right - hi.left, hi.bottom - hi.top,
                                      (st->active_theme==THEME_SIMS?mood_colors[st->sims_moodlet]:RGB(78, 146, 236)), (st->active_theme==THEME_SIMS?mood_colors[st->sims_moodlet]:RGB(49, 106, 197)), (st->active_theme==THEME_SIMS?mood_colors[st->sims_moodlet]:RGB(32, 82, 168)), 1);
            SetTextColor(hdc,C710Text(st,hdc,4,hi,RGB(255,255,255)));
        } else {
            {RECT tr={menu_x+28,iy,menu_x+menu_w-3,iy+row_h};SetTextColor(hdc,C710Text(st,hdc,7,tr,st->menu_text_set?st->menu_text:RGB(18,24,38)));}
        }

        SetBkMode(hdc, TRANSPARENT);
        DrawItemIcon(hdc, st, i, menu_x + 5, iy + (row_h - 1 - isz) / 2, isz, items[i].accent);
        DrawEllipsizedText(hdc, menu_x + 7 + isz + 3, iy + (row_h - 10) / 2, menu_w - (isz + 16), items[i].label);
    }

    {const TCHAR *pwr[]={_T("Sleep"),_T("Restart"),_T("Exit")}; int j; for(j=0;j<3;j++) CompactButton(hdc,st,SplitRect(menu_x+2,menu_x+menu_w-2,menu_y+header_h+count*row_h+4,20,j,3),pwr[j]);}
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

        if (st->skin.hMenuPanel && DrawBitmapSkin(hdc, st, st->skin.hMenuPanel, sx, sy, sw, sh, 0)) {
            /* artwork drawn */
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
                if(!DrawBitmapSkin(hdc,st,st->menu_selection_bitmap,rhi.left,rhi.top,rhi.right-rhi.left,rhi.bottom-rhi.top,0)) DrawMultiStopGradientRect(hdc, rhi.left, rhi.top, rhi.right - rhi.left, rhi.bottom - rhi.top,
                                          (st->active_theme==THEME_SIMS?mood_colors[st->sims_moodlet]:RGB(64, 152, 242)), (st->active_theme==THEME_SIMS?mood_colors[st->sims_moodlet]:RGB(28, 114, 214)), (st->active_theme==THEME_SIMS?mood_colors[st->sims_moodlet]:RGB(20, 86, 174)), 1);
                SetTextColor(hdc,C710Text(st,hdc,4,rhi,RGB(255,255,255)));
            } else {
                {RECT tr={sx+7,ry,sx+sw-7,ry+sub_row_h};SetTextColor(hdc,C710Text(st,hdc,7,tr,st->menu_text_set?st->menu_text:RGB(18,24,38)));}
            }
            SetBkMode(hdc, TRANSPARENT);
            DrawEllipsizedText(hdc, sx + 7, ry + (sub_row_h - 10) / 2, sw - 14, cur->subitems[s].label);
        }
    }
}

static void DrawTaskbarBase(HDC hdc, LauncherState *st, int bar_y, int bar_h,
                            COLORREF c_top, COLORREF c_mid, COLORREF c_bot) {
    st->taskbar_skin_drawn=DrawBitmapSkin(hdc,st,st->skin.hTaskbar,0,bar_y,SCREEN_W,bar_h,0);
    if (st->taskbar_skin_drawn) {
        /* artwork drawn */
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
    if (hBtn && DrawBitmapSkin(hdc, st, hBtn, x, y, w, h, 1)) {
        if(!st->start_caption)return;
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
        {RECT tr={x+4,y,x+w-2,y+h};SetTextColor(hdc,C710Text(st,hdc,5,tr,txt_col));}
        DrawEllipsizedText(hdc, x + 7 + (active ? 1 : 0), y + (h - 11) / 2 + (active ? 1 : 0), w - 10, caption);
    }
}

/* Keep captions inside the cell even with a large ROM fallback font.
   Measure once for both the label and its shadow. */
static void C710DesktopCaption(HDC dc,LauncherState *st,const TCHAR *text,RECT cell,int y,int selected){
    TCHAR buf[LABEL_LEN];
    SIZE extent;
    int n,keep,x;
    RECT clip={cell.left+2,y,cell.right-2,cell.bottom};
    COLORREF color;
    if(!text||!*text)return;
    _tcsncpy(buf,text,LABEL_LEN-1);
    buf[LABEL_LEN-1]=0;
    n=keep=(int)_tcslen(buf);
    if(keep>LABEL_LEN-3)keep=LABEL_LEN-3;
    while(!GetTextExtentPoint32(dc,buf,n,&extent)||extent.cx>C710_CELL_W-4){
        if(!keep)return;
        --keep;
        _tcscpy(buf+keep,_T("..."));
        n=keep+3;
    }
    x=cell.left+(C710_CELL_W-extent.cx)/2;
    SetBkMode(dc,TRANSPARENT);
    color=C710Text(st,dc,selected?4:6,clip,st->desktop_text);
    if(!selected&&st->text_set[6]!=2){
        SetTextColor(dc,RGB(12,16,24));
        ExtTextOut(dc,x+1,y+1,ETO_CLIPPED,&clip,buf,n,NULL);
    }
    SetTextColor(dc,color);
    ExtTextOut(dc,x,y,ETO_CLIPPED,&clip,buf,n,NULL);
}

static void RenderDesktopGridIcons(HDC hdc, LauncherState *st, LauncherEntry *items, int count) {
    int i;
    if (count > MAX_ITEMS) count = MAX_ITEMS;
    SelectObject(hdc, st->hUiFont);
    for (i = 0; i < count; ++i) {
        RECT cell, ic;
        int sel = (!st->menu_open && st->desk_focus && st->selected_index == i);
        if(st->desk_custom&&st->desk_pos[i]<0)continue;
        GetDesktopIconRect(st, i, &cell, &ic);

        if (sel) {
            int hi_bottom=cell.bottom;
            if(!DrawBitmapSkin(hdc,st,st->selection_bitmap,cell.left,cell.top,cell.right-cell.left,hi_bottom-cell.top,0)){
            HBRUSH hiBr = CreateSolidBrush(st->selection_set?st->selection:RGB(49, 106, 197));
            HPEN hiPen = CreatePen(PS_SOLID, 1, RGB(180, 220, 255));
            HBRUSH oBr = (HBRUSH)SelectObject(hdc, hiBr);
            HPEN oPen = (HPEN)SelectObject(hdc, hiPen);
            Rectangle(hdc, cell.left, cell.top, cell.right, hi_bottom);
            SelectObject(hdc, oBr);
            SelectObject(hdc, oPen);
            DeleteObject(hiPen);
            DeleteObject(hiBr);}
        }

        DrawItemIcon(hdc, st, i, ic.left, ic.top, ic.right - ic.left, items[i].accent);

        C710DesktopCaption(hdc,st,items[i].label,cell,ic.bottom+3,sel);
    }
}

static void DrawWallpaperLayer(HDC hdc, LauncherState *st, ThemeId theme) {
    if(st->skin.hWallpaper) PatBlt(hdc,0,0,SCREEN_W,SCREEN_H,BLACKNESS);
    if (!DrawBitmapSkin(hdc, st, st->skin.hWallpaper, 0, 0, SCREEN_W, SCREEN_H, 0)) DrawCachedFallbackWallpaper(hdc, st, theme);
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

static void C710DrawWidgets(LauncherState *st,HDC hdc);
static void RenderWindowsXP(HDC hdc, LauncherState *st) {
    LauncherEntry *items = st->catalogs[THEME_XP].items;
    int count = st->catalogs[THEME_XP].count;
    int bar_h = ClampTaskbarHeight(st->taskbar_height);
    int bar_y = SCREEN_H - bar_h;
    int sb_w = C710StartW(bar_h);
    int sb_h = bar_h;
    int active_btn = st->menu_open || st->start_pressed;

    DrawWallpaperLayer(hdc, st, THEME_XP);
    RenderDesktopGridIcons(hdc, st, items, count);
    C710DrawWidgets(st,hdc);
    

    DrawTaskbarBase(hdc, st, bar_y, bar_h, RGB(58, 134, 244), RGB(34, 92, 212), RGB(20, 62, 168));
    DrawStartButton(hdc, st, 0, bar_y, sb_w, sb_h, _T("start"), active_btn,
                    RGB(92, 206, 98), RGB(58, 168, 66), RGB(34, 128, 42), RGB(255, 255, 255));
    DrawSystemTray(hdc, st, 0, bar_y, bar_h, RGB(255, 255, 255), RGB(28, 152, 242), RGB(16, 114, 206));
}

static void RenderSims(HDC hdc, LauncherState *st) {
    LauncherEntry *items = st->catalogs[THEME_SIMS].items;
    int count = st->catalogs[THEME_SIMS].count;
    int bar_h = ClampTaskbarHeight(st->taskbar_height);
    int bar_y = SCREEN_H - bar_h;
    int sb_w = C710StartW(bar_h);
    int sb_h = bar_h;
    int active_btn = st->menu_open || st->start_pressed;

    DrawWallpaperLayer(hdc, st, THEME_SIMS);
    RenderDesktopGridIcons(hdc, st, items, count);
    C710DrawWidgets(st,hdc);
    

    DrawTaskbarBase(hdc, st, bar_y, bar_h, RGB(27,94,115), RGB(20,75,92), RGB(15,61,76));
    DrawStartButton(hdc, st, 0, bar_y, sb_w, sb_h, _T(""), active_btn,
                    RGB(92, 206, 98), RGB(58, 168, 66), RGB(34, 128, 42), RGB(255, 255, 255));
    DrawSystemTray(hdc, st, 0, bar_y, bar_h, RGB(255, 255, 255), RGB(28, 152, 242), RGB(16, 114, 206));
}

static void RenderWindows7(HDC hdc, LauncherState *st) {
    LauncherEntry *items = st->catalogs[THEME_WIN7].items;
    int count = st->catalogs[THEME_WIN7].count;
    int bar_h = ClampTaskbarHeight(st->taskbar_height);
    int bar_y = SCREEN_H - bar_h;

    if (count > MAX_ITEMS) count = MAX_ITEMS;
    DrawWallpaperLayer(hdc, st, THEME_WIN7);
    RenderDesktopGridIcons(hdc, st, items, count);
    C710DrawWidgets(st,hdc);
    

    DrawTaskbarBase(hdc, st, bar_y, bar_h, RGB(34, 78, 132), RGB(18, 46, 82), RGB(10, 26, 52));

    DrawStartButton(hdc, st, 0, bar_y, C710StartW(bar_h), bar_h, _T(""), st->menu_open || st->start_pressed,
                    RGB(122, 218, 255), RGB(42, 152, 228), RGB(18, 86, 156), RGB(255, 255, 255));
    DrawSystemTray(hdc, st, 0, bar_y, bar_h, RGB(236, 248, 255), RGB(18, 48, 88), RGB(10, 28, 56));
}

static void RenderWindows8(HDC hdc, LauncherState *st) {
    LauncherEntry *items = st->catalogs[THEME_WIN8].items;
    int count = st->catalogs[THEME_WIN8].count;
    int bar_h = ClampTaskbarHeight(st->taskbar_height);
    DrawWallpaperLayer(hdc, st, THEME_WIN8);

    DrawTaskbarBase(hdc, st, 0, bar_h, RGB(18, 24, 68), RGB(12, 16, 48), RGB(8, 12, 36));
    DrawStartButton(hdc, st, 0, 0, C710StartW(bar_h), bar_h, _T("Start"), st->menu_open || st->start_pressed,
                    RGB(0, 174, 238), RGB(0, 142, 202), RGB(0, 112, 168), RGB(255, 255, 255));
    DrawSystemTray(hdc, st, 0, 0, bar_h, RGB(255, 255, 255), RGB(12, 18, 54), RGB(8, 12, 38));

    RenderDesktopGridIcons(hdc,st,items,count);
    C710DrawWidgets(st,hdc);
}

static int StartHit(const LauncherState *st, int x, int y, int h) {
    int by=st->active_theme==THEME_WIN8?0:SCREEN_H-h;
    return y>=by && y<by+h && x>=0 && x<C710StartW(h);
}

static void RenderWindows11(HDC hdc, LauncherState *st) {
    LauncherEntry *items = st->catalogs[st->active_theme].items;
    int count = st->catalogs[st->active_theme].count;
    int bar_h = ClampTaskbarHeight(st->taskbar_height);
    int bar_y = SCREEN_H - bar_h;

    if (count > MAX_ITEMS) count = MAX_ITEMS;
    DrawWallpaperLayer(hdc, st, st->active_theme);
    RenderDesktopGridIcons(hdc, st, items, count);
    C710DrawWidgets(st,hdc);
    

    DrawTaskbarBase(hdc, st, bar_y, bar_h, RGB(32, 38, 51), RGB(32, 38, 51), RGB(32, 38, 51));

    DrawStartButton(hdc, st, 0, bar_y, C710StartW(bar_h), bar_h, _T(""), st->menu_open || st->start_pressed,
                    RGB(96, 178, 255), RGB(56, 134, 232), RGB(34, 92, 184), RGB(255, 255, 255));

    DrawSystemTray(hdc, st, 0, bar_y, bar_h, RGB(232, 242, 255), RGB(20, 28, 46), RGB(12, 18, 32));
}

#include "C710_Connection.h"
#include "C710_Backlight.h"
#include "C710_Persist.h"
#include "C710_Desktop.h"
#include "C710_Handheld.h"
#include "C710_Audio.h"
/* The user-supplied 145 x 183 canvas includes the entire right/bottom
 * penumbra. Only the 142 x 180 body and open cascade receive input. */
enum { XP_COL=71, XP_HEAD=24, XP_ROW=20, XP_ROWS=7, XP_FOOT=16,
       XP_MENU_W=2*XP_COL, XP_MENU_H=XP_HEAD+XP_ROWS*XP_ROW+XP_FOOT, XP_SUB_W=144 };
static const TCHAR *const xp_links[]={_T("All Programs"),_T("Themes"),_T("Display"),
    _T("Browse"),_T("System"),_T("Bind key")};
static const ModalType xp_modals[]={MODAL_APP_DRAWER,MODAL_THEME_PICKER,MODAL_DISPLAY_SETTINGS,
    MODAL_FILE_BROWSER,MODAL_SYS_STATUS,MODAL_KEY_LEARN};
static int XpMenuTop(const LauncherState *st){return SCREEN_H-ClampTaskbarHeight(st->taskbar_height)-XP_MENU_H;}
/* 0..7 are catalog slots. 8..13 are direct links. Column-major order. */
static int XpMenuSlot(int col,int row){
    static const int slots[2][XP_ROWS]={{0,1,2,3,4,5,8},{6,7,9,10,11,12,13}};
    return slots[col][row];
}
static int XpCascade(const LauncherState *st,RECT *r){
    const ThemeCatalogData *cat=&st->catalogs[st->active_theme];
    int i=st->selected_index,n,y,bottom=XpMenuTop(st)+XP_MENU_H;
    if(!st->submenu_open||i<0||i>=cat->count||i>=MAX_ITEMS)return 0;
    n=cat->items[i].sub_count;
    if(n<=0)return 0;
    if(n>MAX_SUBITEMS)n=MAX_SUBITEMS;
    y=XpMenuTop(st)+XP_HEAD+(i<6?i:i-6)*XP_ROW;
    if(y+n*XP_ROW>bottom)y=bottom-n*XP_ROW;
    SetRect(r,XP_MENU_W,y,XP_MENU_W+XP_SUB_W,y+n*XP_ROW);
    return n;
}
static void XpMenuHighlight(LauncherState *st,HDC dc,RECT r){
    int w=r.right-r.left;
    if(!DrawBitmapSkin(dc,st,st->menu_selection_bitmap,r.left,r.top,w,XP_ROW,0))
        C710FlatRect(dc,r.left,r.top,w,XP_ROW,st->selection_set?st->selection:RGB(49,106,197));
}
static void XpMenuLabel(LauncherState *st,HDC dc,RECT r,const TCHAR *text,int role,int centered){
    COLORREF fg=role==7?(st->menu_text_set?st->menu_text:RGB(15,35,68)):RGB(255,255,255);
    SIZE sz={0,10};
    int x=r.left;
    SetTextColor(dc,C710Text(st,dc,role,r,fg));
    if(GetTextExtentPoint32(dc,text,(int)_tcslen(text),&sz)&&centered&&sz.cx<r.right-r.left)
        x+=(r.right-r.left-sz.cx)/2;
    DrawEllipsizedText(dc,x,r.top+(r.bottom-r.top-sz.cy)/2,r.right-x,text);
}
static void DrawXpMenu(LauncherState *st,HDC dc){
    static const TCHAR *const power[]={_T("Sleep"),_T("Restart"),_T("Exit")};
    ThemeCatalogData *cat=&st->catalogs[st->active_theme];
    int y=XpMenuTop(st),i,col,n,shadow=0;
    COLORREF ink=st->menu_text;
    int light_ink=st->menu_text_set&&(299*GetRValue(ink)+587*GetGValue(ink)+114*GetBValue(ink)>=117000);
    RECT r,sub;
    BITMAP bm;
    HFONT old;
    if(st->skin.hMenuPanel && GetObject(st->skin.hMenuPanel,sizeof(bm),&bm))
        shadow=(bm.bmWidth==XP_MENU_W+3&&bm.bmHeight==XP_MENU_H+3)?3:0;
    if(!DrawBitmapSkin(dc,st,st->skin.hMenuPanel,0,y,XP_MENU_W+shadow,XP_MENU_H+shadow,0)){
        DrawMultiStopGradientRect(dc,0,y,142,24,RGB(14,86,190),RGB(37,115,215),RGB(63,141,234),1);
        C710FlatRect(dc,0,y+24,71,140,light_ink?RGB(31,53,86):RGB(255,255,255));
        C710FlatRect(dc,71,y+24,71,140,light_ink?RGB(21,40,67):RGB(211,229,250));
        DrawMultiStopGradientRect(dc,0,y+164,142,16,RGB(66,142,235),RGB(36,116,218),RGB(14,86,190),1);
    }
    SetBkMode(dc,TRANSPARENT);
    old=(HFONT)SelectObject(dc,st->hUiFontBold);
    if(!DrawBitmapSkin(dc,st,st->skin.hAvatar,3,y+2,20,20,0))
        DrawItemIcon(dc,st,0,3,y+2,20,RGB(34,107,204));
    SetRect(&r,27,y,140,y+XP_HEAD);
    XpMenuLabel(st,dc,r,_T("Administrator"),2,0);
    SelectObject(dc,st->hXpFont?st->hXpFont:st->hUiFont);
    for(col=0;col<2;col++)for(i=0;i<XP_ROWS;i++){
        int id=XpMenuSlot(col,i),x=col*XP_COL,t=y+XP_HEAD+i*XP_ROW;
        int selected=id==st->selected_index;
        int size=col?12:16;
        const TCHAR *label;
        if(id<MAX_ITEMS&&id>=cat->count)continue;
        SetRect(&r,x,t,x+XP_COL,t+XP_ROW);
        if(selected)XpMenuHighlight(st,dc,r);
        r.right-=2;
        if(id<MAX_ITEMS){
            LauncherEntry *item=&cat->items[id];
            label=item->label;
            DrawItemIcon(dc,st,id,x+2,t+(XP_ROW-size)/2,size,item->accent);
            r.left+=size+4;
            if(item->sub_count>0){
                RECT arrow={x+XP_COL-8,t,x+XP_COL,t+XP_ROW};
                XpMenuLabel(st,dc,arrow,_T(">"),selected?4:7,1);
                r.right=arrow.left;
            }
        }else{
            label=xp_links[id-MAX_ITEMS];
            r.left+=4;
        }
        XpMenuLabel(st,dc,r,label,selected?4:7,0);
    }
    for(i=0;i<3;i++){
        SetRect(&r,i*XP_MENU_W/3,y+XP_MENU_H-XP_FOOT,(i+1)*XP_MENU_W/3,y+XP_MENU_H);
        XpMenuLabel(st,dc,r,power[i],2,1);
    }
    n=XpCascade(st,&sub);
    if(n){
        LauncherEntry *item=&cat->items[st->selected_index];
        if(!DrawBitmapSkin(dc,st,st->skin.hSubPanel,sub.left,sub.top,XP_SUB_W,n*XP_ROW,0)){
            C710FlatRect(dc,sub.left,sub.top,XP_SUB_W,n*XP_ROW,light_ink?RGB(31,53,86):RGB(255,255,255));
            C710FlatRect(dc,sub.left,sub.top,1,n*XP_ROW,RGB(89,129,196));
        }
        for(i=0;i<n;i++){
            int t=sub.top+XP_ROW*i,selected=i==st->sub_selected_index;
            SetRect(&r,sub.left,t,sub.right,t+XP_ROW);
            if(selected)XpMenuHighlight(st,dc,r);
            r.left+=5;r.right-=4;
            XpMenuLabel(st,dc,r,item->subitems[i].label,selected?4:7,0);
        }
    }
    if(old)SelectObject(dc,old);
}

static void RenderFrame(LauncherState *st, HDC targetDC, const RECT *dirty) {
    int saved;
    if (!st || !st->hBackDC || st->suspended_for_child) return;
    EnsureUiFonts(st, st->hBackDC);
    EnsureThemeSkinLoaded(st, st->hBackDC);

    saved=SaveDC(st->hBackDC);
    if(saved) IntersectClipRect(st->hBackDC,dirty->left,dirty->top,dirty->right,dirty->bottom);
    if(hh.page==HH_LOCK)goto handheld_overlay;
    st->taskbar_skin_drawn=0;
    if (st->active_theme == THEME_XP)         RenderWindowsXP(st->hBackDC, st);
    else if (st->active_theme == THEME_WIN7) RenderWindows7(st->hBackDC, st);
    else if (st->active_theme == THEME_WIN8) RenderWindows8(st->hBackDC, st);
    else if (st->active_theme == THEME_SIMS) RenderSims(st->hBackDC, st);
    else                                     RenderWindows11(st->hBackDC, st);

    C710DrawTasks(st,st->hBackDC);
    C710DrawArrange(st,st->hBackDC);
    if(st->menu_open){
        ThemeCatalogData *cat=&st->catalogs[st->active_theme];
        if(st->active_theme==THEME_XP)DrawXpMenu(st,st->hBackDC);
        else DrawCascadingStartMenu(st->hBackDC,st,cat->items,cat->count,
            st->active_theme==THEME_WIN8?SCREEN_H-4:SCREEN_H-ClampTaskbarHeight(st->taskbar_height));
    }
    if(st->tray_open)C710DrawTrayPopup(st,st->hBackDC);
    if (st->active_modal != MODAL_NONE && !st->win_minimized) {
        const TCHAR *wtitle = _T("Window");
        if (st->active_modal == MODAL_THEME_PICKER) wtitle = _T("Theme Selector");
        else if (st->active_modal == MODAL_DISPLAY_SETTINGS) wtitle = _T("Display & Grid");
        else if (st->active_modal == MODAL_FILE_BROWSER) wtitle = _T("Storage Browser");
        else if (st->active_modal == MODAL_SYS_STATUS) wtitle = _T("System & Battery");
        else if (st->active_modal == MODAL_KEY_LEARN) wtitle = _T("Bind Home Button");
        else wtitle = _T("App Drawer");
        DrawThemedWindowFrame(st->hBackDC, st, wtitle);
    }

    if(st->audio_open)C710AudioPaint(st,st->hBackDC);
handheld_overlay:
    if(hh.page)HhPaint(st,st->hBackDC);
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
        case 6: LaunchStream(st,hwnd);break;
        case 7: OpenThemedModal(st,hwnd,MODAL_FILE_BROWSER);BrowseGames(st);break;
        case 8: LaunchFallback(st,hwnd,_T("Utilities\\SysInfo Retriever.exe"),_T("Utilities\\ResInfo.exe"));break;
        case 9: OpenThemedModal(st,hwnd,MODAL_KEY_LEARN);break;
        case 10: C710AudioOpen(st,hwnd);break;
        default:
            LaunchExternalProgram(st, hwnd, sub->target_path);
            break;
    }
}

static void XpMenuClick(LauncherState *st,HWND hwnd,int x,int y){
    ThemeCatalogData *cat=&st->catalogs[st->active_theme];
    RECT sub;
    int dy=y-XpMenuTop(st),n=XpCascade(st,&sub);
    if(n&&x>=sub.left&&x<sub.right&&y>=sub.top&&y<sub.bottom){
        int row=(y-sub.top)/XP_ROW;
        ExecuteSubmenuAction(st,hwnd,&cat->items[st->selected_index].subitems[row]);
        return;
    }
    st->submenu_open=0;
    if(x>=0&&x<XP_MENU_W&&dy>=0&&dy<XP_MENU_H){
        if(dy>=XP_MENU_H-XP_FOOT){
            st->menu_open=0;
            PowerAction(st,hwnd,x<XP_MENU_W/3?0:x<2*XP_MENU_W/3?1:2);
            return;
        }
        if(dy>=XP_HEAD){
            int id=XpMenuSlot(x/XP_COL,(dy-XP_HEAD)/XP_ROW);
            if(id>=MAX_ITEMS){
                OpenThemedModal(st,hwnd,xp_modals[id-MAX_ITEMS]);
                return;
            }
            if(id<cat->count){
                LauncherEntry *item=&cat->items[id];
                st->selected_index=id;
                if(item->sub_count>0){
                    st->submenu_open=1;
                    st->sub_selected_index=0;
                }else if(item->target_path[0]){
                    st->menu_open=0;
                    LaunchExternalProgram(st,hwnd,item->target_path);
                    return;
                }
            }
        }
    }else st->menu_open=0;
    InvalidateRect(hwnd,NULL,FALSE);
}

static void ActivateSelection(LauncherState *st, HWND hwnd) {
    LauncherEntry *items;
    int count;

    if (st->active_modal == MODAL_THEME_PICKER) {
        if (st->selected_index >= 0 && st->selected_index < C710ThemeCount(st)) {
            C710ChooseTheme(st,st->selected_index);
            st->selected_index = 0;
            SaveSettingsToIni(st);
        }
        st->active_modal = MODAL_NONE;
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    if (st->active_modal != MODAL_NONE) {
        st->active_modal = MODAL_NONE;FreeBrowser(st);SyncHomeTimer(st,hwnd);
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

        if(!st->menu_open && idx==4) {OpenThemedModal(st,hwnd,MODAL_FILE_BROWSER);return;}
        if(!st->menu_open && idx==7) {OpenThemedModal(st,hwnd,MODAL_DISPLAY_SETTINGS);return;}
        if (items[idx].sub_count>0) {
            st->menu_open=1;
            st->submenu_open = 1;
            st->sub_selected_index = 0;
            InvalidateRect(hwnd, NULL, FALSE);
        } else {
            LaunchExternalProgram(st, hwnd, items[idx].target_path);
        }
    }
}

/* Move within a column and across on the same row. Enter reuses touch
 * dispatch, including actions unavailable as desktop icons. */
static int XpMenuKey(LauncherState *st,HWND hwnd,WPARAM key){
    int i=st->selected_index,col=0,row=0,n;
    RECT sub;
    if(key!=VK_LEFT&&key!=VK_RIGHT&&key!=VK_UP&&key!=VK_DOWN&&key!=VK_RETURN&&key!=VK_ESCAPE)return 0;
    n=XpCascade(st,&sub);
    if(n){
        int pos=st->sub_selected_index;
        if(pos<0||pos>=n)pos=0;
        if(key==VK_LEFT||key==VK_ESCAPE)st->submenu_open=0;
        else if(key==VK_UP)st->sub_selected_index=(pos+n-1)%n;
        else if(key==VK_DOWN)st->sub_selected_index=(pos+1)%n;
        else if(key==VK_RETURN)XpMenuClick(st,hwnd,sub.left,sub.top+pos*XP_ROW);
    }else if(key==VK_ESCAPE){
        st->menu_open=st->submenu_open=0;
        if(i>=MAX_ITEMS)st->selected_index=0;
    }else{
        if(i>=0&&i<6)row=i;
        else if(i==8)row=6;
        else if(i>=6&&i<14){col=1;row=i<8?i-6:i-7;}
        if(key==VK_UP)row=(row+XP_ROWS-1)%XP_ROWS;
        if(key==VK_DOWN)row=(row+1)%XP_ROWS;
        if(key==VK_LEFT)col=0;
        if(key==VK_RIGHT)col=1;
        st->selected_index=XpMenuSlot(col,row);
        if(key==VK_RETURN)XpMenuClick(st,hwnd,col*XP_COL,XpMenuTop(st)+XP_HEAD+row*XP_ROW);
    }
    InvalidateRect(hwnd,NULL,FALSE);
    return 1;
}

static int PtInRectInclusive(RECT r, int x, int y) {
    return (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom);
}

static LRESULT CALLBACK C710WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    LauncherState *st = (LauncherState *)GetWindowLongPtr(hwnd, GWLP_USERDATA);

    if(st&&HhEvent(st,hwnd,msg,wParam,lParam))return 0;
    if(st&&st->audio_open){
        if(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP||msg==WM_MOUSEMOVE){
            C710AudioPointer(st,hwnd,msg,(short)LOWORD(lParam),(short)HIWORD(lParam));
            return 0;
        }
        if(msg==WM_KEYDOWN){
            int pct=C710Percent(st->audio_pair,st->audio_stereo);
            if(wParam==VK_ESCAPE||wParam==VK_RETURN)C710AudioClose(st,hwnd);
            else if(wParam==VK_LEFT||wParam==VK_DOWN)C710AudioAdjust(st,hwnd,pct-5);
            else if(wParam==VK_RIGHT||wParam==VK_UP)C710AudioAdjust(st,hwnd,pct+5);
            else if(wParam==VK_SPACE&&!(lParam&(1L<<30)))ToggleMute(st,hwnd);
            return 0;
        }
        if(msg==WM_CANCELMODE||(msg==WM_ACTIVATE&&LOWORD(wParam)==WA_INACTIVE))
            st->audio_drag=st->audio_pressed=0;
#ifdef WM_CAPTURECHANGED
        if(msg==WM_CAPTURECHANGED)st->audio_drag=st->audio_pressed=0;
#endif
        if(msg==WM_ACTIVATE&&LOWORD(wParam)!=WA_INACTIVE)C710AudioOpen(st,hwnd);
        if(msg==WM_TIMER&&wParam==TIMER_CLOCK_ID)C710AudioRead(st,hwnd);
    }
    switch (msg) {
        case WM_CREATE: {
            HDC hdc = GetDC(hwnd);
            SYSTEMTIME tm;
            st = (LauncherState *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(LauncherState));
            if (!st) { ReleaseDC(hwnd, hdc); return -1; }
            st->active_theme = THEME_XP;
            st->ui_scale_pct = 100;
            st->taskbar_height = DEFAULT_TASKBAR_H;
            st->icon_size = DEFAULT_TASKBAR_H;
            st->font_pt = 8;
            _tcsncpy(st->font_face, _T("Tahoma"), FONT_NAME_LEN - 1);
            st->skin.loaded_theme = (ThemeId)-1;
            st->fallback_wall_theme = (ThemeId)-1;

            DetectBaseDirectory(st);
            InitDynamicApis(st);

            st->hBackDC = CreateCompatibleDC(hdc);
            st->hBackBmp = C710Dib565(hdc,SCREEN_W,SCREEN_H,&st->back_pixels);
            if(!st->hBackBmp||!st->back_pixels){if(st->hBackBmp)DeleteObject(st->hBackBmp);st->back_pixels=NULL;st->hBackBmp=CreateCompatibleBitmap(hdc,SCREEN_W,SCREEN_H);}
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

            LoadLauncherIniIfPresent(st);
            C710DiscoverThemes(st);
            if(st->custom_theme[0]){int idx=C710CurrentThemeIndex(st);if(idx>=THEME_COUNT)st->active_theme=st->custom_list[idx-THEME_COUNT].layout;else st->custom_theme[0]=0;}
            C710ThemeOptions(st);
#ifdef _WIN32_WCE
            if(st->api.hCoreDll) {
                st->play_sound=(BOOL (WINAPI *)(LPCTSTR,HMODULE,DWORD))GetProcAddress(st->api.hCoreDll,_T("PlaySoundW"));
                if(!st->play_sound) st->play_sound=(BOOL (WINAPI *)(LPCTSTR,HMODULE,DWORD))GetProcAddress(st->api.hCoreDll,_T("PlaySound"));
            }
#endif
#ifdef _WIN32_WCE
            st->home_event_handle=CreateEventW(NULL,FALSE,FALSE,L"EVENT_2NDKEY_DOWN");
            if(st->api.hCoreDll) st->async_key=(PFN_ASYNC_KEY)(void (*)(void))GetProcAddress(st->api.hCoreDll,_T("GetAsyncKeyState"));
#else
            st->async_key=GetAsyncKeyState;
#endif
            LoadHomeKey(st);
#ifndef _WIN32_WCE
            if(c710_preview_mode)st->sound_enabled=0;
#endif
            ThemeSound(st,_T("Sounds\\startup.wav"));
            SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)st);

            st->foreground = 1;
#ifndef _WIN32_WCE
            if(c710_preview_mode){ReleaseDC(hwnd,hdc);return 0;}
#endif
            SetTimer(hwnd, TIMER_CLOCK_ID, 1000, NULL);
            SetTimer(hwnd, TIMER_ANIM_ID, anim_ms[st->quality_level], NULL);
            /* Decorative pulse disabled: event-driven rendering. */
            ReleaseDC(hwnd, hdc);
            if(st->autostart_hotkey) SpawnProgram(st,hwnd,_T("Utilities\\HotKey\\HotKey1.2.exe"),NULL,1,1);
            return 0;
        }

        case WM_ACTIVATE: {
            if (st) st->foreground = LOWORD(wParam) != WA_INACTIVE;
            if(st && st->child_process && WaitForSingleObject(st->child_process,0)==WAIT_OBJECT_0) FinishChild(st,hwnd);
            else if(st&&st->foreground&&st->child_process)C710ShowDesktop(st,hwnd);
            break;
        }

        case WM_TIMER: {
            if (!st) break;
            SyncHomeTimer(st,hwnd);
            if(wParam==TIMER_HOME_ID) {PollHome(st,hwnd);return 0;}
            if(wParam==TIMER_CLOCK_ID&&C710ReapTasks(st)&&!st->child_process)InvalidateRect(hwnd,NULL,FALSE);
            if(st->child_process) {
                if(wParam==TIMER_CLOCK_ID) {
                    if(WaitForSingleObject(st->child_process,0)!=WAIT_TIMEOUT)FinishChild(st,hwnd);
                    else C710CheckForegroundTask(st,hwnd);
                }
                return 0;
            }
            if (wParam == TIMER_CLOCK_ID) {
                SYSTEMTIME tm;
                GetLocalTime(&tm);
                if(st->active_modal==MODAL_SYS_STATUS) InvalidateRect(hwnd,&st->win_rect,FALSE);
                if(st->tray_open)InvalidateRect(hwnd,NULL,FALSE);
                if((st->widget_mask&2) && tm.wSecond%5==0){
                    /* Only free memory changes between clock and task events. */
                    int t,b,r[4];
                    RECT dirty;
                    C710DeskBounds(st,&t,&b);
                    C710DeskRect(9,st->desk_pos[9],t,b,r);
                    SetRect(&dirty,r[0],r[1],r[2],r[3]);
                    InvalidateRect(hwnd,&dirty,FALSE);
                }
                if (tm.wMinute != st->last_minute) {
                    st->last_minute = tm.wMinute;
                    InvalidateRect(hwnd, NULL, FALSE);
                }
            } else if (wParam == TIMER_ANIM_ID) {
                if (st->foreground && !st->suspended_for_child && (st->scene || st->active_theme == THEME_SIMS) && !st->dragging_win && !st->menu_open && st->active_modal == MODAL_NONE) {
                    st->anim_phase = (st->anim_phase + 1) % 8;
                    st->ambient_step = (st->ambient_step + anim_ms[st->quality_level]/50) % 24000;
                    if(st->scene) { RECT a={0,0,320,165}; InvalidateRect(hwnd,&a,FALSE); }
                    if(st->active_theme==THEME_SIMS) { RECT a={0,SCREEN_H-st->taskbar_height,C710StartW(st->taskbar_height),SCREEN_H}; InvalidateRect(hwnd,&a,FALSE); }
                }
            }
            return 0;
        }

        case WM_KEYDOWN: {
            if (!st || st->child_process) break;
            if(st->menu_open&&st->active_theme==THEME_XP&&XpMenuKey(st,hwnd,wParam))return 0;
            if(st->tray_open&&(wParam==VK_RETURN||wParam==VK_LEFT||wParam==VK_RIGHT||wParam==VK_DOWN||wParam==VK_UP))return 0;
            if(st->task_overflow){st->task_overflow=0;InvalidateRect(hwnd,NULL,FALSE);return 0;}
            if(wParam==_T('P')&&st->active_modal!=MODAL_KEY_LEARN){MessageBox(hwnd,C710SaveSnapshot(st)?_T("Saved theme_snapshot.bmp"):_T("Snapshot failed"),_T("Snapshot"),MB_OK);return 0;}
            if(st->active_modal==MODAL_KEY_LEARN&&!st->win_minimized) {if(wParam==VK_ESCAPE){st->active_modal=MODAL_NONE;SyncHomeTimer(st,hwnd);InvalidateRect(hwnd,NULL,FALSE);}else if(wParam>=8&&wParam<255&&!(lParam&(1L<<30)))LearnKey(st,hwnd,(int)wParam);return 0;}
            if (wParam == VK_F1 || wParam == _T('1')) {
                C710ChooseTheme(st,THEME_XP); st->selected_index = 0; SaveSettingsToIni(st);
                InvalidateRect(hwnd, NULL, FALSE); return 0;
            }
            if (wParam == _T('2')) {
                C710ChooseTheme(st,THEME_WIN7); st->selected_index = 0; SaveSettingsToIni(st);
                InvalidateRect(hwnd, NULL, FALSE); return 0;
            }
            if (wParam == _T('3')) {
                C710ChooseTheme(st,THEME_WIN8); st->selected_index = 0; SaveSettingsToIni(st);
                InvalidateRect(hwnd, NULL, FALSE); return 0;
            }
            if (wParam == VK_F4 || wParam == _T('4')) {
                C710ChooseTheme(st,THEME_WIN11); st->selected_index = 0; SaveSettingsToIni(st);
                InvalidateRect(hwnd, NULL, FALSE); return 0;
            }
            if (wParam == _T('6')) { C710ChooseTheme(st,THEME_SIMS); st->selected_index = 0; SaveSettingsToIni(st); InvalidateRect(hwnd,NULL,FALSE); return 0; }
            if (wParam == _T('5')) { C710ChooseTheme(st,THEME_ONEUI9); st->selected_index = 0; SaveSettingsToIni(st); InvalidateRect(hwnd, NULL, FALSE); return 0; }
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
                if (st->active_modal != MODAL_NONE) {st->active_modal = MODAL_NONE;FreeBrowser(st);SyncHomeTimer(st,hwnd);}
                else if(st->tray_open) {st->tray_open=0;st->desk_items_open=0;}
                else if (st->submenu_open) st->submenu_open = 0;
                else if(st->desk_edit)st->desk_edit=0;
                else {
                    st->menu_open = !st->menu_open;
                    if(st->menu_open)st->selected_index=0;
                }
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if(st->desk_custom&&!st->menu_open&&!st->tray_open&&(st->active_modal==MODAL_NONE||st->win_minimized)&&(wParam==VK_UP||wParam==VK_DOWN||wParam==VK_LEFT||wParam==VK_RIGHT)){
                int i,j,vertical=(wParam==VK_UP||wParam==VK_DOWN),step=(wParam==VK_LEFT||wParam==VK_UP)?-1:1;
                int cur=(st->selected_index>=0&&st->selected_index<8)?st->desk_pos[st->selected_index]:-1;
                if(st->desk_edit)return 0;
                st->desk_focus=1;
                /* Traverse by columns for up/down and by rows for left/right. */
                if(cur<0)cur=step>0?C710_DESK_SLOTS-1:0;
                else if(vertical)cur=(cur%5)*4+cur/5;
                for(i=1;i<=C710_DESK_SLOTS;i++){
                    int slot=(cur+step*i+C710_DESK_SLOTS)%C710_DESK_SLOTS;
                    if(vertical)slot=(slot%4)*5+slot/4;
                    for(j=0;j<8;j++)if(st->desk_pos[j]==slot){
                        st->selected_index=j;
                        InvalidateRect(hwnd,NULL,FALSE);
                        return 0;
                    }
                }
                return 0;
            }
            if (wParam == VK_UP || wParam == VK_DOWN || wParam == VK_LEFT || wParam == VK_RIGHT) st->desk_focus=1;
            if(st->desk_edit && wParam==VK_RETURN)return 0;
            if (wParam == VK_UP) {
                if (st->active_modal == MODAL_THEME_PICKER) {
                    st->selected_index = (st->selected_index + C710ThemeCount(st) - 1) % C710ThemeCount(st);st->modal_scroll=(st->selected_index/6)*6;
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
                    st->selected_index = (st->selected_index + 1) % C710ThemeCount(st);st->modal_scroll=(st->selected_index/6)*6;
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
                if (st->menu_open && !st->submenu_open && st->catalogs[st->active_theme].items[st->selected_index%MAX_ITEMS].sub_count>0) {
                    st->submenu_open = 1;
                    st->sub_selected_index = 0;
                } else {
                    st->selected_index = (st->selected_index + 1) % MAX_ITEMS;
                }
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (wParam == VK_LEFT) {
                if (st->submenu_open) {
                    st->submenu_open = 0;
                } else {
                    st->selected_index = (st->selected_index + MAX_ITEMS - 1) % MAX_ITEMS;
                }
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (wParam == VK_RETURN) {
                if(!st->desk_custom||st->menu_open||st->active_modal!=MODAL_NONE||(st->selected_index>=0&&st->selected_index<8&&st->desk_pos[st->selected_index]>=0)) ActivateSelection(st, hwnd);
                return 0;
            }
            break;
        }

        case WM_LBUTTONDOWN: {
            int x = (short)LOWORD(lParam);
            int y = (short)HIWORD(lParam);
            int bar_h;
            if (!st || st->child_process) break;
            if(st->task_overflow)return 0;
            st->caption_click=0;
            bar_h = ClampTaskbarHeight(st->taskbar_height);

            if (st->active_modal != MODAL_NONE && !st->win_minimized) {
                RECT r = st->win_rect;
                int title_h = (st->ui_scale_pct > 100) ? 18 : 16;
                RECT rc_min, rc_max, rc_close;
                GetWindowCaptionButtons(r, title_h, &rc_min, &rc_max, &rc_close);

                if (PtInRectInclusive(rc_close, x, y)) {
                    st->caption_click=1;
                    st->active_modal = MODAL_NONE;FreeBrowser(st);SyncHomeTimer(st,hwnd);
                    st->win_maximized = 0;
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }
                if (PtInRectInclusive(rc_max, x, y)) {
                    st->caption_click=1;
                    if (!st->win_maximized) {
                        st->win_restore_rect = st->win_rect;
                        SetRect(&st->win_rect,2,st->active_theme==THEME_WIN8?bar_h+2:2,SCREEN_W-2,st->active_theme==THEME_WIN8?SCREEN_H-2:SCREEN_H-bar_h-2);
                        st->win_maximized = 1;
                    } else {
                        st->win_rect = st->win_restore_rect;
                        st->win_maximized = 0;
                    }
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }
                if (PtInRectInclusive(rc_min, x, y)) {
                    st->caption_click=1;
                    st->win_minimized = 1;SyncHomeTimer(st,hwnd);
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

            if(st->desk_edit&&!st->tray_open&&!st->menu_open&&(st->active_modal==MODAL_NONE||st->win_minimized)){int t,b;C710DeskBounds(st,&t,&b);if(y>=t&&y<b){st->desk_drag=C710DeskHit(st,x,y);st->desk_target=st->desk_drag>=0?st->desk_pos[st->desk_drag]:-1;if(st->desk_drag>=0){
                    st->desk_drag_dx=st->desk_drag>=8&&x/C710_CELL_W>st->desk_target%5?C710_CELL_W:0;
                    SetCapture(hwnd);
                }return 0;}}
            if (StartHit(st, x, y, bar_h)) {
                st->start_pressed = 1;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            break;
        }

        case WM_MOUSEMOVE: {
            if(st&&st->desk_edit&&st->desk_drag>=0){int x=(short)LOWORD(lParam),y=(short)HIWORD(lParam),t=C710DeskTarget(st,x,y,st->desk_drag);if(t!=st->desk_target){st->desk_target=t;InvalidateRect(hwnd,NULL,FALSE);}return 0;}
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
                {int bottom=st->active_theme==THEME_WIN8?SCREEN_H:SCREEN_H-bar_h,top=st->active_theme==THEME_WIN8?bar_h:0;if(ny+h>bottom)ny=bottom-h;if(ny<top)ny=top;}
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

            if (!st || st->child_process) break;
            if(st->desk_edit&&st->desk_drag>=0){int id=st->desk_drag,t=C710DeskTarget(st,x,y,id),top,bot;st->desk_drag=-1;C710DeskBounds(st,&top,&bot);if(t!=st->desk_pos[id]&&(t>=0||(x>=0&&x<320&&y>=0&&y<240&&(y<top||y>=bot)))){int old[11];memcpy(old,st->desk_pos,sizeof(old));if(!C710DeskPlace(st->desk_pos,id,t)){MessageBox(hwnd,_T("No room here. Try another grid cell."),_T("Desktop"),MB_OK);}else if(!C710DeskSave(st)){memcpy(st->desk_pos,old,sizeof(old));MessageBox(hwnd,_T("Could not save arrangement."),_T("Desktop"),MB_OK);}}if(GetCapture()==hwnd)ReleaseCapture();InvalidateRect(hwnd,NULL,FALSE);return 0;}
            if (GetCapture() == hwnd) ReleaseCapture();
            bar_h = ClampTaskbarHeight(st->taskbar_height);
            if(st->caption_click){st->caption_click=0;return 0;}
            was_start_pressed = st->start_pressed;
            st->start_pressed = 0;

            if (st->dragging_win) {
                st->dragging_win = 0;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }

            if(st->active_theme==THEME_XP&&!st->desk_edit&&!st->task_overflow&&StartHit(st,x,y,bar_h)){
                if(st->active_modal!=MODAL_NONE&&!st->win_minimized){
                    st->win_minimized=1;
                    SyncHomeTimer(st,hwnd);
                }
                st->tray_open=st->desk_items_open=st->submenu_open=0;
                st->menu_open=!st->menu_open;
                st->selected_index=0;
                if(st->menu_open)ThemeSound(st,_T("Sounds\\menu.wav"));
                InvalidateRect(hwnd,NULL,FALSE);
                return 0;
            }
            if(C710DesktopClick(st,hwnd,x,y,bar_h)){return 0;}

            if (st->active_modal != MODAL_NONE && !st->win_minimized) {
                RECT r = st->win_rect;
                int title_h = (st->ui_scale_pct > 100) ? 18 : 16;
                int body_top = r.top + title_h;

                if (x < r.left || x > r.right || y < r.top || y > r.bottom) {
                    st->active_modal = MODAL_NONE;FreeBrowser(st);SyncHomeTimer(st,hwnd);
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }

                if (st->active_modal == MODAL_THEME_PICKER) {
                    int row_h=(r.bottom-body_top-28)/6,idx;
                    if(y>=r.bottom-22){if(x<(r.left+r.right)/2){if(st->modal_scroll>=6)st->modal_scroll-=6;}else if(st->modal_scroll+6<C710ThemeCount(st))st->modal_scroll+=6;InvalidateRect(hwnd,NULL,FALSE);return 0;}
                    idx=st->modal_scroll+(y-body_top-4)/row_h;
                    if(y>=body_top+4&&y<body_top+4+6*row_h&&idx<C710ThemeCount(st)){st->selected_index=idx;ActivateSelection(st,hwnd);}
                    return 0;
                }

                if(st->active_modal==MODAL_FILE_BROWSER) {
                    int left=r.left,right=r.right,bottom=r.bottom,rows=BrowserRows(body_top,bottom),i;
                    if(y>=body_top+2 && y<body_top+22) {i=(x-left)*5/(right-left);if(i==0)ScanBrowser(st,st->base_dir);else if(i==1)ScanBrowser(st,_T("\\Storage Card"));else if(i==2)ScanBrowser(st,_T("\\My Flash Disk"));else if(i==3)ScanBrowser(st,c710Inbox);else if(i==4)BrowserParent(st);}
                    else if(y>=bottom-22 && y<bottom) {i=(x-left)*3/(right-left);if(i==0){st->modal_scroll-=rows;if(st->modal_scroll<0)st->modal_scroll=0;}else if(i==2&&st->modal_scroll+rows<st->browser_count)st->modal_scroll+=rows;else if(i==1)ScanBrowser(st,st->browser_dir);}
                    else if(y>=body_top+40 && y<body_top+40+rows*20) {i=st->modal_scroll+(y-body_top-40)/20;if(i<st->browser_count) {TCHAR path[MAX_PATH];BrowserEntry *e=&st->browser_entries[i];if(JoinPath(st->browser_dir,e->name,path,MAX_PATH)) {if(e->directory)ScanBrowser(st,path);else {size_t n=_tcslen(path);if(n>=4&&!_tcsicmp(path+n-4,_T(".exe"))){
                        if(_tcsnicmp(path,c710Inbox,_tcslen(c710Inbox)) ||
                           MessageBox(hwnd,e->name,_T("Run received program?"),MB_YESNO|MB_ICONQUESTION)==IDYES)
                            LaunchExternalProgram(st,hwnd,path);
                    }else MessageBox(hwnd,e->name,_T("File (only EXE can launch)"),MB_OK);}}}}
                    InvalidateRect(hwnd,NULL,FALSE);return 0;
                }
                if(st->active_modal==MODAL_SYS_STATUS) {
                    int row=(y-body_top-36)/25,col=x<(r.left+r.right)/2?0:1;
                    if(y>=body_top+36 && y<body_top+111) {int i=row*2+col;if(row==2)i=4;
                        if(i==0)LaunchExternalProgram(st,hwnd,_T("Utilities\\ITaskMgr.exe"));
                        else if(i==1)LaunchFallback(st,hwnd,_T("Utilities\\SysInfo Retriever.exe"),_T("Utilities\\ResInfo.exe"));
                        else if(i==2)LaunchExternalProgram(st,hwnd,_T("Utilities\\Regedit.exe"));
                        else if(i==3) {MessageBox(hwnd,C710SaveSnapshot(st)?_T("Saved theme_snapshot.bmp"):_T("Snapshot failed"),_T("Snapshot"),MB_OK);}
                        else if(i==4)OpenThemedModal(st,hwnd,MODAL_KEY_LEARN);
                    }return 0;
                }
                if(st->active_modal==MODAL_KEY_LEARN) {if(y>=body_top+78&&y<body_top+102){OpenThemedModal(st,hwnd,MODAL_SYS_STATUS);}return 0;}
                if(st->active_modal==MODAL_APP_DRAWER) {int step=(r.bottom-body_top-8)/4;int row=step>0?(y-body_top-4)/step:4;int i=row*2+(x>=(r.left+r.right)/2);if(y>=body_top+4&&row>=0&&row<4&&i<st->catalogs[st->active_theme].count){st->active_modal=MODAL_NONE;st->selected_index=i;ActivateSelection(st,hwnd);}return 0;}
                if (st->active_modal == MODAL_DISPLAY_SETTINGS) {
                    int offset=y-body_top-6;
                    if(offset>=0 && offset<72 && offset%24<20 && x>=r.left+6 && x<r.right-6) {
                        C710SetPreset(st,24+3*(offset/24));
                        st->preset_override=1;
                        st->task_overflow=0;
                        OpenThemedModal(st,hwnd,MODAL_DISPLAY_SETTINGS);
                    } else if(y>=body_top+76&&y<body_top+93) {OpenThemedModal(st,hwnd,x<(r.left+r.right)/2?MODAL_THEME_PICKER:MODAL_KEY_LEARN);return 0;
                    } else if(y>=body_top+94 && y<body_top+114) {
                        int dir=x<r.left+65?-1:(x>=r.right-65?1:0);
                        if(dir && CycleWallpaper(st,dir)) SaveSettingsToIni(st);
                    } else if(y>=body_top+116 && y<body_top+136) {
                        st->quality_level=(st->quality_level+1)%3;
                        KillTimer(hwnd,TIMER_ANIM_ID); SetTimer(hwnd,TIMER_ANIM_ID,anim_ms[st->quality_level],NULL); SaveSettingsToIni(st);
                    } else if (y >= body_top + 138 && y <= body_top + 158) {
                        int saved;
                        if(x>=(r.left+r.right)/2) {HhOpen(st,hwnd,HH_LIGHT);return 0;}
                        saved=SaveSettingsToIni(st);
                        if(!saved)MessageBox(hwnd,_T("Settings could not be saved to storage."),_T("Save failed"),MB_OK);
                        _tcsncpy(st->last_status, saved?_T("Saved to INI"):_T("Save failed"), 127);
                        st->active_modal = MODAL_NONE;
                    }
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }

                return 0;
            }

            if(st->desk_edit){InvalidateRect(hwnd,NULL,FALSE);return 0;}
            if ((was_start_pressed && st->active_theme!=THEME_XP) ||
                StartHit(st, x, y, bar_h)) {
                st->menu_open = !st->menu_open;
                if(st->menu_open) ThemeSound(st,_T("Sounds\\menu.wav"));
                if (!st->menu_open) st->submenu_open = 0;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }

            if(st->menu_open && st->active_theme==THEME_XP){
                XpMenuClick(st,hwnd,x,y);
                return 0;
            }
            if (st->menu_open) {
                LauncherEntry *items = st->catalogs[st->active_theme].items;
                int count = st->catalogs[st->active_theme].count;
                int row_h = StartMenuRowHeight(st);
                int header_h = StartMenuHeaderHeight(st);
                int menu_w = (st->ui_scale_pct > 100) ? 152 : 132;
                int menu_h;
                int menu_bottom_y = (st->active_theme == THEME_WIN8) ? (SCREEN_H - 4) : (SCREEN_H - bar_h);
                int menu_y;

                if (count > MAX_ITEMS) count = MAX_ITEMS;
                menu_h = count * row_h + 6 + header_h + 24;
                menu_y = menu_bottom_y - menu_h - 1;
                if (menu_y < 2) menu_y = 2;


                if(st->active_theme==THEME_SIMS && header_h && x>=7 && x<39 && y>=menu_y+3 && y<menu_y+35) {
                    if(CycleAvatar(st,1)) { SaveSettingsToIni(st); ThemeSound(st,_T("Sounds\\click.wav")); }
                    InvalidateRect(hwnd,NULL,FALSE); return 0;
                }
                if(st->active_theme==THEME_SIMS && header_h && x>=43 && x<3+menu_w-4 && y>=menu_y+27 && y<menu_y+43) {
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

                if(x>=5&&x<3+menu_w-2&&y>=menu_y+header_h+count*row_h+4&&y<menu_y+header_h+count*row_h+24) {int a=(x-5)*3/(menu_w-4);if(a<3)PowerAction(st,hwnd,a);return 0;}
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
                    if(st->desk_custom&&st->desk_pos[i]<0)continue;
                    GetDesktopIconRect(st,i,&cell,&ic);
                    if (x>=cell.left&&x<cell.right&&y>=cell.top&&y<cell.bottom) {
                        st->selected_index = i;
                        ActivateSelection(st, hwnd);
                        return 0;
                    }
                }
            }
            break;
        }

        case WM_CANCELMODE:
            if(st){st->desk_drag=-1;st->dragging_win=0;if(GetCapture()==hwnd)ReleaseCapture();InvalidateRect(hwnd,NULL,FALSE);}break;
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
            KillTimer(hwnd, TIMER_ANIM_ID);KillTimer(hwnd,TIMER_HOME_ID);
            if (st) {
                if(st->audio_lib)FreeLibrary(st->audio_lib);
                FreeBrowser(st);if(st->home_event_handle)CloseHandle(st->home_event_handle);
                StopThemeSound(st);
                FreeThemeBitmaps(st);
                FreeCachedFonts(st);
                ReleaseDynamicApis(&st->api);
                while(st->task_count)C710RemoveTask(st,st->task_count-1);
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
#ifndef _WIN32_WCE
    if(!strcmp(lpCmdLine,"--preview desktop"))c710_preview_mode=1;
    else if(!strcmp(lpCmdLine,"--preview menu"))c710_preview_mode=2;
    else if(!strcmp(lpCmdLine,"--preview window"))c710_preview_mode=3;
    else if(!strcmp(lpCmdLine,"--preview tray"))c710_preview_mode=4;
#endif

    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = C710WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);

    if (!RegisterClass(&wc)) return 1;

    hwnd = CreateWindowEx(
        0, CLASS_NAME, _T("C710 Multi-Theme Launcher"),
#ifndef _WIN32_WCE
        (c710_preview_mode?0:WS_VISIBLE)|WS_POPUP,0,0,SCREEN_W,SCREEN_H,
#else
        WS_VISIBLE | WS_POPUP, 0, 0, SCREEN_W, SCREEN_H,
#endif
        NULL, NULL, hInstance, NULL
    );
    if (!hwnd) return 1;

#ifndef _WIN32_WCE
    if(c710_preview_mode){LauncherState *st=(LauncherState*)GetWindowLongPtr(hwnd,GWLP_USERDATA);RECT r={0,0,SCREEN_W,SCREEN_H};HDC dc=GetDC(hwnd);int ok;
        if(!st||!dc){DestroyWindow(hwnd);return 2;}st->selected_index=0;
        if(c710_preview_mode==2)st->menu_open=1;
        else if(c710_preview_mode==3)OpenThemedModal(st,hwnd,MODAL_DISPLAY_SETTINGS);
        else if(c710_preview_mode==4)st->tray_open=1;
        RenderFrame(st,dc,&r);ok=C710SaveSnapshot(st);ReleaseDC(hwnd,dc);DestroyWindow(hwnd);return ok?0:3;
    }
#endif
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    while (GetMessage(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}