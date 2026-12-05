/* Real donor Font_LoadOrderedFont + actual native message and DMA shims.
 * Only the synthetic glyph data and game-owned link symbols are fixtures. */
#include "font.h"
#include "dma.h"
#include "kanread.h"
#include "segment_symbols.h"
#include "native_messages.h"
extern const unsigned char _message_0xFFFC_jpn[],_message_0x0001_nes[],_message_0x0500_staff[];
typedef struct {void *romStart,*romEnd,*native;} VromMapEntry;
typedef struct {uintptr_t start,end;unsigned changed;} VromRange;
static u64 glyphs[(0x00556240u-0x004d9f40u)/8];
VromMapEntry gVromMap[]={{_kanjiSegmentRomStart,_kanjiSegmentRomEnd,glyphs}};
unsigned int gVromMapCount=1;
const VromRange gRgdsVromRanges[]={{(uintptr_t)_kanjiSegmentRomStart,(uintptr_t)_kanjiSegmentRomEnd,0}};
const VromRange gRgdsRetiredVrom[]={{0,0,0}};
const unsigned int gRgdsRetiredVromCount=0;
extern void PortDma_Init(const char*);
static unsigned invalidations;
void gfx_texture_cache_invalidate_range(const void *p,u32 n){if(p&&n)invalidations++;}
static Font font;
#define CHECK(x,n) do {if(!(x))return n;} while(0)
int main(int argc,char **argv){
    unsigned off,n;
    u16 wide[8]={0};
    unsigned char buf[8]={0};
    CHECK(argc==2,100);
    CHECK(PortRgds_MessageSpan(RGDS_MSG_JPN,_message_0xFFFC_jpn,&off,&n)&&off==8&&n==8,1);
    CHECK(PortRgds_CopyMessage(RGDS_MSG_JPN,off,n,wide,sizeof wide)&&wide[0]==0x8140&&wide[1]==0xa&&wide[2]==0x824f&&wide[3]==0x8170,2);
    CHECK(!PortRgds_MessageSpan(RGDS_MSG_JPN,_message_0xFFFC_jpn+1,&off,&n)&&!PortRgds_MessageSpan(RGDS_MSG_NES,_message_0xFFFC_jpn,&off,&n)&&!PortRgds_CopyMessage(RGDS_MSG_JPN,8,6,wide,sizeof wide)&&!PortRgds_CopyMessage(RGDS_MSG_JPN,8,8,wide,6),3);
    CHECK(PortRgds_MessageSpan(RGDS_MSG_NES,_message_0x0001_nes,&off,&n)&&off==4&&n==4&&PortRgds_CopyMessage(RGDS_MSG_NES,off,n,buf,sizeof buf)&&buf[0]==65&&buf[1]==5&&buf[2]==64&&buf[3]==2,4);
    CHECK(PortRgds_MessageSpan(RGDS_MSG_STAFF,_message_0x0500_staff,&off,&n)&&n==3&&PortRgds_CopyMessage(RGDS_MSG_STAFF,off,n,buf,sizeof buf)&&buf[0]==65&&buf[1]==66&&buf[2]==2,5);
    CHECK(!PortRgds_CopyMessage(RGDS_MSG_JPN,24,4,wide,sizeof wide),6);
    PortDma_Init(argv[1]);
    u32 a=Kanji_OffsetFromShiftJIS(0x8140),b=Kanji_OffsetFromShiftJIS(0x824f);
    CHECK(a!=b&&a+128<=sizeof glyphs&&b+128<=sizeof glyphs,7);
    for(unsigned i=0;i<128;i++){
        ((u8*)glyphs)[a+i]=(u8)(i^0x5a);
        ((u8*)glyphs)[b+i]=(u8)(i^0xa5);
    }
    font.fontBuf[256]=0x77;
    Font_LoadOrderedFont(&font);
    CHECK(font.msgOffset==8&&font.msgLength==8&&font.msgBufWide[3]==0x8170&&invalidations==2,8);
    for(unsigned i=0;i<128;i++)CHECK(font.fontBuf[i]==(u8)(i^0x5a)&&font.fontBuf[128+i]==(u8)(i^0xa5),9);
    CHECK(font.fontBuf[256]==0x77,10);
    return 0;
}
