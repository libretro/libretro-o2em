/* SPDX-License-Identifier: Artistic-2.0 */
/* Copyright (c) 2026 Bengt-Ove Peltz / O2EM-NG. */
#ifndef C7010_H
#define C7010_H

#include <stddef.h>
#include <stdint.h>
#include <boolean.h>
#include <retro_inline.h>



/* Portable C7010 hardware and save-state interface. */


#ifdef __cplusplus
extern "C" {
#endif

typedef void (*C7010_LogFn)(const char *message);

void C7010_SetLogCallback(C7010_LogFn fn);

/* True while the loaded cartridge is the C7010. Read on every 8048
 * instruction, so it is a plain variable rather than a call. */
extern bool c7010_active;

static INLINE bool C7010_IsActive(void)
{
    return c7010_active;
}

bool C7010_ConfigureForCartridge(uint32_t cartridgeCrc);
bool C7010_LoadFirmwareData(const uint8_t *data, size_t size);

void C7010_Reset(void);
void C7010_Unload(void);

void C7010_WriteP1(uint8_t value);
void C7010_Run8048Cycles(unsigned int cycles, unsigned int frameCycles);

/*
 * PAL beam T1 tracking. The beam phase follows the 8048 cycles passed to
 * C7010_Run8048Cycles() since C7010_BeamReset() and is part of the save
 * state. C7010_T1FallingEdge() samples T1 at the current instruction
 * boundary and reports a high-to-low transition since the last sample.
 */
void C7010_BeamReset(void);
void C7010_T1EdgeReset(void);
bool C7010_T1FallingEdge(void);

/* VDC character/quad register snapshot (registers 0x00-0x7F) used for
 * display; NULL when none has been captured. Saved with the module. */
#define C7010_VDC_CHARS_SIZE 0x80
const uint8_t *C7010_VdcChars(void);
void C7010_VdcCharsCapture(const uint8_t *vdc);

bool C7010_ExternalRead(uint8_t address, uint8_t *value);
bool C7010_ExternalWrite(uint8_t address, uint8_t value);

/*
 * Portable C7010 save-state block, format "C7S1" v1.0.
 *
 * The buffer is self-contained (header, payload, CRC32) and uses explicit
 * little-endian u8/u16/u32/u64 fields. Immutable firmware is identified by
 * size and FNV-1a 64, never copied. StateLoad validates the complete buffer
 * before mutating any emulation state.
 *
 * C7010_StateSize() is constant for a given format version.
 */
size_t C7010_StateSize(void);
bool C7010_StateSave(uint8_t *data, size_t size);
bool C7010_StateValidate(const uint8_t *data, size_t size);
bool C7010_StateLoad(const uint8_t *data, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* C7010_H */
