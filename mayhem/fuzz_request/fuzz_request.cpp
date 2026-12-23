// Fuzzes the generation-request JSON parser (src/request.cpp), as reached by
// ace-server request bodies and the CLI's request files.
#include "request.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    // the parser takes a C string: hand it a NUL-terminated copy
    std::string json((const char *) data, size);

    AceRequest r;
    request_init(&r);
    if (request_parse_json(&r, json.c_str())) {
        std::string out = request_to_json(&r, true);
        std::string all = request_to_json(&r, false);
        AceRequest r2;
        request_init(&r2);
        request_parse_json(&r2, all.c_str());
        FILE * f = fopen("/dev/null", "w");
        if (f) {
            request_dump(&r, f);
            fclose(f);
        }
        (void) out;
    }

    std::vector<AceRequest> v;
    request_parse_json_array(json.c_str(), &v);
    return 0;
}
