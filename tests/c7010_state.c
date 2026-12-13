/* SPDX-License-Identifier: Artistic-2.0
 * Copyright (c) 2026 Bengt-Ove Peltz / O2EM-NG.
 * Public-API state validation using generated data, not C7010 firmware.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "c7010.h"
#include "c7010_pal.h"

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

static void quiet_log(const char *message) { (void)message; }

/* deterministic instruction lengths of 1-3 machine cycles */
static unsigned int next_cycles(unsigned long *seed)
{
    *seed = *seed * 1103515245UL + 12345UL;
    return 1u + (unsigned int)((*seed >> 16) % 3u);
}

/* The beam T1 edges must match the reference derived from an absolute
 * cycle counter, and must continue identically after a state load. */
static int check_beam(void)
{
    unsigned char *state = (unsigned char *)malloc(C7010_StateSize());
    unsigned char edges[4096];
    unsigned long seed = 1, seed_at_save = 0, total = 0;
    int ref_last = -1, i;

    if (!state)
        return 0;
    C7010_BeamReset();
    C7010_T1EdgeReset();
    for (i = 0; i < 200000; ++i)
    {
        C7010PalPhase p;
        unsigned int cyc;
        int ref_edge, edge;

        C7010Pal_Compute(total, &p);
        ref_edge = ref_last > 0 && !p.t1;
        ref_last = p.t1;
        edge = C7010_T1FallingEdge();
        if (edge != ref_edge)
        {
            fprintf(stderr, "FAIL beam edge mismatch at step %d\n", i);
            free(state);
            return 0;
        }
        if (i == 100000)
        {
            if (!C7010_StateSave(state, C7010_StateSize()))
            {
                free(state);
                return 0;
            }
            seed_at_save = seed;
        }
        if (i >= 100000 && i < 100000 + (int)sizeof(edges))
            edges[i - 100000] = (unsigned char)edge;
        cyc = next_cycles(&seed);
        C7010_Run8048Cycles(cyc, 7929u);
        total += cyc;
    }
    if (!C7010_StateLoad(state, C7010_StateSize()))
    {
        free(state);
        return 0;
    }
    seed = seed_at_save;
    for (i = 0; i < (int)sizeof(edges); ++i)
    {
        unsigned int cyc;
        if ((unsigned char)C7010_T1FallingEdge() != edges[i])
        {
            fprintf(stderr, "FAIL beam edge differs after load at %d\n", i);
            free(state);
            return 0;
        }
        cyc = next_cycles(&seed);
        C7010_Run8048Cycles(cyc, 7929u);
    }
    free(state);
    return 1;
}

int main(void)
{
    unsigned char firmware[8192];
    unsigned char *saved, *roundtrip, *corrupt;
    size_t i, size;

    C7010_SetLogCallback(quiet_log);
    C7010_Unload();
    CHECK(!C7010_ConfigureForCartridge(0));
    CHECK(!C7010_IsActive());
    CHECK(C7010_ConfigureForCartridge(0x77066338u));
    CHECK(C7010_IsActive());
    for (i = 0; i < sizeof(firmware); ++i)
        firmware[i] = (unsigned char)(i * 37u + 11u);
    CHECK(!C7010_LoadFirmwareData(firmware, sizeof(firmware) - 1));
    CHECK(C7010_LoadFirmwareData(firmware, sizeof(firmware)));
    C7010_Reset();
    CHECK(check_beam());
    C7010_Reset();

    size = C7010_StateSize();
    saved = (unsigned char *)malloc(size);
    roundtrip = (unsigned char *)malloc(size);
    corrupt = (unsigned char *)malloc(size);
    CHECK(saved && roundtrip && corrupt);
    CHECK(C7010_StateSave(saved, size));
    CHECK(memcmp(saved, "C7S1", 4) == 0);
    CHECK(C7010_StateValidate(saved, size));
    CHECK(C7010_StateLoad(saved, size));
    CHECK(C7010_StateSave(roundtrip, size));
    CHECK(memcmp(saved, roundtrip, size) == 0);

    memcpy(corrupt, saved, size);
    corrupt[size - 1] ^= 1;
    CHECK(!C7010_StateValidate(corrupt, size));
    CHECK(!C7010_StateLoad(corrupt, size));
    CHECK(!C7010_StateLoad(saved, size - 1));
    CHECK(C7010_StateSave(roundtrip, size));
    CHECK(memcmp(saved, roundtrip, size) == 0);

    firmware[0] ^= 1;
    CHECK(C7010_LoadFirmwareData(firmware, sizeof(firmware)));
    CHECK(!C7010_StateValidate(saved, size));
    CHECK(!C7010_StateLoad(saved, size));
    firmware[0] ^= 1;
    CHECK(C7010_LoadFirmwareData(firmware, sizeof(firmware)));
    CHECK(C7010_StateLoad(saved, size));

    free(corrupt);
    free(roundtrip);
    free(saved);
    C7010_Unload();
    CHECK(!C7010_IsActive());
    puts("PASS C7010 detection, state round-trip, corruption/short-buffer rejection, firmware binding, beam T1 edges and their save-state continuity");
    return 0;
}
