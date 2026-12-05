#ifndef RGDS_NATIVE_MESSAGES_H
#define RGDS_NATIVE_MESSAGES_H
enum { RGDS_MSG_JPN, RGDS_MSG_NES, RGDS_MSG_STAFF };
int PortRgds_MessageSpan(unsigned bank,const void *ptr,unsigned *offset,unsigned *length);
int PortRgds_CopyMessage(unsigned bank,unsigned offset,unsigned length,void *dst,unsigned capacity);
void PortRgds_MessageFault(const char *why,unsigned bank,unsigned value) __attribute__((noreturn));
#endif
