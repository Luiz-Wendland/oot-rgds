#ifndef RGDS_NATIVE_DIAG_H
#define RGDS_NATIVE_DIAG_H
enum RgdsDiagStage { DIAG_BOOT=1,DIAG_MAIN,DIAG_AUDIO_INIT,DIAG_GRAPH,DIAG_INPUT,DIAG_UPDATE,DIAG_RECORD,DIAG_DRAW,DIAG_WAIT,DIAG_AUDIO_TASK,DIAG_PRESENT,DIAG_SHUTDOWN,DIAG_PROBE };
int rgds_diag_install(void);
void rgds_diag_stage(enum RgdsDiagStage stage);
void rgds_diag_tick(unsigned tick);
#endif
