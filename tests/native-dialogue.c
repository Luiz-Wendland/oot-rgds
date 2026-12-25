#include "native_dialogue.h"

static MessageContext ctx;
static const char data[] = "abcd";
static const MessageTableEntry table[] = {{1,5,data},{2,7,data+2},{0xffff,0,NULL}};
static int enabled, wide_seen, calls;
int PortRgds_BetterOwlEnabled(void) { return enabled; }
int PortRgds_FastTextEnabled(void) { return enabled; }
void PortRgds_SettingsTrace(const char *s,unsigned a,unsigned b,unsigned c,unsigned d) {}
int PortRgds_MessageSpan(unsigned bank,const void *ptr,unsigned *off,unsigned *len) {
    *off = (const char *)ptr - data;
    *len = 2;
    return bank <= RGDS_MSG_STAFF;
}
extern void exit(int) __attribute__((noreturn));
void PortRgds_MessageFault(const char *why,unsigned bank,unsigned id) {
    exit(bank==RGDS_MSG_STAFF && id==9 ? 0 : 20);
}
unsigned PortRgds_RevealText(const void *buf,unsigned end,unsigned pos,int wide) {
    calls++;
    wide_seen=wide;
    return pos<end ? end : 0;
}
int main(void) {
    unsigned i;
    const u16 owl[]={0x2066,0x607b,0x10c2,0x10c6,0x206a};
    for(i=0;i<3;i++) {
        rgds_dialogue_lookup(&ctx.font,table,i,2);
        if(ctx.font.msgOffset!=2 || ctx.font.msgLength!=2 || ctx.font.charTexBuf[0]!=7) return 1;
        if(i==RGDS_MSG_STAFF) continue;
        rgds_dialogue_lookup(&ctx.font,table,i,9);
        if(ctx.font.msgOffset || ctx.font.charTexBuf[0]!=5) return 2;
    }
    ctx.textId=owl[0];
    rgds_dialogue_choice(&ctx);
    if(ctx.choiceIndex || rgds_dialogue_reveal(&ctx,0,0,0) || calls) return 3;
    enabled=1;
    for(i=0;i<5;i++) {
        ctx.choiceIndex=0;
        ctx.textId=owl[i];
        rgds_dialogue_choice(&ctx);
        if(ctx.choiceIndex!=1) return 4;
    }
    ctx.textId=1;
    ctx.choiceIndex=0;
    rgds_dialogue_choice(&ctx);
    if(ctx.choiceIndex) return 5;
    ctx.decodedTextLen=6;
    ctx.msgMode=MSGMODE_TEXT_DISPLAYING;
    if(rgds_dialogue_reveal(&ctx,1,0,0) || rgds_dialogue_reveal(&ctx,0,1,1) || calls) return 6;
    for(i=0;i<2;i++) {
        ctx.textDrawPos=1;
        if(!rgds_dialogue_reveal(&ctx,0,0,i) || wide_seen!=(int)i || ctx.textDrawPos!=6) return 7;
        if(rgds_dialogue_reveal(&ctx,0,0,i) || ctx.msgMode!=MSGMODE_TEXT_DISPLAYING) return 8;
    }
    rgds_dialogue_lookup(&ctx.font,table,RGDS_MSG_STAFF,9);
    return 9;
}
