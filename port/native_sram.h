#ifndef RGDS_NATIVE_SRAM_H
#define RGDS_NATIVE_SRAM_H
/* Owner-thread ABI, including the freestanding DMA adapter. */
#define RGDS_SRAM_BYTES 0x8000u
int rgds_sram_transfer(unsigned offset, void *data, unsigned length, int writing);
void PortSram_Tick(void);
void PortSram_FlushNow(void);
int PortSram_FlushVerified(void);
int PortSram_AutosaveBegin(unsigned first, unsigned second, unsigned length);
int PortSram_AutosaveFinish(int serialized);
#endif
