#ifndef RGDS_NATIVE_SAVE_SESSION_H
#define RGDS_NATIVE_SAVE_SESSION_H
/* PI device offset, never a process address or a host pointer. */
#define SRAM_DEVICE_ADDR 0x08000000u
struct PlayState;
void rgds_save_session_open(int slot);
void PortRgds_AutosaveSessionClosed(void);
void PortRgds_AutosaveAtSafePoint(struct PlayState *play, int exiting);
int PortRgds_AutosaveSerialize(struct PlayState *play, unsigned char expectedFileNum);
#endif
