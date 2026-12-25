/* ula_snow.c: independent refresh collision oracle
   Copyright (c) 2026 Fredrick Meunier

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version. */

#include "config.h"

#include <stdio.h>
#include <string.h>

#include "display.h"
#include "machine.h"
#include "peripherals/ula_snow.h"
#include "settings.h"
#include "unittests.h"

static int
same_fetch( ula_snow_fetch a, ula_snow_fetch b )
{
  return a.effect == b.effect && a.line == b.line && a.column == b.column &&
         a.page == b.page && a.pixel_offset == b.pixel_offset &&
         a.attr_offset == b.attr_offset;
}

/* Build the reference addresses by placing individual screen-coordinate bits,
   independently of the production mask/shift expressions. */
static libspectrum_word
pixel_address( unsigned int x, unsigned int y )
{
  static const unsigned int positions[] = { 8, 9, 10, 5, 6, 7, 11, 12 };
  unsigned int bit;
  libspectrum_word address = x;
  for( bit = 0; bit < 8; bit++ )
    if( y & ( 1u << bit ) ) address |= 1u << positions[bit];
  return address;
}

static int
check_profile( ula_snow_context context, int banked, int late )
{
  static const int banks[] = { 1, 3, 5, 7 };
  static const int sources[4][2] = { { 1, 3 }, { 1, 3 }, { 5, 7 }, { 5, 7 } };
  ula_snow_fetch *oracle, actual, expected, early;
  ula_snow_context shifted;
  unsigned int row, cell, time, r, i, phase, screen, bank;
  int eligible, failed = 0;
  libspectrum_word pixel, attr;

  oracle = libspectrum_new0( ula_snow_fetch, context.frame_length );
  for( bank = 0; bank < 4; bank++ ) {
    if( !banked && banks[bank] != 5 ) continue;
    for( screen = 0; screen < ( banked ? 2u : 1u ); screen++ ) {
      context.refresh_page = banks[bank];
      context.screen_page = screen ? 7 : 5;
      memset( oracle, 0, context.frame_length * sizeof( *oracle ) );
      /* An event schedule, not a modulo-based classifier: enumerate 16 ULA
         groups on each display row, inserting third/fifth cycle collisions. */
      for( row = 0; row < 192; row++ ) {
        for( cell = 0; cell < 32; cell += 2 ) {
          time = context.screen_start + row * context.line_length + cell * 4;
          pixel = pixel_address( cell, row );
          attr = 6144 + ( row / 8 ) * 32 + cell;
          expected.effect = ULA_SNOW_REPLACE;
          expected.line = row; expected.column = cell;
          expected.page = banked ? sources[bank][screen] : 5;
          expected.pixel_offset = ( pixel / 128 ) * 128 + 19;
          expected.attr_offset = ( attr / 128 ) * 128 + 19;
          oracle[time + 2] = expected;
          expected.effect = ULA_SNOW_DUPLICATE;
          expected.column = cell + 1; expected.page = context.screen_page;
          expected.pixel_offset = pixel; expected.attr_offset = attr;
          oracle[time + 4] = expected;
        }
      }
      for( time = 0; time < context.frame_length; time++ ) {
        actual = ula_snow_classify( &context, time, 0x40, 0x93 );
        if( !same_fetch( actual, oracle[time] ) ) { failed = 1; goto done; }
        if( late && time ) {
          shifted = context; shifted.screen_start--;
          early = ula_snow_classify( &shifted, time - 1, 0x40, 0x93 );
          if( !same_fetch( actual, early ) ) { failed = 2; goto done; }
        }
      }
      /* All I values, mapped-page parities, missing RAM and contention flag.
         Probe every fetch phase; no instruction-PC eligibility is involved. */
      for( i = 0; i < 256; i++ ) {
        for( phase = 0; phase < 8; phase++ ) {
          time = context.screen_start + phase;
          eligible = ( i / 64 == 1 || ( banked && i / 64 == 3 ) );
          actual = ula_snow_classify( &context, time, i, 0x93 );
          expected = oracle[time];
          if( !eligible ) memset( &expected, 0, sizeof( expected ) );
          if( !same_fetch( actual, expected ) ) { failed = 3; goto done; }
          shifted = context; shifted.refresh_contended = 0;
          actual = ula_snow_classify( &shifted, time, i, 0x93 );
          if( actual.effect ) { failed = 4; goto done; }
          shifted = context; shifted.refresh_page--;
          actual = ula_snow_classify( &shifted, time, i, 0x93 );
          if( actual.effect ) { failed = 5; goto done; }
          shifted.refresh_page = -1;
          actual = ula_snow_classify( &shifted, time, i, 0x93 );
          if( actual.effect ) { failed = 6; goto done; }
        }
      }
      /* Exhaust R, every screen row and pair; in particular preserve address
         bit 7 at third/attribute-row boundaries, ignore R bit 7, and never
         substitute R into duplicate fetches. */
      for( row = 0; row < 192; row++ ) {
        for( cell = 0; cell < 32; cell += 2 ) {
          for( r = 0; r < 256; r++ ) {
            time = context.screen_start + row * context.line_length + cell * 4;
            expected = oracle[time + 2];
            expected.pixel_offset = ( expected.pixel_offset / 128 ) * 128 + r % 128;
            expected.attr_offset = ( expected.attr_offset / 128 ) * 128 + r % 128;
            actual = ula_snow_classify( &context, time + 2, 0x40, r );
            if( !same_fetch( actual, expected ) ) { failed = 7; goto done; }
            actual = ula_snow_classify( &context, time + 4, 0x40, r );
            if( !same_fetch( actual, oracle[time + 4] ) ) { failed = 8; goto done; }
          }
        }
      }
    }
  }
  actual = ula_snow_classify( &context, context.frame_length, 0x40, 0 );
  if( actual.effect ) failed = 9;
 done:
  if( failed )
    printf( "ULA snow oracle failed: machine=%d late=%d check=%d "
            "time=%u refresh_page=%d screen=%d effect=%d line=%u col=%u\n",
            context.machine, late, failed, (unsigned int)time,
            context.refresh_page, context.screen_page, actual.effect,
            actual.line, actual.column );
  libspectrum_free( oracle );
  return !!failed;
}

int
ula_snow_unittest( void )
{
  static const libspectrum_machine supported[] = {
    LIBSPECTRUM_MACHINE_16, LIBSPECTRUM_MACHINE_48,
    LIBSPECTRUM_MACHINE_128, LIBSPECTRUM_MACHINE_PLUS2
  };
  ula_snow_context context;
  ula_snow_fetch fetch;
  unsigned int model, time;
  int late, error = 0, banked;

  /* Confirm the runtime line-time convention without modifying the machine. */
  if( machine_current->line_times[DISPLAY_BORDER_HEIGHT] +
      4 * DISPLAY_BORDER_WIDTH_COLS !=
      libspectrum_timings_top_left_pixel( machine_current->machine ) +
      (libspectrum_dword)settings_current.late_timings ) return 1;
  for( model = 0; model < 4; model++ ) {
    context.machine = supported[model];
    ula_snow_context_set_line_length( &context,
      libspectrum_timings_tstates_per_line( context.machine ) );
    context.frame_length = libspectrum_timings_tstates_per_frame( context.machine );
    context.refresh_contended = 1;
    banked = model >= 2;
    for( late = 0; late < 2; late++ ) {
      /* Published first six-T contention slots. An independently clocked
         ULA/Z80 reference places the T4 triggers two/four T later; see the
         qualification report. This is not the first-pixel coordinate. */
      context.screen_start = ( banked ? 14361 : 14335 ) + late;
      if( context.screen_start !=
          libspectrum_timings_top_left_pixel( context.machine ) + late - 1 ) return 1;
      error += check_profile( context, banked, late );
    }
  }
  context.screen_start = 14336;
  ula_snow_context_set_line_length( &context, 224 );
  context.frame_length = 69888; context.refresh_page = 5;
  context.screen_page = 5;
  context.machine = LIBSPECTRUM_MACHINE_48;
  /* Late-timing Snow Hold: the independently scheduled M1s at 14335,
     14391 and 14447 produce the photographed columns 0/14/28. The photos'
     actual timing variant and binary identity remain unknown. */
  for( model = 0; model < 3; model++ ) {
    fetch = ula_snow_classify( &context, 14338 + model * 56, 0x40, 0 );
    if( fetch.effect != ULA_SNOW_REPLACE || fetch.column != model * 14 ||
        fetch.line != 0 ) error++;
  }
  context.screen_start = 14335;
  for( model = 0; model < 2; model++ ) {
    fetch = ula_snow_classify( &context, 14345 + model * 56, 0x40, 0 );
    if( fetch.effect != ULA_SNOW_REPLACE || fetch.column != 2 + model * 14 ||
        fetch.line != 0 ) error++;
  }
  ula_snow_context_set_line_length( &context, 0 );
  fetch = ula_snow_classify( &context, 14338, 0x40, 0 );
  if( fetch.effect ) error++;
  ula_snow_context_set_line_length( &context, 224 );
  context.screen_page = 6;
  fetch = ula_snow_classify( &context, 14338, 0x40, 0 );
  if( fetch.effect ) error++;
  context.screen_page = 5;
  context.refresh_page = 9;
  fetch = ula_snow_classify( &context, 14338, 0x40, 0 );
  if( fetch.effect ) error++;
  context.refresh_page = 5;
  /* Reject every other current libspectrum profile, including Amstrad ASICs,
     Pentagon, Scorpion, Timex and unqualified NTSC/128E variants. */
  for( model = LIBSPECTRUM_MACHINE_48; model <= LIBSPECTRUM_MACHINE_128E; model++ ) {
    context.machine = model;
    if( model == LIBSPECTRUM_MACHINE_16 || model == LIBSPECTRUM_MACHINE_48 ||
        model == LIBSPECTRUM_MACHINE_128 || model == LIBSPECTRUM_MACHINE_PLUS2 ) continue;
    for( late = 0; late < 2; late++ ) {
      context.screen_start = 14335 + late;
      for( time = 0; time < context.frame_length; time++ ) {
        fetch = ula_snow_classify( &context, time, 0x40, 0x7f );
        if( fetch.effect ) { error++; break; }
      }
    }
  }
  if( error ) printf( "ULA snow: %d oracle failures\n", error );
  return error;
}
