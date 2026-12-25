#ifndef RGDS_P3_GATE_H
#define RGDS_P3_GATE_H
#include <string.h>
/* Pure environment parsers shared by the Phase III diagnostic and
 * telemetry gates. Keeping the parser pure lets host fixtures check the
 * exact precedence without mutating process environment or global state.
 * Default behavior is the pre-existing verbose schema (telemetry=1,
 * diagnostics=0); reduced-overhead profiles are explicit opt-in. */
static inline int rgds_p3_telemetry_parse(const char *telemetry,const char *profile){
    if(telemetry&&!strcmp(telemetry,"0"))return 0;
    if(telemetry&&!strcmp(telemetry,"1"))return 1;
    if(profile&&(!strcmp(profile,"performance")||!strcmp(profile,"benchmark")||
                 !strcmp(profile,"low_overhead")))return 0;
    return 1;
}
static inline int rgds_p3_diag_parse(const char *diag,const char *profile){
    if(diag&&!strcmp(diag,"1"))return 1;
    if(diag&&!strcmp(diag,"0"))return 0;
    return profile&&!strcmp(profile,"diagnostic");
}
#endif
