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
#endif
