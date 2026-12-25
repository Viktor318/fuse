/* ula_snow.h: deterministic refresh/video collision model
   Copyright (c) 2026 Fredrick Meunier

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version. */

#ifndef FUSE_ULA_SNOW_H
#define FUSE_ULA_SNOW_H

#include <libspectrum.h>

typedef enum ula_snow_effect {
  ULA_SNOW_NONE, ULA_SNOW_REPLACE, ULA_SNOW_DUPLICATE
} ula_snow_effect;

typedef struct ula_snow_context {
  libspectrum_machine machine;
  /* Eight-T-state fetch group origin: the nominal first six-T contention
     slot, one T before the renderer's first pixel. Use line_times at the
     first screen row plus 4 * DISPLAY_BORDER_WIDTH_COLS - 1; those line
     times already include the early/late adjustment. No refresh wait is added. */
  libspectrum_dword screen_start;
  libspectrum_dword line_length, frame_length;
  /* Resolve the refresh address through the current CPU read mapping, not
     the opcode PC. Use -1 unless its source is system RAM. Physical 16K page
     numbers, not CPU slots; screen_page is the displayed physical RAM page. */
  int refresh_page, refresh_contended, screen_page;
} ula_snow_context;

typedef struct ula_snow_fetch {
  ula_snow_effect effect;
  unsigned int line, column;
  int page;
  libspectrum_word pixel_offset, attr_offset;
} ula_snow_fetch;

/* Pure classifier: no RAM reads, CPU changes, events or display state.
   time is the START of M1 T4, after actual contention waits. If the core's
   M1 timestamp is the exclusive end, pass end - 1. r is the incremented
   refresh R value. Returns all-zero output for no collision.
   DUPLICATE targets the odd column and retains the preceding even address,
   with page set to the CURRENT video bank. Consumers re-read that address;
   the first chunk's rendered/captured bytes are not the data source. */
ula_snow_fetch ula_snow_classify( const ula_snow_context *context,
                                libspectrum_dword time,
                                libspectrum_byte i, libspectrum_byte r );

/* Owner-thread diagnostic observer. The borrowed record is valid only during
   the callback; it must not execute/reset/page the emulator. NULL disables. */
typedef enum ula_snow_cycle {
  ULA_SNOW_M1, ULA_SNOW_IRQ, ULA_SNOW_NMI, ULA_SNOW_HALT
} ula_snow_cycle;

typedef struct ula_snow_refresh {
  libspectrum_dword time;
  /* M1/HALT: real fetch bus address (parked PC+1 during HALT).
     IRQ/NMI: resumed/return PC. Architectural debugger PC may differ. */
  libspectrum_word pc;
  libspectrum_byte i, r;
  ula_snow_cycle cycle;
  ula_snow_context context;
  ula_snow_fetch fetch;
} ula_snow_refresh;

typedef void (*ula_snow_observer)( const ula_snow_refresh *refresh, void *user );
/* Rendering or diagnostics need refreshes. Reset selects default-on rendering
   for supported machines; registering/stopping diagnostics cannot disable it. */
extern int ula_snow_active;
void ula_snow_reset( void );
void ula_snow_set_observer( ula_snow_observer observer, void *user );
void ula_snow_observe( libspectrum_dword time, libspectrum_byte i,
                       libspectrum_byte r, libspectrum_word pc,
                       ula_snow_cycle cycle );

#endif
