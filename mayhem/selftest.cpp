// Known-answer functional tests for the parsers/codecs fuzzed under mayhem/. Built by build.sh
// with the project's normal flags, run by test.sh. Prints "PASS <name>" / "FAIL <name>" per test.
#include "audio-io.h"
#include "request.h"
#include "safetensors.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static int n_fail = 0;
static void check(const char * name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) {
        n_fail++;
    }
}

static std::vector<float> sine(int T, int sr, float hz, float amp) {
    std::vector<float> a((size_t) T * 2);
    for (int i = 0; i < T; i++) {
        float v = amp * sinf(6.2831853f * hz * (float) i / (float) sr);
        a[i]     = v;
        a[T + i] = v;
    }
    return a;
}

int main() {
    // request JSON
    {
        AceRequest r;
        request_init(&r);
        bool ok = request_parse_json(&r, "{\"caption\":\"jazz piano\",\"bpm\":93,\"seed\":42}");
        check("request_parse_fields", ok && r.caption == "jazz piano" && r.bpm == 93 && r.seed == 42);
        std::string j = request_to_json(&r, true);
        check("request_to_json_roundtrip", j.find("jazz piano") != std::string::npos && j.find("93") != std::string::npos);
        AceRequest r2;
        request_init(&r2);
        check("request_reject_malformed", !request_parse_json(&r2, "{\"caption\": "));
        std::vector<AceRequest> v;
        bool ok2 = request_parse_json_array("[{\"caption\":\"a\"},{\"caption\":\"b\",\"bpm\":7}]", &v);
        check("request_array", ok2 && v.size() == 2 && v[0].caption == "a" && v[1].caption == "b" && v[1].bpm == 7);
    }
    // safetensors header
    {
        const char * h = "{\"__metadata__\":{\"x\":\"y\"},\"w.lora_A\":{\"dtype\":\"BF16\",\"shape\":[4,8],"
                         "\"data_offsets\":[0,64]},\"w.lora_B\":{\"dtype\":\"F32\",\"shape\":[8],\"data_offsets\":[64,96]}}";
        STFile st = {};
        bool   ok = st_parse(&st, h, strlen(h));
        check("st_parse_entries", ok && st.entries.size() == 2);
        if (ok && st.entries.size() == 2) {
            const STEntry & a = st.entries[0];
            const STEntry & b = st.entries[1];
            check("st_entry_a", a.name == "w.lora_A" && a.dtype == "BF16" && a.n_dims == 2 && a.shape[0] == 4 &&
                                    a.shape[1] == 8 && a.data_start == 0 && a.data_end == 64);
            check("st_entry_b", b.name == "w.lora_B" && b.dtype == "F32" && b.n_dims == 1 && b.shape[0] == 8 &&
                                    b.data_start == 64 && b.data_end == 96);
        }
    }
    // WAV roundtrip
    {
        const int T  = 1000;
        auto      a  = sine(T, 48000, 1000.0f, 0.5f);
        std::string w = audio_encode_wav_s16(a.data(), T, 48000);
        int       T2 = 0, sr2 = 0;
        float *   b  = audio_read_buf((const uint8_t *) w.data(), w.size(), &T2, &sr2);
        bool      ok = b && T2 == T && sr2 == 48000;
        double    err = 0;
        for (int i = 0; ok && i < 2 * T; i++) {
            err = fmax(err, fabs((double) b[i] - (double) a[i]));
        }
        check("wav_roundtrip", ok && err < 1e-3);
        free(b);
        int     T3 = 0;
        float * c  = audio_read_48k_buf((const uint8_t *) w.data(), w.size(), &T3);
        check("wav_read_48k_passthrough", c && T3 == T);
        free(c);
        // 24 kHz input must be resampled to double length
        std::string w24 = audio_encode_wav_s16(a.data(), T, 24000);
        float *     d   = audio_read_48k_buf((const uint8_t *) w24.data(), w24.size(), &T3);
        check("wav_resample_24k_to_48k", d && T3 >= 1990 && T3 <= 2010);
        free(d);
        int     Tg = 0, srg = 0;
        float * g = audio_read_buf((const uint8_t *) "RIFFgarbage", 11, &Tg, &srg);
        check("wav_reject_garbage", g == NULL);
    }
    // MP3 encode + decode
    {
        const int sr = 44100, T = sr * 2;
        auto      a  = sine(T, sr, 440.0f, 0.5f);
        std::string m = audio_encode_mp3(a.data(), T, sr, 128);
        bool        hdr = m.size() > 4 && (uint8_t) m[0] == 0xFF && ((uint8_t) m[1] & 0xE0) == 0xE0;
        check("mp3_encode_size", hdr && m.size() > 28000 && m.size() < 36000);
        int     T2 = 0, sr2 = 0;
        float * b = audio_read_buf((const uint8_t *) m.data(), m.size(), &T2, &sr2);
        bool    ok = b && sr2 == 44100 && T2 > T * 0.95 && T2 < T * 1.1;
        check("mp3_decode_format", ok);
        double e = 0;
        if (ok) {
            for (int i = T2 / 4; i < T2 / 2; i++) {
                e += (double) b[i] * b[i];
            }
            e = sqrt(e / (T2 / 4));
        }
        // sine of amplitude 0.5 has RMS 0.3536
        check("mp3_decode_energy", ok && e > 0.30 && e < 0.40);
        free(b);
    }
    printf("DONE failures=%d\n", n_fail);
    return n_fail ? 1 : 0;
}
