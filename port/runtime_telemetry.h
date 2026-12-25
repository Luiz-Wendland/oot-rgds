#ifndef RGDS_RUNTIME_TELEMETRY_H
#define RGDS_RUNTIME_TELEMETRY_H
#include <stdint.h>
struct RgdsFrameClock;
struct RgdsRuntimeAudio;
/* One process-owned report stream. Call begin once, then once per
 * successful game step. Only reporting windows are reset; scheduling
 * state and cumulative renderer counters are never modified. */
void rgds_runtime_report_begin(uint64_t now);
void rgds_runtime_report_update(struct RgdsFrameClock *clock,struct RgdsRuntimeAudio *a,
                                unsigned audio_tasks,uint32_t underruns,uint32_t drops);
/* R2-071/OP-04 gate: RGDS_P3_TELEMETRY=0 (or profile performance/benchmark)
 * suppresses periodic stderr schema windows and PCM signal scans while
 * keeping error/crash logs, underrun/drop counters, and the existing
 * schema unchanged when enabled (default 1). */
int rgds_p3_telemetry_enabled(void);
void rgds_p3_telemetry_reload(void);
#endif
