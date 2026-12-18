/* Theme manifest and bounded discovery. Included after INI helpers. */
static int C710ValidThemeId(const TCHAR *n){size_t i,len=_tcslen(n);if(!len||len>47)return 0;for(i=0;i<len;i++){TCHAR c=n[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c==' '))return 0;}return n[0]!=' '&&n[len-1]!=' ';}
#include "C710_ArrangeDevice.h"
static int C710ManifestPath(LauncherState *st,const TCHAR *id,TCHAR *out){TCHAR dir[MAX_PATH],rel[MAX_PATH];int i;if(!C710ValidThemeId(id)||!JoinPath(_T("Themes"),id,dir,MAX_PATH)||!JoinPath(dir,_T("theme.ini"),rel,MAX_PATH))return 0;for(i=0;i<ROOT_COUNT;i++)if(JoinPath(SkinRootAt(st,i),rel,out,MAX_PATH)&&FileExistsT(out))return 1;return 0;}
static int C710ReadTheme(LauncherState *st,const TCHAR *id,C710ThemeInfo *info,int apply){
    TCHAR path[MAX_PATH];HANDLE f;DWORD got,size;char buf[4097],*line,*end,*eq;int valid=0;ThemeId layout=THEME_XP;
    if(!C710ManifestPath(st,id,path))return 0;
    f=CreateFile(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);if(f==INVALID_HANDLE_VALUE)return 0;
    size=GetFileSize(f,NULL);if(size>4096||!ReadFile(f,buf,size,&got,NULL)||got!=size){CloseHandle(f);return 0;}CloseHandle(f);buf[size]=0;
    if(info){ZeroMemory(info,sizeof(*info));_tcscpy(info->id,id);_tcscpy(info->name,id);}
    if(apply){st->widget_mask=0;st->show_date=0;st->desktop_text=RGB(255,255,255);st->widget_text=RGB(255,255,255);st->widget_background=RGB(30,40,56);st->tray_text_set=0;st->menu_text_set=0;st->selection_set=0;}
    for(line=buf;line&&*line;line=end){char *k,*v;end=strchr(line,'\n');if(end)*end++=0;k=TrimAsciiInPlace(line);if(!*k||*k==';'||*k=='#'||*k=='[')continue;eq=strchr(k,'=');if(!eq)continue;*eq=0;k=TrimAsciiInPlace(k);v=TrimAsciiInPlace(eq+1);ToLowerAsciiInPlace(k);
        if(!strcmp(k,"layout")){ThemeId t;if(ParseThemeNameAscii(v,&t)){layout=t;valid=1;}}
        else if(info&&!strcmp(k,"name")&&*v)CopyAsciiToTChar(info->name,48,v);
        if(apply){COLORREF c;int n=atoi(v);
            if(!strcmp(k,"widgets"))st->widget_mask=n&7;
            else if(!strcmp(k,"date"))st->show_date=n!=0;
            else if(!strcmp(k,"taskbar_height")&&n>0)st->taskbar_height=ClampTaskbarHeight(n);
            else if(!strcmp(k,"icon_size")&&n>0)st->icon_size=ClampIconSize(n);
            else if(!strcmp(k,"ui_scale")&&n>0)st->ui_scale_pct=ClampUiScale(n);
            else if(!strcmp(k,"desktop_text")&&ParseColorAscii(v,&c))st->desktop_text=c;
            else if(!strcmp(k,"widget_text")&&ParseColorAscii(v,&c))st->widget_text=c;
            else if(!strcmp(k,"widget_background")&&ParseColorAscii(v,&c))st->widget_background=c;
            else if(!strcmp(k,"tray_text")&&ParseColorAscii(v,&c)){st->tray_text=c;st->tray_text_set=1;}
            else if(!strcmp(k,"menu_text")&&ParseColorAscii(v,&c)){st->menu_text=c;st->menu_text_set=1;}
            else if(!strcmp(k,"selection")&&ParseColorAscii(v,&c)){st->selection=c;st->selection_set=1;}
            else if(!strcmp(k,"desktop_positions")&&C710DeskReadPositions(v,st->desk_pos))st->desk_custom=1;
            else {static const char *roles[]={"button_text","pressed_text","title_text","window_text","selected_text","start_text","desktop_text","menu_text","tray_text","widget_text"};int j;for(j=0;j<10;j++)if(!strcmp(k,roles[j])){if(ParseColorAscii(v,&c)){st->text_colors[j]=c;st->text_set[j]=1;}else if(!strcmp(v,"auto"))st->text_set[j]=2;}}
        }
    }
    if(info)info->layout=layout;return valid;
}
static void C710ThemeOptions(LauncherState *st){C710ThemeInfo info;st->desk_custom=st->desk_edit=st->desk_focus=st->desk_items_open=0;st->desk_drag=st->desk_target=-1;ZeroMemory(st->text_set,sizeof(st->text_set));st->widget_mask=0;st->show_date=0;st->desktop_text=st->widget_text=RGB(255,255,255);st->widget_background=RGB(30,40,56);st->tray_text_set=st->menu_text_set=st->selection_set=0;
    C710ReadTheme(st,st->custom_theme[0]?st->custom_theme:GetThemeFolderName(st->active_theme),&info,1);
    if(!st->desk_custom)C710DeskDefaults(st->desk_pos,st->widget_mask);
    C710DeskLoadLocal(st);
    if(st->desk_custom){int j;st->widget_mask=0;for(j=0;j<3;j++)if(st->desk_pos[j+8]>=0)st->widget_mask|=1<<j;}
    /* Metro tile geometry has no reserved widget column. */
    if(!st->desk_custom&&st->active_theme==THEME_WIN8&&st->icon_size!=48)st->widget_mask=0;
}
static void C710DiscoverThemes(LauncherState *st){int i,j;TCHAR dir[MAX_PATH];WIN32_FIND_DATA fd;HANDLE h;st->custom_count=0;
    for(i=0;i<ROOT_COUNT&&st->custom_count<64;i++){
        if(!JoinPath(SkinRootAt(st,i),_T("Themes\\*"),dir,MAX_PATH))continue;h=FindFirstFile(dir,&fd);if(h==INVALID_HANDLE_VALUE)continue;
        do{C710ThemeInfo info;int duplicate=0;if(!(fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||!C710ValidThemeId(fd.cFileName))continue;
           for(j=0;j<THEME_COUNT;j++)if(!_tcsicmp(GetThemeFolderName((ThemeId)j),fd.cFileName))duplicate=1;
           for(j=0;j<st->custom_count;j++)if(!_tcsicmp(st->custom_list[j].id,fd.cFileName))duplicate=1;
           if(!duplicate&&C710ReadTheme(st,fd.cFileName,&info,0))st->custom_list[st->custom_count++]=info;
        }while(st->custom_count<64&&FindNextFile(h,&fd));FindClose(h);
    }
}
static int C710CurrentThemeIndex(LauncherState *st){int i;for(i=0;i<st->custom_count;i++)if(!_tcsicmp(st->custom_theme,st->custom_list[i].id))return i+THEME_COUNT;return st->active_theme;}
static int C710ThemeCount(LauncherState *st){return THEME_COUNT+st->custom_count;}
static const TCHAR *C710ThemeLabel(LauncherState *st,int n){return n<THEME_COUNT?GetThemeDisplayName((ThemeId)n):st->custom_list[n-THEME_COUNT].name;}
static void C710ChooseTheme(LauncherState *st,int n){if(n<0||n>=C710ThemeCount(st))return;FreeThemeBitmaps(st);st->custom_theme[0]=0;if(n<THEME_COUNT)st->active_theme=(ThemeId)n;else {C710ThemeInfo *i=&st->custom_list[n-THEME_COUNT];st->active_theme=i->layout;_tcscpy(st->custom_theme,i->id);_tcscpy(st->wallpaper[st->active_theme],_T("wallpaper.bmp"));}C710ThemeOptions(st);}
