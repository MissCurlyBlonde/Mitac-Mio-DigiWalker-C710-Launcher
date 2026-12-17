/* Widgets, tray, and taskbar share the same paint/hit geometry. */
static void C710FlatRect(HDC dc,int x,int y,int w,int h,COLORREF c){RECT r={x,y,x+w,y+h};HBRUSH b=CreateSolidBrush(c);if(b){FillRect(dc,&r,b);DeleteObject(b);}}
static void C710DrawWidgets(LauncherState *st,HDC hdc){
    int i,k=0,y=st->active_theme==THEME_WIN8?st->taskbar_height+5:5;
    int mask=st->widget_mask;TCHAR line[48];SYSTEMTIME tm;MEMORYSTATUS ms;
    if(st->active_theme==THEME_WIN8&&st->icon_size!=48)return;
    if(!mask)return;
    SelectObject(hdc,st->hUiFont);SetBkMode(hdc,TRANSPARENT);
    for(i=0;i<3;i++)if(mask&(1<<i)){
        int top=y+k++*61;
        if(!DrawBitmapSkin(hdc,st,st->widget_panel,218,top,98,56,0))C710FlatRect(hdc,218,top,98,56,st->widget_background);
        SetTextColor(hdc,st->widget_text);
        if(i==0){GetLocalTime(&tm);DrawEllipsizedText(hdc,224,top+5,86,_T("Calendar"));_sntprintf(line,47,_T("%02d/%02d/%04d"),tm.wDay,tm.wMonth,tm.wYear);DrawEllipsizedText(hdc,224,top+22,86,line);}
        else if(i==1){ZeroMemory(&ms,sizeof(ms));ms.dwLength=sizeof(ms);GlobalMemoryStatus(&ms);DrawEllipsizedText(hdc,224,top+5,86,_T("Memory"));_sntprintf(line,47,_T("%lu MB free"),(unsigned long)(ms.dwAvailPhys/1048576));DrawEllipsizedText(hdc,224,top+22,86,line);}
        else {DrawEllipsizedText(hdc,224,top+5,86,_T("Workspace"));_sntprintf(line,47,_T("%d running"),st->task_count);DrawEllipsizedText(hdc,224,top+22,86,line);}
    }
}
static int C710BarY(LauncherState *st,int h){return st->active_theme==THEME_WIN8?0:SCREEN_H-h;}
static int C710TrayX(LauncherState *st){return SCREEN_W-((st->ui_scale_pct>100)?92:78)-2;}
static int C710TaskSlots(LauncherState *st){return (C710TrayX(st)-70-20)/25;}
static int C710TaskTotal(LauncherState *st){return st->task_count+(st->active_modal!=MODAL_NONE&&st->win_minimized?1:0);}
static void C710DrawTasks(LauncherState *st,HDC hdc){int total=C710TaskTotal(st),i,slots=C710TaskSlots(st),bar_h=ClampTaskbarHeight(st->taskbar_height),y=C710BarY(st,bar_h),isz=bar_h-6;
    if(!total)return;if(st->task_page>=total)st->task_page=0;if(isz>20)isz=20;
    for(i=0;i<slots&&st->task_page+i<total;i++){
        int idx=st->task_page+i,x=70+i*25,j,match=-1;RECT r={x,y+1,x+24,y+bar_h-1};
        DrawSkinOrGradientButton(hdc,st,st->task_button?st->task_button:st->skin.hBtnNormal,r,_T(""),0,RGB(95,140,200),RGB(45,82,145),RGB(28,60,106),RGB(255,255,255));
        if(idx<st->task_count){const TCHAR *n=C710BaseName(st->tasks[idx].path);for(j=0;j<st->catalogs[st->active_theme].count&&j<MAX_ITEMS;j++)if(!_tcsicmp(n,C710BaseName(st->catalogs[st->active_theme].items[j].target_path))){match=j;break;}}
        else match=7;
        if(match>=0)DrawItemIcon(hdc,st,match,x+(24-isz)/2,y+(bar_h-isz)/2,isz,RGB(44,120,190));
        else {TCHAR label[3];label[0]=C710BaseName(st->tasks[idx].path)[0];label[1]=0;SetTextColor(hdc,RGB(255,255,255));DrawEllipsizedText(hdc,x+7,y+(bar_h-11)/2,15,label);}
    }
    if(total>slots){RECT r={C710TrayX(st)-20,y+1,C710TrayX(st)-1,y+bar_h-1};CompactButton(hdc,st,r,_T(">"));}
}
static RECT C710TrayRect(LauncherState *st){int h=ClampTaskbarHeight(st->taskbar_height),y=st->active_theme==THEME_WIN8?h+1:SCREEN_H-h-140;RECT r={166,y,318,y+139};return r;}
static void C710DrawTrayPopup(LauncherState *st,HDC hdc){RECT r=C710TrayRect(st);TCHAR bat[16],line[48];SYSTEMTIME tm;
    if(!DrawBitmapSkin(hdc,st,st->tray_panel,r.left,r.top,r.right-r.left,r.bottom-r.top,0))C710FlatRect(hdc,r.left,r.top,r.right-r.left,r.bottom-r.top,RGB(30,40,56));
    SelectObject(hdc,st->hUiFont);SetBkMode(hdc,TRANSPARENT);SetTextColor(hdc,st->tray_text_set?st->tray_text:RGB(255,255,255));QueryBatteryPercentString(bat,16);GetLocalTime(&tm);
    _sntprintf(line,47,_T("Battery: %s"),bat);DrawEllipsizedText(hdc,r.left+7,r.top+6,138,line);
    DrawEllipsizedText(hdc,r.left+7,r.top+20,138,_T("USB: not reported"));
    _sntprintf(line,47,_T("%02d/%02d/%04d"),tm.wDay,tm.wMonth,tm.wYear);DrawEllipsizedText(hdc,r.left+7,r.top+34,138,line);
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+51,22,0,2),_T("Volume"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+51,22,1,2),st->muted?_T("Unmute"):_T("Mute"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+77,22,0,1),_T("Task Manager"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+103,22,0,1),_T("System & Power"));
}
/* Snapshot exact launcher framebuffer (not an external program screen). */
static int C710SaveSnapshot(LauncherState *st){unsigned char header[54];DWORD written;HANDLE f;TCHAR p[MAX_PATH];int y,x;unsigned char row[SCREEN_W*3];
    if(!st->back_pixels||!PersistentPath(st,_T("theme_snapshot.bmp"),p,MAX_PATH))return 0;
#ifndef _WIN32_WCE
    GdiFlush();
#endif
    ZeroMemory(header,sizeof(header));header[0]='B';header[1]='M';
    {DWORD v=54+SCREEN_W*SCREEN_H*3;memcpy(header+2,&v,4);v=54;memcpy(header+10,&v,4);v=40;memcpy(header+14,&v,4);v=SCREEN_W;memcpy(header+18,&v,4);v=SCREEN_H;memcpy(header+22,&v,4);v=SCREEN_W*SCREEN_H*3;memcpy(header+34,&v,4);}header[26]=1;header[28]=24;
    f=CreateFile(p,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);if(f==INVALID_HANDLE_VALUE)return 0;
    if(!WriteFile(f,header,54,&written,NULL)||written!=54){CloseHandle(f);DeleteFile(p);return 0;}
    for(y=0;y<SCREEN_H;y++){unsigned short *s=(unsigned short*)st->back_pixels+y*SCREEN_W;for(x=0;x<SCREEN_W;x++){unsigned v=s[x],r=v>>11,g=(v>>5)&63,b=v&31;row[x*3]=(b<<3)|(b>>2);row[x*3+1]=(g<<2)|(g>>4);row[x*3+2]=(r<<3)|(r>>2);}if(!WriteFile(f,row,sizeof(row),&written,NULL)||written!=sizeof(row)){CloseHandle(f);DeleteFile(p);return 0;}}
    CloseHandle(f);return 1;
}
static int C710DesktopClick(LauncherState *st,HWND hwnd,int x,int y,int h){int by=C710BarY(st,h),tx=C710TrayX(st),total=C710TaskTotal(st),slots=C710TaskSlots(st);
    if(y>=by&&y<by+h&&x>=tx){if(st->active_modal!=MODAL_NONE&&!st->win_minimized){st->active_modal=MODAL_NONE;FreeBrowser(st);}st->tray_open=!st->tray_open;st->menu_open=st->submenu_open=0;InvalidateRect(hwnd,NULL,FALSE);return 1;}
    if(st->tray_open){RECT r=C710TrayRect(st);st->tray_open=0;
        if(x>=r.left&&x<r.right&&y>=r.top&&y<r.bottom){if(y>=r.top+51&&y<r.top+73){if(x<(r.left+r.right)/2)LaunchExternalProgram(st,hwnd,_T("Utilities\\VolumeCtrl.exe"));else ToggleMute(st,hwnd);}
          else if(y>=r.top+77&&y<r.top+99)LaunchExternalProgram(st,hwnd,_T("Utilities\\ITaskMgr.exe"));
          else if(y>=r.top+103&&y<r.top+125)OpenThemedModal(st,hwnd,MODAL_SYS_STATUS);}
        InvalidateRect(hwnd,NULL,FALSE);return 1;
    }
    if(y>=by&&y<by+h&&x>=70&&x<tx&&total){int i;
        if(total>slots&&x>=tx-20){st->task_page=(st->task_page+slots)%total;InvalidateRect(hwnd,NULL,FALSE);return 1;}
        i=st->task_page+(x-70)/25;if(i<total&&(x-70)/25<slots){if(i<st->task_count)C710RestoreTask(st,hwnd,i);else {st->win_minimized=0;SyncHomeTimer(st,hwnd);InvalidateRect(hwnd,NULL,FALSE);}}return 1;
    }
    return 0;
}
