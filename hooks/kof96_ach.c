#include "kof96_ach.h"
typedef uint8_t u8;
typedef uint32_t u32;
#define B(a) (*(volatile u8 *)(uintptr_t)(0x80000000u+(a)))
#define H(a) (*(volatile int16_t *)(uintptr_t)(0x80000000u+(a)))
#define W(a) (*(volatile u32 *)(uintptr_t)(0x80000000u+(a)))
#define P 0x5ef50
#define E 0x5f130
#define BIT(n) (1u<<(n))
#define MODE B(0x87968)

static void unlock(u32 mask) {
    volatile AchState *a=ACH;
    mask &= ~a->bits;
    if (!mask) return;
    a->bits |= mask;
    a->pending |= mask;
    a->dirty=1;
    a->autosave=0;
    a->attempted=0;
    if (!a->silent) a->queue |= mask;
}

static int eligible(void) {
    unsigned m=MODE;
    return (m==0 || m==1 || m==5) && ACH->mode==m+1 &&
           B(0x16028c)==1 && H(P+0x3a)>=0 && H(P+0x3a)<29;
}

static void observe(void) {
    volatile AchState *a=ACH;
    unsigned pc=W(P);
    int hp=H(P+0x13c), enemy=H(E+0x13c);
    if (!a->active) {
        if (hp<=0 || enemy<=0 || hp>103 || enemy>103) return;
        a->active=1;
        a->attempted=0;
        a->hp=hp; a->enemy=enemy;
        a->types=a->taunts=a->maxhits=a->super=a->hit_super=a->took_damage=0;
        a->lastpc=0;
        if (!B(0x160280)) a->perfects=0;
    }
    if (hp<a->hp) a->took_damage=1;
    unsigned hits=B(E+0x1b4);
    if (hits>a->maxhits && (hits&15)<10 && hits<=0x99) a->maxhits=hits;
    if (pc==0x801bbb04 && a->lastpc==0x801be818 && a->taunts<5) a->taunts++;
    a->lastpc=pc;
    /* Power state 5 is the desperation flash. Match specific script entries. */
    if (B(P+0x151)==5) {
        unsigned id=H(P+0x3a);
        if (!a->super) a->super=15;
        if (id==0 && pc==0x801b33c4) a->super=16;
        if (id==21 && pc==0x801b2b14) a->super=17;
        if (id==3 && pc==0x801b1e0c) a->super=18;
        if (id==1 && pc==0x801b07d0) a->super=19;
        if (id==9 && pc==0x801b2224) a->super=20;
        if (id==24 && pc==0x801b228c) a->super=21;
    } else if (pc==0x801bbb04 || (pc>=0x801bd000 && pc<0x801c9300)) a->super=0;
    if (enemy<a->enemy) {
        unsigned action=B(P+0xff);
        a->types |= (!action || action>24 || a->super) ? 8 :
                    action<=6 ? 1 : action<=12 ? 2 : 4;
        a->hit_super=a->super;
    }
    a->hp=hp; a->enemy=enemy;
}

/* Five columns per glyph, bit zero at the top. The final glyph is a cup. */
static const u8 font[][5] = {
    {0x3e,0x51,0x49,0x45,0x3e}, {0,0x42,0x7f,0x40,0},
    {0x62,0x51,0x49,0x49,0x46}, {0x22,0x41,0x49,0x49,0x36},
    {0x18,0x14,0x12,0x7f,0x10}, {0x27,0x45,0x45,0x45,0x39},
    {0x3e,0x49,0x49,0x49,0x30}, {1,0x71,9,5,3},
    {0x36,0x49,0x49,0x49,0x36}, {6,0x49,0x49,0x49,0x3e},
    {0x7e,9,9,9,0x7e}, {0x7f,0x49,0x49,0x49,0x36},
    {0x3e,0x41,0x41,0x41,0x22}, {0x7f,0x41,0x41,0x22,0x1c},
    {0x7f,0x49,0x49,0x49,0x41}, {0x7f,9,9,9,1},
    {0x3e,0x41,0x49,0x49,0x7a}, {0x7f,8,8,8,0x7f},
    {0,0x41,0x7f,0x41,0}, {0x20,0x40,0x41,0x3f,1},
    {0x7f,8,0x14,0x22,0x41}, {0x7f,0x40,0x40,0x40,0x40},
    {0x7f,2,0xc,2,0x7f}, {0x7f,4,8,0x10,0x7f},
    {0x3e,0x41,0x41,0x41,0x3e}, {0x7f,9,9,9,6},
    {0x3e,0x41,0x51,0x21,0x5e}, {0x7f,9,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31}, {1,1,0x7f,1,1},
    {0x3f,0x40,0x40,0x40,0x3f}, {0x1f,0x20,0x40,0x20,0x1f},
    {0x3f,0x40,0x38,0x40,0x3f}, {0x63,0x14,8,0x14,0x63},
    {7,8,0x70,8,7}, {0x61,0x51,0x49,0x45,0x43},
    {7,0x4f,0x7f,0x4f,7}
};

/* '[' is the cup. The separator switches to gold and occupies one space.
   Six pixels per cell plus four pixels of padding on either side. */
static const struct __attribute__((packed)) { const char *text; u8 width; } labels[] = {
#define GOAL(name, goal, pts) { "[ " name "|" #pts " PTS", 6*(sizeof("[ " name "|" #pts " PTS")-1)+8 },
#include "kof96_goals.inc"
#undef GOAL
};

static void draw_popup(unsigned id) {
    /* Use the game frame buffer. Draw just before the active fighters (0xc0 and 0xc4).
       Keep the first two words of each 40-byte POLY_FT4 intact. The game
       initializes its DMA length and modulation color only once at boot.
       The remaining eight words fit a tag and two solid GPU rectangles. */
    u32 *frame=(u32 *)(uintptr_t)W(0x16080c);
    if (!frame) return;
    u32 *ot=frame+0x78/4+0xbf;
    u32 *count=frame+0xa84/4;
    unsigned used=*count;
    /* All 32 labels fit in 160 slots. Leave a full popup worth of headroom. */
    if (used>1024-160) return;
    u32 *head=frame+0xabc/4+10*used+2;
    u32 *packet=head;
    unsigned width=labels[id].width, x=160-width/2;
    /* The visible screen starts at y=16. Keep the strip between the reserve portraits. */
    /* After the HUD disappears, clear the KO letters starting at y=56. */
    const unsigned top_y=ACH->active ? 59 : 42;
    packet[1]=0x60211912;
    packet[2]=(top_y<<16)+x;
    packet[3]=(13u<<16)+width;
    unsigned words=3;
    const char *s=labels[id].text;
    x+=4;
    u32 color=0x6064c9ff;
    for (;*s;s++,x+=6) {
        if (*s==' ') continue;
        if (*s=='|') { color=0x6064c9ff; continue; }
        const u8 *glyph=font[*s>='A' ? *s-'A'+10 : *s-'0'];
        for (unsigned col=0;col<5;col++) {
            unsigned bits=glyph[col],y=top_y+3;
            while (bits) {
                while (!(bits&1)) { bits>>=1; y++; }
                unsigned top=y;
                do { bits>>=1; y++; } while (bits&1);
                if (words==6) {
                    if (used>=1023) return;
                    *packet=0x06000000|((uintptr_t)(packet+10)&0xffffff);
                    packet+=10;
                    words=0;
                    used++;
                }
                packet[words+1]=color;
                packet[words+2]=(top<<16)+x+col;
                packet[words+3]=((y-top)<<16)+1;
                words+=3;
            }
        }
        if (*s=='[') color=0x60f4f6f8;
    }
    *packet=(words<<24)|(*ot&0xffffff);
    *ot=(*ot&0xff000000)|((uintptr_t)head&0xffffff);
    *count=used+1;
}

static void popup(void) {
    volatile AchState *a=ACH;
    if (!a->toast && a->queue) {
        unsigned i=0;
        while (!(a->queue & BIT(i))) i++;
        a->queue &= ~BIT(i);
        a->current=i;
        a->toast=120;
    }
    if (a->toast) {
        draw_popup(a->current);
        a->toast--;
    }
}

/* The stock BIOS file wrappers are synchronous. Open by name on each attempt.
 * Only touch the fifth sector. An absent or damaged file needs menu handling. */
static int read_record(int fd, u32 *r) {
    return MC_SEEK(fd,512,0)==512 && MC_READ(fd,r,128)==128 &&
           r[0]==0x3639464b && r[1]==1 && r[3]==(r[2]^0xc52b936a);
}

static void card_tick(void) {
    volatile AchState *a=ACH;
    if (!a->dirty || a->card!=2 || a->attempted || !a->active ||
        H(P+0x13c)<=0 || H(E+0x13c)<=0) return;
    a->attempted=1;
    int fd=MC_OPEN(card_name,3);
    if (fd<0) return;
    u32 r[32];
    if (read_record(fd,r)) {
        a->bits |= r[2];
        r[2]=a->bits;
        r[3]=r[2]^0xc52b936a;
        if (MC_SEEK(fd,512,0)==512 && MC_WRITE(fd,r,128)==128 &&
            read_record(fd,r) && r[2]==a->bits) {
            a->saved=r[2];
            a->dirty=0;
        }
    }
    MC_CLOSE(fd);
}

void __attribute__((section(".text.start"))) ach_tick(void *obj) {
    ((void (*)(void *))0x801decb8)(obj);
    if (eligible() && !(B(0x7118c)&2)) { observe(); card_tick(); }
    if (ACH->toast || ACH->queue) popup();
}

static void score(void) {
    u32 points=W(P+0x110), mask=0;
    for (u32 s=points;s;s>>=4) if ((s&15)>9) { points=0; break; }
    if (points>=0x96000) mask|=BIT(5);
    if (points>=0x250000) mask|=BIT(6);
    if (points>=0x500000) mask|=BIT(7);
    if (ACH->maxhits>=7) mask|=BIT(8);
    if (ACH->maxhits>=0x18) mask|=BIT(9);
    if (ACH->maxhits>=0x25) mask|=BIT(10);
    unlock(mask);
}

static void result(void) {
    volatile AchState *a=ACH;
    if (!eligible() || !a->active) return;
    observe();
    a->active=0;
    score();
    int hp=H(0x160764), other=H(0x16076c);
    unsigned mode=MODE, wins=B(0x19ae0c);
    if (hp<=0 || hp<=other) {
        a->perfects=0;
        if (mode==1 && B(0x19ae20)>=2) a->credit=0;
        return;
    }
    u32 mask=BIT(0);
    if (hp<=5) mask|=BIT(3);
    if (hp==103 && other<=0 && !a->took_damage) {
        mask|=BIT(1);
        if (a->taunts>=5) mask|=BIT(14);
        if (H(E+0x3a)==28 && B(0x19ae15)==10) mask|=BIT(28);
        a->perfects++;
    }
    if (mode==1 && wins==2 && B(0x19ae0d)==0) {
        mask|=BIT(2);
        if (a->perfects==3) mask|=BIT(4);
    }
    if (other<=0) {
        if (a->types==1) mask|=BIT(11);
        if (a->types==2) mask|=BIT(12);
        if (a->types==4) mask|=BIT(13);
        if (a->hit_super) mask|=BIT(15)|BIT(a->hit_super);
    }
    if (H(E+0x3a)==28 && B(0x19ae15)==10) {
        if (mode==5) mask|=BIT(29);
        if (mode==0 && wins==1) mask|=BIT(23);
        if (mode==1) {
            mask|=BIT(22);
            u32 team=0;
            for(int i=0;i<3;i++) team|=BIT(B(0x19ae03+i)&31);
            if (team==(BIT(0)|BIT(3)|BIT(6))) mask|=BIT(24);
            if (team==(BIT(24)|BIT(25)|BIT(26))) mask|=BIT(25);
            if (team==(BIT(21)|BIT(9)|BIT(28))) mask|=BIT(26);
            if (team==(BIT(0)|BIT(21)|BIT(27))) mask|=BIT(27);
            if (a->credit) {
                mask|=BIT(30);
                if (B(0x1b034f)==7) mask|=BIT(31);
            }
        }
    }
    unlock(mask);
}

void __attribute__((section(".text.start"))) ach_result(void *obj) {
    result();
    ((void (*)(void *))0x801df79c)(obj);
}
