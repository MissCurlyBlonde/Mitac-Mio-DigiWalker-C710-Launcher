/* Included after theme manifest helpers; persistence is local to the selected theme. */
static int C710DeskPath(LauncherState *st,TCHAR *out){TCHAR name[80];const TCHAR *id=st->custom_theme[0]?st->custom_theme:GetThemeFolderName(st->active_theme);if(!C710ValidThemeId(id))return 0;_sntprintf(name,79,_T("desktop_%s.cfg"),id);name[79]=0;return PersistentPath(st,name,out,MAX_PATH);}
static int C710DeskReadPositions(const char *v,int p[11]){int i,q[11];char *end;long n;for(i=0;i<11;i++){n=strtol(v,&end,10);if(end==v||n< -1||n>=C710_DESK_SLOTS)return 0;q[i]=(int)n;v=end;if(i<10){if(*v!=',')return 0;v++;}}if(*v&&*v!='\r'&&*v!='\n')return 0;if(!C710DeskPlace(q,-1,-1))return 0;memcpy(p,q,sizeof(q));return 1;}
static void C710DeskLoadLocal(LauncherState *st){TCHAR path[MAX_PATH];HANDLE f;DWORD got;char b[128];if(!C710DeskPath(st,path))return;f=CreateFile(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);if(f==INVALID_HANDLE_VALUE)return;if(ReadFile(f,b,127,&got,NULL)&&got<127){b[got]=0;if(C710DeskReadPositions(b,st->desk_pos))st->desk_custom=1;}CloseHandle(f);}
static int CommitFile(const TCHAR *tmp,const TCHAR *dest);
static int C710DeskSave(LauncherState *st){TCHAR path[MAX_PATH],tmp[MAX_PATH];char b[128];int i,n=0;DWORD got;HANDLE f;if(!C710DeskPath(st,path)||_tcslen(path)+4>=MAX_PATH)return 0;_tcscpy(tmp,path);_tcscat(tmp,_T(".tmp"));for(i=0;i<11;i++)n+=sprintf(b+n,"%s%d",i?",":"",st->desk_pos[i]);f=CreateFile(tmp,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);if(f==INVALID_HANDLE_VALUE)return 0;if(!WriteFile(f,b,n,&got,NULL)||got!=(DWORD)n){CloseHandle(f);DeleteFile(tmp);return 0;}CloseHandle(f);if(!CommitFile(tmp,path)){DeleteFile(tmp);return 0;}st->widget_mask=0;for(i=0;i<3;i++)if(st->desk_pos[i+8]>=0)st->widget_mask|=1<<i;return 1;}
static void C710DeskBounds(const LauncherState *st,int *top,int *bottom){int bar=ClampTaskbarHeight(st->taskbar_height);*top=st->active_theme==THEME_WIN8?bar:0;*bottom=st->active_theme==THEME_WIN8?240:240-bar;}
static int C710DeskTarget(const LauncherState *st,int x,int y,int id){
    int t,b;
    C710DeskBounds(st,&t,&b);
    if(x<0||x>=320)return -1;
    x-=st->desk_drag_dx;
    return C710DeskSlot(id,x<0?0:x,y,t,b);
}
static int C710DeskHit(const LauncherState *st,int x,int y){int i,t,b,r[4];C710DeskBounds(st,&t,&b);for(i=0;i<11;i++)if(st->desk_pos[i]>=0){C710DeskRect(i,st->desk_pos[i],t,b,r);if(x>=r[0]&&x<r[2]&&y>=r[1]&&y<r[3])return i;}return -1;}
