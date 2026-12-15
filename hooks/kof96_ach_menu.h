/* Achievement card block and goal list, shared by the title menu (DEMOMAIN) and
 * Mode Select (GAMESEL) extensions. The game's BIOS wrappers operate on a
 * separate one-block file. The round hook updates only an existing, verified record. */
#include "kof96_ach.h"
#define ACH_PRESENT (*(volatile u32 *)0x80011dfc == 0x41434831)
static u32 record[160];

static int read_card(void) {
    int fd=MC_OPEN(card_name,1);
    if(fd<0) return 0;
    int n=MC_READ(fd,record,sizeof(record));
    MC_CLOSE(fd);
    if(n!=sizeof(record) || record[0]!=0x01114353 || record[128]!=0x3639464b ||
       record[129]!=1 || record[131]!=(record[130]^0xc52b936a)) return -1;
    ACH->saved=record[130];
    ACH->bits |= ACH->saved;
    ACH->dirty=ACH->bits!=ACH->saved;
    return 1;
}

/* First read after boot: 1 = no block, 2 = loaded, 4 = invalid block. */
static void read_card_once(void) {
    if(!ACH->card) { int r=read_card(); ACH->card=r<0?4:r?2:1; }
}

#ifdef ACH_MENU_PAGE
static const struct {const char *name,*goal;int pts;} entries[]={
#define GOAL(name, goal, pts) {name,goal,pts},
#include "kof96_goals.inc"
#undef GOAL
};
#endif

static void save_card(void) {
    int present=read_card();
    if(present<0){ACH->card=4;return;}
    if(!present) {
        int fd=MC_OPEN(card_name,0x10200);
        if(fd<0){ACH->card=3;return;}
        MC_CLOSE(fd);
    }
    for(int i=0;i<160;i++)record[i]=0;
    record[0]=0x01114353;
    const char *title="KOF96 ACHIEVEMENTS";
    u8 *b=(u8 *)record;
    for(int i=0;title[i];i++){
        b[4+2*i]=title[i]==' '?0x81:0x82;
        b[5+2*i]=title[i]==' '?0x40:title[i]+31;
    }
    record[24]=0x7fff0000;
    record[25]=0x014f6800;
    for(int y=0;y<16;y++)for(int x=0;x<16;x++){
        int d=y>7?y-8:7-y;
        int ink=(x==3 || x==4 || x==5+d || x==6+d) ? 1 : (y>12?3:2);
        b[128+8*y+x/2]|=ink<<(4*(x&1));
    }
    record[128]=0x3639464b;record[129]=1;
    record[130]=ACH->bits;record[131]=record[130]^0xc52b936a;
    int fd=MC_OPEN(card_name,2);
    if(fd<0){ACH->card=3;return;}
    int n=MC_WRITE(fd,record,sizeof(record));
    MC_CLOSE(fd);
    ACH->card=(n==sizeof(record) && read_card()==1 && !ACH->dirty)?2:3;
}

/* Automatic save from the menus, once per new unlock: a missing card does not stall
 * every frame. new_file also makes the file when the card has none. */
static void autosave(int new_file) {
    if(ACH->autosave || ACH->card==4) return;
    if(!ACH->dirty && !(new_file && ACH->card==1)) return;
    ACH->autosave=1;
    save_card();
}
