/* carview only: what the engine files reference and a single picture does not need. Reaching one is an error, except the log. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

void OSReport(const char *format, ...) { va_list a; va_start(a, format); vprintf(format, a); va_end(a); }
void OSPanic(const char *file, int line, const char *format, ...) {
    va_list a; va_start(a, format); fprintf(stderr, "panic %s:%d ", file, line); vfprintf(stderr, format, a); va_end(a); abort();
}
unsigned av_system_flags, av_system_fifo_size, __OSBusClock = 162000000;
#define NOT_HERE(name) void name(void) { fprintf(stderr, "carview: %s called\n", #name); abort(); }
NOT_HERE(ARGetDMAStatus) NOT_HERE(ARStartDMA) NOT_HERE(VIGetRetraceCount) NOT_HERE(VIWaitForRetrace) NOT_HERE(VISetNextFrameBuffer)
NOT_HERE(VISetBlack) NOT_HERE(GXResetWriteGatherPipe) NOT_HERE(DVDReadPrio) NOT_HERE(DVDOpen) NOT_HERE(DVDClose)
void *av_system_alloc_lc_blocks(unsigned count) { return 0; }
int av_system_count_free_lc_blocks(void) { return 0; }
