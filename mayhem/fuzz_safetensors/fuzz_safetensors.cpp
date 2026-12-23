// Fuzzes the safetensors JSON header parser used for LoRA / LoKr adapters (src/safetensors.h).
#include "safetensors.h"

#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    // st_parse reads with strtoll/strtoull, so the header must be NUL terminated
    std::string hdr((const char *) data, size);
    STFile      st = {};
    st_parse(&st, hdr.c_str(), hdr.size());
    return 0;
}
