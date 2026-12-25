#include "ultra64.h"
#include "native_audio.h"

AudioContext gAudioCtx;
static RgdsAudioTable sequences = { {2,0,0,{0}}, {{16,12,0,0,0,0,0},{0,0,0,0,0,0,0}} };
static u8 stream[] = {0xff,0xfe,0,1, 0,2,0x7f,0xff, 0xff,0xff,0,0};

int main(void) {
    AdsrState a = {0};
    EnvelopePoint native = {1,32767};
    gAudioCtx.sequenceTable = (AudioTable*)&sequences;
    gAudioCtx.audioBufferParameters.numSequencePlayers = 1;
    gAudioCtx.audioBufferParameters.ticksPerUpdateScaled = 1.0f;
    gAudioCtx.seqPlayers[0].seqData = stream;
    gAudioCtx.seqPlayers[0].seqId = 1;
    a.envelope = (EnvelopePoint *)stream;
    a.action.s.state = ADSR_STATE_INITIAL;
    if (rgds_audio_envelope(&a) != 0.5f || a.envIndex != 2 || (u8 *)a.envelope != stream) return 1;
    if (rgds_audio_envelope(&a) != 1.0f || a.action.s.state != ADSR_STATE_LOOP) return 2;
    if (rgds_audio_envelope(&a) != 1.0f || a.action.s.state != ADSR_STATE_HANG) return 3;
    stream[3] = 0;
    a.action.s.state = ADSR_STATE_INITIAL;
    if (rgds_audio_envelope(&a) || a.action.s.state != ADSR_STATE_DISABLED) return 4;
    stream[3] = 3;
    a.action.s.state = ADSR_STATE_INITIAL;
    if (rgds_audio_envelope(&a) || a.action.s.state != ADSR_STATE_DISABLED) return 5;
    a.envelope = &native;
    a.current = 0;
    a.action.s.state = ADSR_STATE_INITIAL;
    return rgds_audio_envelope(&a) != 1.0f || a.envIndex != 1;
}
