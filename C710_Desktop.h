/* Widgets, tray, and taskbar share the same paint/hit geometry. */
static void C710FlatRect(HDC dc,int x,int y,int w,int h,COLORREF c){RECT r={x,y,x+w,y+h};HBRUSH b=CreateSolidBrush(c);if(b){FillRect(dc,&r,b);DeleteObject(b);}}
static void C710DrawWidgets(LauncherState *st,HDC hdc){
    int i,k=0,y=st->active_theme==THEME_WIN8?st->taskbar_height+5:5;
    int mask=st->widget_mask;TCHAR line[48];SYSTEMTIME tm;MEMORYSTATUS ms;
    if(!st->desk_custom&&st->active_theme==THEME_WIN8&&st->icon_size!=48)return;
    if(!st->desk_custom&&!mask)return;
    SelectObject(hdc,st->hUiFont);SetBkMode(hdc,TRANSPARENT);
    for(i=0;i<3;i++)if(st->desk_custom?st->desk_pos[i+8]>=0:(mask&(1<<i))){
        int top=y+k++*61,x=218,w=98,h=56;
        if(st->desk_custom){int t,b,r[4];C710DeskBounds(st,&t,&b);C710DeskRect(i+8,st->desk_pos[i+8],t,b,r);x=r[0];top=r[1];w=r[2]-r[0];h=r[3]-r[1];}
        if(!DrawBitmapSkin(hdc,st,st->widget_panel,x,top,w,h,0))C710FlatRect(hdc,x,top,w,h,st->widget_background);
        {RECT tr={x+6,top+5,x+w-6,top+35};SetTextColor(hdc,C710Text(st,hdc,9,tr,st->widget_text));}
        if(i==0){GetLocalTime(&tm);DrawEllipsizedText(hdc,x+6,top+5,w-12,_T("Calendar"));_sntprintf(line,47,_T("%02d/%02d/%04d"),tm.wDay,tm.wMonth,tm.wYear);DrawEllipsizedText(hdc,x+6,top+22,w-12,line);}
        else if(i==1){ZeroMemory(&ms,sizeof(ms));ms.dwLength=sizeof(ms);GlobalMemoryStatus(&ms);DrawEllipsizedText(hdc,x+6,top+5,w-12,_T("Memory"));_sntprintf(line,47,_T("%lu MB free"),(unsigned long)(ms.dwAvailPhys/1048576));DrawEllipsizedText(hdc,x+6,top+22,w-12,line);}
        else {DrawEllipsizedText(hdc,x+6,top+5,w-12,_T("Workspace"));_sntprintf(line,47,_T("%d running"),st->task_count);DrawEllipsizedText(hdc,x+6,top+22,w-12,line);}
    }
}
static int C710BarY(LauncherState *st,int h){return st->active_theme==THEME_WIN8?0:SCREEN_H-h;}
static int C710TrayX(LauncherState *st){return SCREEN_W-((st->ui_scale_pct>100)?92:78)-2;}
static int C710TaskSlots(LauncherState *st){return (C710TrayX(st)-70-20)/25;}
static int C710TaskTotal(LauncherState *st){return st->task_count+(st->active_modal!=MODAL_NONE&&st->win_minimized?1:0);}
static void C710DrawTasks(LauncherState *st,HDC hdc){int total=C710TaskTotal(st),i,slots=C710TaskSlots(st),bar_h=ClampTaskbarHeight(st->taskbar_height),y=C710BarY(st,bar_h),isz=bar_h-6;
    if(!total||st->desk_edit)return;if(st->task_page>=total)st->task_page=0;if(isz>20)isz=20;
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
static RECT C710TrayRect(LauncherState *st){int h=ClampTaskbarHeight(st->taskbar_height),y=st->active_theme==THEME_WIN8?h+1:SCREEN_H-h-192;RECT r={166,y,318,y+191};return r;}
static RECT C710ItemsRect(RECT r,int i){return SplitRect(r.left+4,r.right-4,r.top+22+(i/2)*23,21,i%2,2);}
static void C710DrawTrayPopup(LauncherState *st,HDC hdc){RECT r=C710TrayRect(st);TCHAR bat[16],line[48];SYSTEMTIME tm;
    if(!DrawBitmapSkin(hdc,st,st->tray_panel,r.left,r.top,r.right-r.left,r.bottom-r.top,0))C710FlatRect(hdc,r.left,r.top,r.right-r.left,r.bottom-r.top,RGB(30,40,56));
    SelectObject(hdc,st->hUiFont);SetBkMode(hdc,TRANSPARENT);{RECT tr={r.left+7,r.top+6,r.right-7,r.top+48};SetTextColor(hdc,C710Text(st,hdc,8,tr,st->tray_text_set?st->tray_text:RGB(255,255,255)));}QueryBatteryPercentString(bat,16);GetLocalTime(&tm);
    if(st->desk_items_open){int i;const TCHAR *widgets[]={_T("Calendar"),_T("Memory"),_T("Workspace")};
        DrawEllipsizedText(hdc,r.left+7,r.top+5,138,_T("Desktop items (+ shown)"));
        for(i=0;i<11;i++){const TCHAR *label=i<8?st->catalogs[st->active_theme].items[i].label:widgets[i-8];_sntprintf(line,47,_T("%s %s"),st->desk_pos[i]>=0?_T("+"):_T("-"),label);line[47]=0;CompactButton(hdc,st,C710ItemsRect(r,i),line);}
        CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+163,22,0,2),_T("Reset grid"));
        CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+163,22,1,2),_T("Back"));return;
    }
    _sntprintf(line,47,_T("Battery: %s"),bat);DrawEllipsizedText(hdc,r.left+7,r.top+6,138,line);
    DrawEllipsizedText(hdc,r.left+7,r.top+20,138,_T("USB: not reported"));
    _sntprintf(line,47,_T("%02d/%02d/%04d"),tm.wDay,tm.wMonth,tm.wYear);DrawEllipsizedText(hdc,r.left+7,r.top+34,138,line);
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+51,22,0,2),_T("Volume"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+51,22,1,2),st->muted?_T("Unmute"):_T("Mute"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+77,22,0,1),_T("Task Manager"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+103,22,0,1),_T("System & Power"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+129,22,0,2),st->desk_edit?_T("Finish"):_T("Arrange"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+129,22,1,2),_T("Items..."));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+155,22,0,2),_T("Hide icons"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+155,22,1,2),_T("Show icons"));
}
static void C710DrawArrange(LauncherState *st,HDC dc){int t,b,i,r[4];HPEN pen;HGDIOBJ op,ob;if(!st->desk_edit)return;C710DeskBounds(st,&t,&b);pen=CreatePen(PS_SOLID,1,RGB(180,230,240));if(pen){op=SelectObject(dc,pen);ob=SelectObject(dc,GetStockObject(NULL_BRUSH));for(i=0;i<15;i++){C710DeskRect(0,i,t,b,r);Rectangle(dc,r[0],r[1],r[2],r[3]);}SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(pen);}if(st->desk_drag>=0&&st->desk_target>=0){C710DeskRect(st->desk_drag,st->desk_target,t,b,r);DrawBevelFrame(dc,r[0],r[1],r[2]-r[0],r[3]-r[1],RGB(255,230,80),RGB(255,230,80),0);}
    C710FlatRect(dc,70,C710BarY(st,st->taskbar_height)+1,C710TrayX(st)-72,st->taskbar_height-2,RGB(24,38,51));SelectObject(dc,st->hUiFont);SetTextColor(dc,RGB(255,255,255));SetBkMode(dc,TRANSPARENT);DrawEllipsizedText(dc,74,C710BarY(st,st->taskbar_height)+(st->taskbar_height-11)/2,C710TrayX(st)-78,_T("Drag / tray: Finish"));}
static void C710DeskSetVisible(LauncherState *st,HWND hwnd,int show){int old[11],was=st->desk_custom,i;memcpy(old,st->desk_pos,sizeof(old));st->desk_custom=1;for(i=0;i<8;i++){if(!show)st->desk_pos[i]=-1;else if(st->desk_pos[i]<0)st->desk_pos[i]=i;}if(!C710DeskPlace(st->desk_pos,-1,-1)||!C710DeskSave(st)){memcpy(st->desk_pos,old,sizeof(old));st->desk_custom=was;MessageBox(hwnd,_T("Could not save arrangement."),_T("Desktop"),MB_OK);}}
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
    if(y>=by&&y<by+h&&x>=tx){if(st->active_modal!=MODAL_NONE&&!st->win_minimized){st->active_modal=MODAL_NONE;FreeBrowser(st);}st->tray_open=!st->tray_open;st->desk_items_open=0;st->menu_open=st->submenu_open=0;InvalidateRect(hwnd,NULL,FALSE);return 1;}
    if(st->tray_open){RECT r=C710TrayRect(st);st->tray_open=0;
        if(st->desk_items_open){int i,old[11],q[11],was=st->desk_custom,change=0;st->desk_items_open=0;
            if(x>=r.left&&x<r.right&&y>=r.top&&y<r.bottom){st->tray_open=1;st->desk_items_open=1;memcpy(old,st->desk_pos,sizeof(old));memcpy(q,old,sizeof(q));
                for(i=0;i<11;i++){RECT z=C710ItemsRect(r,i);if(x>=z.left&&x<z.right&&y>=z.top&&y<z.bottom){int target=q[i]>=0?-1:(i<8?i:3+5*(i-8));change=C710DeskPlace(q,i,target)?1:-1;break;}}
                if(y>=r.top+163&&y<r.top+185){if(x>=(r.left+r.right)/2)st->desk_items_open=0;else {for(i=0;i<11;i++)q[i]=old[i]<0?-1:(i<8?i:3+5*(i-8));change=C710DeskPlace(q,-1,-1)?1:-1;}}
                if(change==1){st->desk_custom=1;memcpy(st->desk_pos,q,sizeof(q));if(!C710DeskSave(st)){st->desk_custom=was;memcpy(st->desk_pos,old,sizeof(old));MessageBox(hwnd,_T("Could not save arrangement."),_T("Desktop"),MB_OK);}}
                else if(change<0)MessageBox(hwnd,_T("No room for that item. Hide another first."),_T("Desktop"),MB_OK);
            }InvalidateRect(hwnd,NULL,FALSE);return 1;
        }
        if(x>=r.left&&x<r.right&&y>=r.top&&y<r.bottom){if(y>=r.top+51&&y<r.top+73){if(x<(r.left+r.right)/2)LaunchExternalProgram(st,hwnd,_T("Utilities\\VolumeCtrl.exe"));else ToggleMute(st,hwnd);}
          else if(y>=r.top+77&&y<r.top+99)LaunchExternalProgram(st,hwnd,_T("Utilities\\ITaskMgr.exe"));
          else if(y>=r.top+103&&y<r.top+125){st->desk_edit=0;OpenThemedModal(st,hwnd,MODAL_SYS_STATUS);}
          else if(y>=r.top+129&&y<r.top+151&&x>=(r.left+r.right)/2){st->tray_open=1;st->desk_items_open=1;}
          else if(y>=r.top+129&&y<r.top+151){st->desk_edit=!st->desk_edit;if(st->desk_edit){int was=st->desk_custom;st->desk_custom=1;st->desk_focus=0;st->desk_drag=-1;st->menu_open=st->submenu_open=0;if(!C710DeskSave(st)){st->desk_custom=was;st->desk_edit=0;MessageBox(hwnd,_T("Could not save arrangement."),_T("Desktop"),MB_OK);}}}
          else if(y>=r.top+155&&y<r.top+177)C710DeskSetVisible(st,hwnd,x>=(r.left+r.right)/2);}
        InvalidateRect(hwnd,NULL,FALSE);return 1;
    }
    if(!st->desk_edit&&y>=by&&y<by+h&&x>=70&&x<tx&&total){int i;
        if(total>slots&&x>=tx-20){st->task_page=(st->task_page+slots)%total;InvalidateRect(hwnd,NULL,FALSE);return 1;}
        i=st->task_page+(x-70)/25;if(i<total&&(x-70)/25<slots){if(i<st->task_count)C710RestoreTask(st,hwnd,i);else {st->win_minimized=0;SyncHomeTimer(st,hwnd);InvalidateRect(hwnd,NULL,FALSE);}}return 1;
    }
    return 0;
}
