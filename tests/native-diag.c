#include "native_diag.h"
#include <signal.h>
int main(int argc,char**argv){if(!rgds_diag_install())return 1;rgds_diag_stage(DIAG_UPDATE);rgds_diag_tick(230);(void)argv;if(argc>1)__builtin_trap();raise(SIGSEGV);return 2;}
