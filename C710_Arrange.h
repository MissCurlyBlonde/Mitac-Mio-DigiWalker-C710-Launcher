#ifndef C710_ARRANGE_H
#define C710_ARRANGE_H
/* Portable desktop grid. Slots 0..14; -1 hidden. Widgets occupy two adjacent columns. */
#define C710_DESK_N 11
#define C710_DESK_COLS 5
#define C710_DESK_ROWS 3
#define C710_DESK_SLOTS 15
static unsigned C710DeskBits(int id,int slot){
    if(slot<0||slot>=15||(id>=8&&slot%5==4))return 0;
    return (id>=8?3u:1u)<<slot;
}
static int C710DeskNearest(int id,int target,unsigned used){int s,best=-1,dist=100; if(target<0||target>=15)target=0;
    for(s=0;s<15;s++){unsigned b=C710DeskBits(id,s);int dx=s%5-target%5,dy=s/5-target/5,d=(dx<0?-dx:dx)+(dy<0?-dy:dy);if(b&&!(b&used)&&d<dist){best=s;dist=d;}}return best;
}
/* Widgets first for normalization. A moved item gets priority; other visible items
 * retain positions if possible, otherwise nearest available. Commit only if all fit. */
static int C710DeskPlace(int p[11],int moved,int target){int next[11],i,k,s;unsigned used=0;for(i=0;i<11;i++)next[i]=-1;
    if(moved>=0&&moved<11){unsigned b=C710DeskBits(moved,target);if(target< -1||(target>=0&&!b))return 0;next[moved]=target;used=b;}
    for(k=0;k<11;k++){i=k<3?k+8:k-3;if(i==moved||p[i]<0)continue; s=C710DeskNearest(i,p[i],used);if(s<0)return 0;next[i]=s;used|=C710DeskBits(i,s);}
    for(i=0;i<11;i++)p[i]=next[i];
    return 1;
}
static void C710DeskDefaults(int p[11],int widgets){int i;for(i=0;i<8;i++)p[i]=i;for(i=8;i<11;i++)p[i]=(widgets&(1<<(i-8)))?3+5*(i-8):-1;C710DeskPlace(p,-1,-1);}
/* Shared geometry: integer edges cover the complete workspace without overlap. */
static void C710DeskRect(int id,int slot,int top,int bottom,int r[4]){int c=slot%5,row=slot/5,span=id>=8?2:1;
    r[0]=4+c*312/5;r[2]=4+(c+span)*312/5-2;r[1]=top+row*(bottom-top)/3+1;r[3]=top+(row+1)*(bottom-top)/3-1;
}
#endif
