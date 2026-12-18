/* Widgets, tray, and taskbar share the same paint/hit geometry. */
static void C710FlatRect(HDC dc,int x,int y,int w,int h,COLORREF c){RECT r={x,y,x+w,y+h};HBRUSH b=CreateSolidBrush(c);if(b){FillRect(dc,&r,b);DeleteObject(b);}}
static void C710DrawWidgets(LauncherState *st,HDC hdc){
    int i,t,b,r[4];
    TCHAR line[48];SYSTEMTIME tm;MEMORYSTATUS ms;
    if(!st->widget_mask)return;
    C710DeskBounds(st,&t,&b);
    SelectObject(hdc,st->hUiFont);SetBkMode(hdc,TRANSPARENT);
    for(i=0;i<3;i++)if(st->desk_pos[i+8]>=0){
        int top,x,w,h;
        C710DeskRect(i+8,st->desk_pos[i+8],t,b,r);
        x=r[0];top=r[1];w=r[2]-r[0];h=r[3]-r[1];
        if(!DrawBitmapSkin(hdc,st,st->widget_panel,x,top,w,h,0))C710FlatRect(hdc,x,top,w,h,st->widget_background);
        {RECT tr={x+6,top+5,x+w-6,top+35};SetTextColor(hdc,C710Text(st,hdc,9,tr,st->widget_text));}
        if(i==0){GetLocalTime(&tm);DrawEllipsizedText(hdc,x+6,top+5,w-12,_T("Calendar"));_sntprintf(line,47,_T("%02d/%02d/%04d"),tm.wDay,tm.wMonth,tm.wYear);DrawEllipsizedText(hdc,x+6,top+22,w-12,line);}
        else if(i==1){ZeroMemory(&ms,sizeof(ms));ms.dwLength=sizeof(ms);GlobalMemoryStatus(&ms);DrawEllipsizedText(hdc,x+6,top+5,w-12,_T("Memory"));_sntprintf(line,47,_T("%lu MB free"),(unsigned long)(ms.dwAvailPhys/1048576));DrawEllipsizedText(hdc,x+6,top+22,w-12,line);}
        else {DrawEllipsizedText(hdc,x+6,top+5,w-12,_T("Workspace"));_sntprintf(line,47,_T("%d running"),st->task_count);DrawEllipsizedText(hdc,x+6,top+22,w-12,line);}
    }
}
static int C710BarY(LauncherState *st,int h){return st->active_theme==THEME_WIN8?0:SCREEN_H-h;}
static int C710TrayX(LauncherState *st){return SCREEN_W-C710TrayW(st->taskbar_height);}
static int C710TaskSlots(LauncherState *st){
    int h=st->taskbar_height;
    return (C710TrayX(st)-C710StartW(h))/h;
}
static int C710TaskTotal(LauncherState *st){
    return st->task_count+(st->active_modal!=MODAL_NONE&&st->win_minimized?1:0);
}
/* Mode 1 lists overflow only. Mode 2 is the tray's complete app switcher. */
static int C710FirstPopupTask(LauncherState *st,int slots){
    return st->task_overflow==2?0:slots-1;
}
static RECT C710OverflowRect(LauncherState *st,int total,int slots){
    int h=st->taskbar_height, height=(total-C710FirstPopupTask(st,slots))*h;
    int x=C710StartW(h)+slots*h;
    int y=st->active_theme==THEME_WIN8?h:SCREEN_H-h-height;
    RECT r={x-160,y,x,y+height};
    return r;
}
static void C710TaskIcon(LauncherState *st,HDC dc,int idx,int x,int y,int size){
    int j,match=-1;
    if(idx<st->task_count){
        const TCHAR *n=C710BaseName(st->tasks[idx].path);
        for(j=0;j<st->catalogs[st->active_theme].count&&j<MAX_ITEMS;j++){
            if(!_tcsicmp(n,C710BaseName(st->catalogs[st->active_theme].items[j].target_path))){
                match=j;
                break;
            }
        }
    }else match=7;
    /* DrawItemIcon has its own generic artwork fallback for unknown programs. */
    DrawItemIcon(dc,st,match,x,y,size,RGB(44,120,190));
}
static void C710DrawTasks(LauncherState *st,HDC hdc){
    int total=C710TaskTotal(st),i,slots=C710TaskSlots(st);
    int h=st->taskbar_height,y=C710BarY(st,h),size=C710AppSize(h),pad=(h-size)/2;
    if(!total||st->desk_edit)return;
    SelectObject(hdc,st->hUiFont);
    for(i=0;i<slots&&i<total;i++){
        int x=C710StartW(h)+i*h;
        RECT r={x,y,x+h,y+h};
        if(total>slots&&i==slots-1){CompactButton(hdc,st,r,_T("..."));break;}
        DrawSkinOrGradientButton(hdc,st,st->task_button?st->task_button:st->skin.hBtnNormal,r,_T(""),0,RGB(95,140,200),RGB(45,82,145),RGB(28,60,106),RGB(255,255,255));
        C710TaskIcon(st,hdc,i,x+pad,y+pad,size);
    }
    if(st->task_overflow&&(total>slots||st->task_overflow==2)){
        RECT r=C710OverflowRect(st,total,slots);
        for(i=C710FirstPopupTask(st,slots);i<total;i++){
            const TCHAR *label=i<st->task_count?C710BaseName(st->tasks[i].path):_T("Launcher window");
            RECT row={r.left,r.top,r.right,r.top+h};
            CompactButton(hdc,st,row,_T(""));
            C710TaskIcon(st,hdc,i,row.left+pad,row.top+pad,size);
            row.left+=h;
            SetBkMode(hdc,TRANSPARENT);
            SetTextColor(hdc,C710Text(st,hdc,0,row,RGB(255,255,255)));
            DrawEllipsizedText(hdc,row.left,row.top+(h-11)/2,row.right-row.left-3,label);
            r.top+=h;
        }
    }
}
static void C710ActivateTask(LauncherState *st,HWND hwnd,int i){
    st->menu_open=st->submenu_open=st->task_overflow=0;
    if(i<st->task_count){
        if(st->active_modal!=MODAL_NONE)st->win_minimized=1;
        C710RestoreTask(st,hwnd,i);
    }else{
        st->win_minimized=0;
        SyncHomeTimer(st,hwnd);
    }
    InvalidateRect(hwnd,NULL,FALSE);
}
static RECT C710TrayRect(LauncherState *st){int h=ClampTaskbarHeight(st->taskbar_height),y=st->active_theme==THEME_WIN8?h+1:SCREEN_H-h-192;RECT r={166,y,318,y+191};return r;}
static RECT C710ItemsRect(RECT r,int i){return SplitRect(r.left+4,r.right-4,r.top+22+(i/2)*23,21,i%2,2);}
static void C710DrawTrayPopup(LauncherState *st,HDC hdc){RECT r=C710TrayRect(st);TCHAR line[48];SYSTEMTIME tm;
    if(!DrawBitmapSkin(hdc,st,st->tray_panel,r.left,r.top,r.right-r.left,r.bottom-r.top,0))C710FlatRect(hdc,r.left,r.top,r.right-r.left,r.bottom-r.top,RGB(30,40,56));
    SelectObject(hdc,st->hUiFont);SetBkMode(hdc,TRANSPARENT);{RECT tr={r.left+7,r.top+6,r.right-7,r.top+48};SetTextColor(hdc,C710Text(st,hdc,8,tr,st->tray_text_set?st->tray_text:RGB(255,255,255)));}GetLocalTime(&tm);
    if(st->desk_items_open){int i;const TCHAR *widgets[]={_T("Calendar"),_T("Memory"),_T("Workspace")};
        DrawEllipsizedText(hdc,r.left+7,r.top+5,138,_T("Desktop items (+ shown)"));
        for(i=0;i<11;i++){const TCHAR *label=i<8?st->catalogs[st->active_theme].items[i].label:widgets[i-8];_sntprintf(line,47,_T("%s %s"),st->desk_pos[i]>=0?_T("+"):_T("-"),label);line[47]=0;CompactButton(hdc,st,C710ItemsRect(r,i),line);}
        {int any=0;for(i=0;i<8;i++)if(st->desk_pos[i]>=0)any=1;CompactButton(hdc,st,C710ItemsRect(r,11),any?_T("Hide icons"):_T("Show icons"));}
        CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+163,22,0,2),_T("Reset grid"));
        CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+163,22,1,2),_T("Back"));return;
    }
    C710PowerText(line,48);DrawEllipsizedText(hdc,r.left+7,r.top+6,138,line);
    C710UsbText(line,48);DrawEllipsizedText(hdc,r.left+7,r.top+20,138,line);
    _sntprintf(line,47,_T("%02d/%02d/%04d"),tm.wDay,tm.wMonth,tm.wYear);DrawEllipsizedText(hdc,r.left+7,r.top+34,138,line);
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+51,22,0,2),_T("Volume"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+51,22,1,2),st->muted?_T("Unmute"):_T("Mute"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+77,22,0,1),_T("Switch apps"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+103,22,0,1),_T("USB & power"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+129,22,0,2),st->desk_edit?_T("Finish"):_T("Arrange"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+129,22,1,2),_T("Items..."));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+155,22,0,2),_T("Pocket lock"));
    CompactButton(hdc,st,SplitRect(r.left+4,r.right-4,r.top+155,22,1,2),_T("Light"));
}
static void C710DrawArrange(LauncherState *st,HDC dc){int t,b,i,r[4];HPEN pen;HGDIOBJ op,ob;if(!st->desk_edit)return;C710DeskBounds(st,&t,&b);pen=CreatePen(PS_SOLID,1,RGB(180,230,240));if(pen){op=SelectObject(dc,pen);ob=SelectObject(dc,GetStockObject(NULL_BRUSH));for(i=0;i<C710_DESK_SLOTS;i++){C710DeskRect(0,i,t,b,r);Rectangle(dc,r[0],r[1],r[2],r[3]);}SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(pen);}if(st->desk_drag>=0&&st->desk_target>=0){C710DeskRect(st->desk_drag,st->desk_target,t,b,r);DrawBevelFrame(dc,r[0],r[1],r[2]-r[0],r[3]-r[1],RGB(255,230,80),RGB(255,230,80),0);}
    int start=C710StartW(st->taskbar_height);C710FlatRect(dc,start,C710BarY(st,st->taskbar_height),C710TrayX(st)-start,st->taskbar_height,RGB(24,38,51));SelectObject(dc,st->hUiFont);SetTextColor(dc,RGB(255,255,255));SetBkMode(dc,TRANSPARENT);DrawEllipsizedText(dc,start+4,C710BarY(st,st->taskbar_height)+(st->taskbar_height-11)/2,C710TrayX(st)-start-8,_T("Drag / tray: Finish"));}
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
    if(st->task_overflow){
        RECT r=C710OverflowRect(st,total,slots);
        int first=C710FirstPopupTask(st,slots);
        st->task_overflow=0;
        if(x>=r.left&&x<r.right&&y>=r.top&&y<r.bottom)
            C710ActivateTask(st,hwnd,first+(y-r.top)/h);
        InvalidateRect(hwnd,NULL,FALSE);
        return 1;
    }
    if(y>=by&&y<by+h&&x>=tx){if(st->active_modal!=MODAL_NONE&&!st->win_minimized){st->active_modal=MODAL_NONE;FreeBrowser(st);}st->tray_open=!st->tray_open;if(st->tray_open)C710AudioProbe(st);st->desk_items_open=0;st->menu_open=st->submenu_open=0;InvalidateRect(hwnd,NULL,FALSE);return 1;}
    if(st->tray_open){RECT r=C710TrayRect(st);st->tray_open=0;
        if(st->desk_items_open){int i,old[11],q[11],was=st->desk_custom,change=0;st->desk_items_open=0;
            if(x>=r.left&&x<r.right&&y>=r.top&&y<r.bottom){st->tray_open=1;st->desk_items_open=1;memcpy(old,st->desk_pos,sizeof(old));memcpy(q,old,sizeof(q));
                for(i=0;i<11;i++){RECT z=C710ItemsRect(r,i);if(x>=z.left&&x<z.right&&y>=z.top&&y<z.bottom){int target=q[i]>=0?-1:(i<8?i:3+5*(i-8));change=C710DeskPlace(q,i,target)?1:-1;break;}}
                {RECT all=C710ItemsRect(r,11);
                if(x>=all.left&&x<all.right&&y>=all.top&&y<all.bottom){
                    int show=1;
                    for(i=0;i<8;i++)if(old[i]>=0)show=0;
                    C710DeskSetVisible(st,hwnd,show);
                }}
                if(y>=r.top+163&&y<r.top+185){if(x>=(r.left+r.right)/2)st->desk_items_open=0;else {for(i=0;i<11;i++)q[i]=old[i]<0?-1:(i<8?i:3+5*(i-8));change=C710DeskPlace(q,-1,-1)?1:-1;}}
                if(change==1){st->desk_custom=1;memcpy(st->desk_pos,q,sizeof(q));if(!C710DeskSave(st)){st->desk_custom=was;memcpy(st->desk_pos,old,sizeof(old));MessageBox(hwnd,_T("Could not save arrangement."),_T("Desktop"),MB_OK);}}
                else if(change<0)MessageBox(hwnd,_T("No room for that item. Hide another first."),_T("Desktop"),MB_OK);
            }InvalidateRect(hwnd,NULL,FALSE);return 1;
        }
        if(x>=r.left&&x<r.right&&y>=r.top&&y<r.bottom){if(y>=r.top+51&&y<r.top+73){if(x<(r.left+r.right)/2)C710AudioOpen(st,hwnd);else ToggleMute(st,hwnd);}
          else if(y>=r.top+77&&y<r.top+99){
              C710ReapTasks(st);
              if(C710TaskTotal(st)){
                  st->desk_edit=0;
                  st->task_overflow=2;
              }else MessageBox(hwnd,_T("No apps are minimized."),_T("Switch apps"),MB_OK);
          }
          else if(y>=r.top+103&&y<r.top+125){HhOpen(st,hwnd,HH_USB);}
          else if(y>=r.top+129&&y<r.top+151&&x>=(r.left+r.right)/2){st->tray_open=1;st->desk_items_open=1;}
          else if(y>=r.top+129&&y<r.top+151){st->desk_edit=!st->desk_edit;if(st->desk_edit){int was=st->desk_custom;st->desk_custom=1;st->desk_focus=0;st->desk_drag=-1;st->menu_open=st->submenu_open=0;if(!C710DeskSave(st)){st->desk_custom=was;st->desk_edit=0;MessageBox(hwnd,_T("Could not save arrangement."),_T("Desktop"),MB_OK);}}}
          else if(y>=r.top+155&&y<r.top+177)HhOpen(st,hwnd,x<(r.left+r.right)/2?HH_LOCK:HH_LIGHT);}
        InvalidateRect(hwnd,NULL,FALSE);return 1;
    }
    if(!st->desk_edit&&y>=by&&y<by+h&&x>=C710StartW(h)&&x<tx){
        int i=(x-C710StartW(h))/h;
        st->menu_open=st->submenu_open=0;
        if(total>slots&&i==slots-1){
            if(st->active_modal!=MODAL_NONE)st->win_minimized=1;
            st->task_overflow=1;
            SyncHomeTimer(st,hwnd);
        }else if(i<total&&i<slots)C710ActivateTask(st,hwnd,i);
        InvalidateRect(hwnd,NULL,FALSE);
        return 1;
    }
    return 0;
}
