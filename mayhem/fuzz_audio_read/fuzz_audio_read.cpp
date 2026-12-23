// Fuzzes the audio upload decoders: WAV (wav.h), MP3 (minimp3) and the 48 kHz resampler,
// through audio-io.h's in-memory entry points (source / reference audio uploads).
#include "audio-io.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    int     T = 0, sr = 0;
    float * a = audio_read_buf(data, size, &T, &sr);
    free(a);

    int     T48 = 0;
    float * b   = audio_read_48k_buf(data, size, &T48);
    free(b);
    return 0;
}
