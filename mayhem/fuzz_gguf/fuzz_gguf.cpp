// Fuzzes GGUF model loading as the CLI tools do it: the input is written to a scratch file and opened
// through gguf-weights.h's gf_load (mmap + ggml's gguf_init_from_file with no_alloc, tensor table),
// then dit.h's dit_ggml_load_config (acestep-dit.* config readers, upstream fix 7eb27775fd) and
// bpe.h's load_bpe_from_gguf (tokenizer.ggml.tokens / merges arrays). No graph is executed.
#include "bpe.h"
#include "dit.h"

#include <cstdlib>
#include <string>
#include <unistd.h>

static std::string g_path;

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    const char * tmp = getenv("TMPDIR");
    std::string  tpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/fuzz_gguf_XXXXXX";
    int          fd  = mkstemp(&tpl[0]);
    if (fd < 0) {
        abort();
    }
    close(fd);
    g_path = tpl;
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    // the scratch file is rewritten (truncated) for every input, so no state carries over
    FILE * f = fopen(g_path.c_str(), "wb");
    if (!f) {
        abort();
    }
    if (size && fwrite(data, 1, size, f) != size) {
        abort();
    }
    fclose(f);

    DiTGGMLConfig cfg = {};
    dit_ggml_load_config(&cfg, g_path.c_str());

    BPETokenizer tok;
    if (load_bpe_from_gguf(&tok, g_path.c_str())) {
        std::vector<int> ids = bpe_encode(&tok, "Hello world, <|endoftext|> caf\xC3\xA9 123", true);
        (void) ids;
    }
    return 0;
}
