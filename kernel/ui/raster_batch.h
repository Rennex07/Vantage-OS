#pragma once
#include <vantage/kernel/parallel.h>

/* Callbacks own disjoint rows or columns and return before the next pass.
 * Small regions run locally to avoid dispatch overhead. */
static inline void raster_batch(uint32_t pixels, parallel_job job, void* context) {
#ifndef VANTAGE_SIM
    if (pixels >= 32768) {
        if (!parallel_run(job, context))
            parallel_halt("[ERR] Parallel canvas operation failed\n");
        return;
    }
#else
    (void)pixels;
#endif
    job(0, 1, context);
}
