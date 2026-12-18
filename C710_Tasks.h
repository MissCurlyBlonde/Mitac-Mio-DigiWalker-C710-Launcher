/* Only track programs started by the launcher. Every removal releases a
   process handle, never the process itself. Windows belong to a PID, and
   hidden helper windows are not interactive tasks. */
static int C710TaskIndex(LauncherState *st,HANDLE process){
    int i;
    for(i=0;i<st->task_count;i++)if(st->tasks[i].process==process)return i;
    return -1;
}
static void C710RemoveTask(LauncherState *st,int i){
    HANDLE p;
    if(i<0||i>=st->task_count)return;
    p=st->tasks[i].process;
    if(st->child_process==p)st->child_process=NULL;
    if(p)CloseHandle(p);
    memmove(st->tasks+i,st->tasks+i+1,(st->task_count-i-1)*sizeof(C710Task));
    st->task_count--;
    ZeroMemory(st->tasks+st->task_count,sizeof(C710Task));
    st->task_overflow=0;
}
static int C710Owns(HWND w,DWORD pid){
    DWORD owner=0;
    if(!w||!IsWindow(w))return 0;
    GetWindowThreadProcessId(w,&owner);
    return owner==pid;
}
typedef struct {DWORD pid;HWND visible;} C710FindWindow;
static BOOL CALLBACK C710EnumWindow(HWND h,LPARAM lp){
    C710FindWindow *f=(C710FindWindow*)lp;
    if(IsWindowVisible(h)&&C710Owns(h,f->pid)){f->visible=h;return FALSE;}
    return TRUE;
}
static HWND C710TaskWindow(C710Task *t){
    C710FindWindow f;
    if(C710Owns(t->window,t->pid)&&(t->hidden||IsWindowVisible(t->window)))return t->window;
    t->hidden=0;
    f.pid=t->pid;
    f.visible=NULL;
    EnumWindows(C710EnumWindow,(LPARAM)&f);
    t->window=f.visible;
    return t->window;
}
static int C710ReapTasks(LauncherState *st){
    int i,changed=0;
    for(i=st->task_count-1;i>=0;i--){
        C710Task *t=&st->tasks[i];
        if(t->process==st->child_process)continue;
        if(WaitForSingleObject(t->process,0)!=WAIT_TIMEOUT||!C710TaskWindow(t)){
            C710RemoveTask(st,i);
            changed=1;
        }
    }
    return changed;
}
static void C710ShowDesktop(LauncherState *st,HWND hwnd){
    int i=C710TaskIndex(st,st->child_process);
    HWND w=i>=0?C710TaskWindow(&st->tasks[i]):NULL;
    st->child_process=NULL;
    if(w){
        st->tasks[i].hidden=1;
        ShowWindow(w,SW_HIDE);
    }else if(i>=0)C710RemoveTask(st,i);
    st->child_terminating=st->suspended_for_child=0;
    st->menu_open=st->submenu_open=st->task_overflow=0;
    ShowWindow(hwnd,SW_SHOW);
    SetForegroundWindow(hwnd);
    InvalidateRect(hwnd,NULL,FALSE);
    SyncHomeTimer(st,hwnd);
}
/* Once a second while suspended. Avoid giving an invisible helper a
   permanent task button or leaving input locked after its window closes. */
static void C710CheckForegroundTask(LauncherState *st,HWND hwnd){
    int i=C710TaskIndex(st,st->child_process);
    C710Task *t;
    if(i<0)return;
    t=&st->tasks[i];
    if(C710TaskWindow(t)){
        t->started=GetTickCount();
#ifndef _WIN32_WCE
        if(IsIconic(t->window))C710ShowDesktop(st,hwnd);
#endif
    }else if((DWORD)(GetTickCount()-t->started)>=10000u){
        C710ShowDesktop(st,hwnd);
    }
}
static int C710RestoreTask(LauncherState *st,HWND hwnd,int i){
    C710Task *t;
    HWND w;
    if(i<0||i>=st->task_count)return 0;
    t=&st->tasks[i];
    if(WaitForSingleObject(t->process,0)!=WAIT_TIMEOUT||!(w=C710TaskWindow(t))){
        C710RemoveTask(st,i);
        InvalidateRect(hwnd,NULL,FALSE);
        return 0;
    }
    st->child_process=t->process;
    st->child_terminating=0;
    st->suspended_for_child=1;
    st->menu_open=st->submenu_open=st->tray_open=st->task_overflow=0;
    t->hidden=0;
    t->started=GetTickCount();
#ifdef _WIN32_WCE
    ShowWindow(w,SW_SHOW);
#else
    ShowWindow(w,IsIconic(w)?SW_RESTORE:SW_SHOW);
#endif
    if(!SetForegroundWindow(w)&&GetForegroundWindow()!=w){
        C710ShowDesktop(st,hwnd);
        return 0;
    }
    SyncHomeTimer(st,hwnd);
    return 1;
}
static const TCHAR *C710BaseName(const TCHAR *p){const TCHAR *n=_tcsrchr(p,_T('\\'));return n?n+1:p;}
