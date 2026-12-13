// Console harness that drives the shipping UProfCollector exactly as the GUI
// does, so the rolling-collection + drain chain can be verified without the
// elevated window.
#include "uprof.h"
#include <windows.h>
#include <cstdio>

int wmain(int argc, wchar_t** argv) {
    int seconds = (argc > 1) ? _wtoi(argv[1]) : 14;
    UProfCollector c;
    if (!c.Start(544, 3)) {
        printf("Start failed: %ls\n", c.LastError().c_str());
        return 2;
    }
    printf("started, output=%ls\n", c.OutputDir().c_str());

    int total = 0;
    for (int t = 0; t < seconds * 10; ++t) {
        std::vector<Sample> rows;
        if (c.Poll(rows)) {
            for (auto& s : rows) {
                printf("[%5.1fs] ipc=%.3f l3%%=%.2f lat=%.1f util=",
                       t / 10.0, s.ipc, s.l3MissPct, s.l3Latency);
                for (size_t i = 0; i < s.util.size(); ++i)
                    printf("%s%.0f", i ? "," : "", s.util[i]);
                printf("\n");
            }
            total += (int)rows.size();
        }
        Sleep(100);
    }
    c.Stop();
    printf("total samples drained = %d\n", total);
    return total > 0 ? 0 : 3;
}
