#include "native_sram.h"
#include "rgds_autosave.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int reads, commits, outcome = RGDS_SRAM_DURABLE;
static unsigned char disk[RGDS_SRAM_BYTES];
int PortRgds_SramLoad(void *dst, unsigned length)
{
    assert(length == sizeof disk);
    if (!reads++) return RGDS_SRAM_READ_ERROR;
    memcpy(dst, disk, length);
    return RGDS_SRAM_READ_BACKUP;
}
int PortRgds_SramCommit(const void *src, unsigned length)
{
    assert(length == sizeof disk);
    ++commits;
    if (outcome) memcpy(disk, src, length);
    return outcome;
}
static void write_byte(unsigned off, unsigned char byte)
{
    assert(rgds_sram_transfer(off, &byte, 1, 1));
}
static unsigned char read_byte(unsigned off)
{
    unsigned char value = 0;
    assert(rgds_sram_transfer(off, &value, 1, 0));
    return value;
}
int main(void)
{
    assert(!rgds_sram_transfer(0, disk, 1, 0));
    assert(!PortSram_AutosaveBegin(10, 20, 1));
    assert(!read_byte(10) && reads == 2);
    assert(PortSram_FlushVerified() && commits == 1);
    write_byte(10, 1);
    for (int i = 0; i < 9; ++i) PortSram_Tick();
    write_byte(10, 2);
    for (int i = 0; i < 9; ++i) PortSram_Tick();
    assert(commits == 1);
    PortSram_Tick();
    assert(commits == 2 && disk[10] == 2);
    assert(!PortSram_AutosaveBegin(10, 11, 2));
    assert(!PortSram_AutosaveBegin(10, RGDS_SRAM_BYTES - 1, 2));
    for (int bad = 0; bad < 6; ++bad) {
        assert(PortSram_AutosaveBegin(10, 20, 1));
        assert(!PortSram_AutosaveBegin(10, 20, 1));
        write_byte(10, 3);
        assert(!PortSram_FlushVerified());
        if (bad != 0) write_byte(20, bad == 1 ? 4 : 3);
        if (bad == 2) write_byte(10, 3);
        if (bad == 3) write_byte(30, 3);
        if (bad == 4) outcome = RGDS_SRAM_NOT_PUBLISHED;
        assert(!PortSram_AutosaveFinish(bad != 5));
        assert(read_byte(10) == 2 && !read_byte(20) && !read_byte(30));
        assert(disk[10] == 2 && commits == (bad < 4 ? 2 : 3));
    }
    outcome = RGDS_SRAM_VISIBLE_UNSYNCED;
    assert(PortSram_AutosaveBegin(10, 20, 1));
    write_byte(10, 5);
    write_byte(20, 5);
    assert(PortSram_AutosaveFinish(1) == RGDS_SRAM_VISIBLE_UNSYNCED);
    assert(disk[10] == 5 && read_byte(20) == 5);
    outcome = RGDS_SRAM_DURABLE;
    assert(PortSram_FlushVerified() && commits == 5);
    assert(PortSram_FlushVerified() && commits == 5);
    puts("PASS: synthetic SRAM recovery, debounce, rollback and durability retry");
    return 0;
}
