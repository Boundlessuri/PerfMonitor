// Console harness that links the shipping parser (uprof.cpp) and runs it against
// a report-timeseries.csv. Built without the elevated manifest so it can be
// driven from an ordinary shell.
#include "../src/uprof.h"
#include <cstdio>
#include <string>

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        printf("usage: parsetest <report-timeseries.csv>\n");
        return 64;
    }
    std::vector<Sample> samples;
    int cores = 6;
    std::string diag;
    bool ok = ParseTimeseriesCsv(argv[1], samples, cores, diag);

    printf("ok=%d cores=%d samples=%zu\n", (int)ok, cores, samples.size());
    printf("diag=%s\n", diag.c_str());
    for (size_t i = 0; i < samples.size() && i < 4; ++i) {
        printf("[%zu] ipc=%.3f l3miss=%.0f l3%%=%.2f lat=%.1f util=",
               i, samples[i].ipc, samples[i].l3Miss,
               samples[i].l3MissPct, samples[i].l3Latency);
        for (size_t c = 0; c < samples[i].util.size(); ++c)
            printf("%s%.1f", c ? "," : "", samples[i].util[c]);
        printf("\n");
    }
    return ok ? 0 : 2;
}
