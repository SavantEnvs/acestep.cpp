// Fuzzes the text side of the LM pipeline: prompt.h's parse_cot_and_lyrics (CoT/YAML metadata and
// lyrics extracted from LM output), build_cot_yaml, and the chat-template prompt builder, which runs
// bpe.h's byte-level BPE (UTF-8 decoding, GPT-2 pre-tokenizer, merges) over the parsed caption and
// lyrics and over the raw input. The tokenizer is a small fixed byte-level vocab + merges table built
// once in LLVMFuzzerInitialize (the real one comes from a multi-GB model GGUF); it is read-only after.
//
// Precondition: the text is valid UTF-8. bpe.h's utf8_codepoint reads up to 3 bytes past a lead byte
// without a bounds check. Every text the app tokenizes comes from a request JSON parsed by yyjson
// with flags 0 (src/request.cpp:234,252), which rejects invalid UTF-8, so truncated sequences never
// reach it. Inputs that are not valid UTF-8 are rejected (-1). The known utf8_codepoint overread
// and gpt2_pre_tokenize hang (pT\xE0) on such input are reported upstream-side, not fuzzed here.
#include "prompt.h"

#include <cstdint>
#include <string>

static BPETokenizer g_tok;

// Well-formed UTF-8 per RFC 3629 (no overlongs, surrogates or > U+10FFFF), as yyjson enforces.
static bool valid_utf8(const uint8_t * s, size_t n) {
    size_t i = 0;
    while (i < n) {
        uint8_t c = s[i];
        size_t  k = c < 0x80 ? 0 : (c >= 0xC2 && c <= 0xDF) ? 1 : (c >= 0xE0 && c <= 0xEF) ? 2 : (c >= 0xF0 && c <= 0xF4) ? 3 : 99;
        if (k == 99 || i + k >= n) {
            return false;
        }
        for (size_t j = 1; j <= k; j++) {
            if ((s[i + j] & 0xC0) != 0x80) {
                return false;
            }
        }
        if (c == 0xE0 && s[i + 1] < 0xA0) return false;
        if (c == 0xED && s[i + 1] > 0x9F) return false;
        if (c == 0xF0 && s[i + 1] < 0x90) return false;
        if (c == 0xF4 && s[i + 1] > 0x8F) return false;
        i += k + 1;
    }
    return true;
}

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    build_byte_encoder(g_tok.byte2str);
    int id = 0;
    for (int b = 0; b < 256; b++) {
        g_tok.vocab[g_tok.byte2str[b]] = id++;
    }
    static const char * merges[][2] = {
        { "\xC4\xA0", "t" }, { "\xC4\xA0", "a" }, { "h", "e" }, { "i", "n" }, { "r", "e" }, { "o", "n" },
        { "\xC4\xA0t", "he" }, { "e", "r" }, { "\xC4\xA0", "s" }, { "a", "t" }, { "\xC4\xA0", "w" },
        { "o", "u" }, { "e", "n" }, { "\xC4\x8A", "\xC4\x8A" }, { "\xC4\xA0", "\xC4\xA0" }, { "b", "pm" },
        { "p", "m" }, { "in", "g" }, { "\xC4\xA0", "l" }, { "\xC3\xA9", "e" },
    };
    int rank = 0;
    for (auto & m : merges) {
        g_tok.merges[std::string(m[0]) + " " + m[1]] = rank++;
        std::string joined = std::string(m[0]) + m[1];
        if (!g_tok.vocab.count(joined)) {
            g_tok.vocab[joined] = id++;
        }
    }
    g_tok.vocab["<|endoftext|>"] = id++;
    g_tok.n_vocab                = (int) g_tok.vocab.size();
    g_tok.eos_id                 = g_tok.vocab["<|endoftext|>"];
    g_tok.id_to_str.resize(g_tok.n_vocab);
    for (auto & kv : g_tok.vocab) {
        g_tok.id_to_str[kv.second] = kv.first;
    }
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    if (!valid_utf8(data, size)) {
        return -1;
    }
    std::string text((const char *) data, size);

    AcePrompt p = {};
    parse_cot_and_lyrics(text, &p);
    std::string yaml = build_cot_yaml(p);
    (void) yaml;

    std::vector<int> ids = build_lm_prompt(g_tok, p);
    (void) ids;
    std::vector<int> raw = bpe_encode(&g_tok, text, true);
    (void) raw;
    return 0;
}
