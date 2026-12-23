// Fuzzes the MP3 encoder (mp3/mp3enc*.h) through audio_encode_mp3: input = 1 byte sample-rate
// selector, 1 byte bitrate selector, then planar stereo float samples from the input.
//
// Precondition (audio_encode_mp3 is fed decoder/VAE output, see audio-io.h: "caller is responsible"
// for normalizing): samples are finite and about [-1, 1]. The harness maps non-finite samples to 0
// and clamps to [-1, 1]; raw NaN/Inf/1e30 reach mp3enc's float-to-int casts and bit writer, which is
// outside what any caller produces.
//
// Throughput: profiled, the encoder's cost is per 1152-sample frame (~7 ms/frame at -O1 + ASan, in
// the bit-allocation search mp3enc_pair_bits/choose_table/calc_noise, plus audio_resample for the
// non-MPEG1 rates, which upsamples to 44100), not per-call setup (a 1-frame call costs the same as
// the first frame of a long one). The harness caps the clip at ~4 MP3 frames at the encoder's rate
// (T scaled by sr/44100), which keeps every frame-level path (granule/reservoir carry-over between
// frames) in reach while cutting the time per exec several-fold. Clips of seconds are not needed to
// reach the parser/bit-writer code; the multi-thread chunking only starts at ~4 s.
#include "audio-io.h"

#include <cmath>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    static const int rates[] = { 32000, 44100, 48000, 22050, 8000 };
    static const int kbps[]  = { 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 };
    if (size < 2 + 2 * sizeof(float)) {
        return -1;  // need at least one stereo sample
    }
    int sr = rates[data[0] % (sizeof(rates) / sizeof(rates[0]))];
    int br = kbps[data[1] % (sizeof(kbps) / sizeof(kbps[0]))];

    size_t n = (size - 2) / sizeof(float);
    int    T = (int) (n / 2);  // samples per channel
    int Tmax = (int) ((int64_t) 4 * 1152 * sr / 44100);
    if (T > Tmax) {
        T = Tmax;
    }
    // planar layout: ch0 = pcm[0..T), ch1 = pcm[T..2T), taken from the input after the header
    std::vector<float> pcm((size_t) T * 2);
    memcpy(pcm.data(), data + 2, pcm.size() * sizeof(float));
    for (float & v : pcm) {
        v = std::isfinite(v) ? std::fmax(-1.0f, std::fmin(1.0f, v)) : 0.0f;
    }

    std::string mp3 = audio_encode_mp3(pcm.data(), T, sr, br);
    (void) mp3;
    return 0;
}
