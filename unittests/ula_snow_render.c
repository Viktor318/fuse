/* ula_snow_render.c: frame-local fetch and deferred display tests
   Copyright (c) 2026 Fredrick Meunier

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version. */

#include "config.h"

#include <stdio.h>
#include <string.h>

#include "display.h"
#include "event.h"
#include "machine.h"
#include "memory_pages.h"
#include "periph.h"
#include "peripherals/ula_snow.h"
#include "settings.h"
#include "snapshot.h"
#include "spectrum.h"
#include "unittests.h"
#include "z80/z80.h"

#define CHECK(x) do { if( !(x) ) { \
  printf( "Snow rendering assertion at %s:%d: %s\n", __FILE__, __LINE__, #x ); \
  error = 1; goto done; } } while( 0 )

static libspectrum_word
chunk( int x, int y )
{
  int index = ( y + DISPLAY_BORDER_HEIGHT ) * DISPLAY_SCREEN_WIDTH_COLS +
              x + DISPLAY_BORDER_WIDTH_COLS;
  return display_last_screen[index] & 0xffff;
}

static void
finish_frame( void )
{
  /* spectrum_frame rebases the clock before calling display_frame. Exercise
     exactly that flush/expiry path without dispatching unrelated CPU events. */
  tstates = 0;
  display_frame();
}

static int
prepare( libspectrum_machine model )
{
  if( machine_select( model ) ) return 1;
  memset( RAM[5], 0, 0x4000 );
  if( model == LIBSPECTRUM_MACHINE_128 ) memset( RAM[7], 0, 0x4000 );
  display_refresh_all();
  finish_frame();
  return 0;
}

int
ula_snow_render_unittest( void )
{
  libspectrum_machine saved = machine_current->machine;
  static const int banks[] = { 1, 3, 5, 7 };
  static const int sources[2][4] = { { 1, 1, 5, 5 }, { 3, 3, 7, 7 } };
  int saved_rate = settings_current.frame_rate;
  int saved_late = settings_current.late_timings;
  int late, screen, bank, page, source;
  libspectrum_snap *snapshot = NULL;
  libspectrum_byte before[0x4000], data, attr;
  libspectrum_dword origin, stop;
  unsigned int n;
  int error = 0;

  ula_snow_set_observer( NULL, NULL );
  CHECK( !prepare( LIBSPECTRUM_MACHINE_48 ) );
  CHECK( ula_snow_active );
  origin = machine_current->line_times[DISPLAY_BORDER_HEIGHT] +
           4 * DISPLAY_BORDER_WIDTH_COLS - 1;
  /* A clean target becomes dirty despite no write to its normal address.
     Source bytes are captured now, not when the frame is rendered later. */
  RAM[5][19] = 0xa5; RAM[5][0x1813] = 0x47;
  memcpy( before, RAM[5], sizeof( before ) );
  tstates = origin + 3;
  ula_snow_observe( origin + 2, 0x40, 19, 0x9000, ULA_SNOW_M1 );
  CHECK( !memcmp( before, RAM[5], sizeof( before ) ) );
  CHECK( display_snow_get_chunk( 0, 0, &data, &attr ) );
  CHECK( data == 0xa5 && attr == 0x47 );
  tstates = origin + 20;
  writebyte_internal( 0x4013, 0x5a );
  writebyte_internal( 0x5813, 0x12 );
  writebyte_internal( 0x4000, 0x66 );
  writebyte_internal( 0x5800, 0x21 );
  finish_frame();
  CHECK( chunk( 0, 0 ) == 0x47a5 );
  CHECK( !display_snow_get_chunk( 0, 0, &data, &attr ) );
  finish_frame();
  CHECK( chunk( 0, 0 ) == 0x2166 );
  /* Changed overrides redraw; expiration restores without any RAM writes. */
  CHECK( !prepare( LIBSPECTRUM_MACHINE_48 ) );
  display_snow_set_chunk( 0, 0, 0x3c, 0x47 ); finish_frame();
  CHECK( chunk( 0, 0 ) == 0x473c );
  display_snow_set_chunk( 0, 0, 0xc3, 0x12 ); finish_frame();
  CHECK( chunk( 0, 0 ) == 0x12c3 );
  finish_frame();
  CHECK( chunk( 0, 0 ) == 0 );

  /* Duplicate the first committed fetch. A subsequent write behind the beam
     must alter neither this frame's first chunk nor the duplicated bytes. */
  CHECK( !prepare( LIBSPECTRUM_MACHINE_48 ) );
  RAM[5][0] = 0x11; RAM[5][0x1800] = 0x47;
  RAM[5][1] = 0x22; RAM[5][0x1801] = 0x12;
  display_refresh_main_screen();
  tstates = origin + 5;
  ula_snow_observe( origin + 4, 0x40, 0x7f, 0x9000, ULA_SNOW_M1 );
  CHECK( chunk( 0, 0 ) == 0x4711 );
  tstates = origin + 20;
  writebyte_internal( 0x4000, 0x33 );
  writebyte_internal( 0x5800, 0x43 );
  finish_frame();
  CHECK( chunk( 0, 0 ) == 0x4711 && chunk( 1, 0 ) == 0x4711 );
  finish_frame();
  CHECK( chunk( 0, 0 ) == 0x4333 && chunk( 1, 0 ) == 0x1222 );
  /* Duplication re-reads a retained address, not the rendered first byte.
     An override in that first chunk must not become the second RAM fetch. */
  CHECK( !prepare( LIBSPECTRUM_MACHINE_48 ) );
  RAM[5][0] = 0x11; RAM[5][0x1800] = 0x47;
  display_snow_set_chunk( 0, 0, 0xaa, 0x47 );
  tstates = origin + 5;
  ula_snow_observe( origin + 4, 0x40, 0, 0x9000, ULA_SNOW_M1 );
  display_snow_set_chunk( 0, 0, 0xbb, 0x12 );
  finish_frame();
  CHECK( chunk( 0, 0 ) == 0x12bb && chunk( 1, 0 ) == 0x4711 );
  finish_frame();
  CHECK( chunk( 0, 0 ) == 0x4711 && chunk( 1, 0 ) == 0 );
  writebyte_internal( 0x4000, 0 ); writebyte_internal( 0x5800, 0 );
  /* The first pair's last-frame cache may still contain snow: expiry must
     requeue it before this frame's normal fetch supplies a duplicate. */
  display_snow_set_chunk( 0, 0, 0xaa, 0x47 ); finish_frame();
  tstates = origin + 5;
  ula_snow_observe( origin + 4, 0x40, 0, 0x9000, ULA_SNOW_M1 );
  finish_frame();
  CHECK( chunk( 0, 0 ) == 0 && chunk( 1, 0 ) == 0 );

  /* Independent 2023/2026 bank table: verify actual bytes, not just the
     classifier's page number. Duplication re-reads the video page even if
     the first displayed chunk contains unrelated overridden bytes. */
  for( n = 0; n < 2; n++ ) for( late = 0; late < 2; late++ )
    for( screen = 0; screen < 2; screen++ ) for( bank = 0; bank < 4; bank++ ) {
      settings_current.late_timings = late;
      CHECK( !prepare( n ? LIBSPECTRUM_MACHINE_PLUS2 : LIBSPECTRUM_MACHINE_128 ) );
      for( page = 0; page < 8; page++ ) {
        memset( RAM[page], 0, 0x4000 );
        RAM[page][0] = 0x10 + page; RAM[page][0x1800] = 0x40 + page;
        RAM[page][19] = 0x80 + page; RAM[page][0x1813] = 0x20 + page;
      }
      writeport_internal( 0x7ffd, 0x10 | ( screen ? 8 : 0 ) | banks[bank] );
      origin = machine_current->line_times[DISPLAY_BORDER_HEIGHT] +
               4 * DISPLAY_BORDER_WIDTH_COLS - 1;
      source = sources[screen][bank];
      tstates = origin + 3;
      ula_snow_observe( origin + 2, 0xc0, 19, 0x9000, ULA_SNOW_M1 );
      CHECK( display_snow_get_chunk( 0, 0, &data, &attr ) );
      CHECK( data == 0x80 + source && attr == 0x20 + source );
      finish_frame();
      /* This is deliberately a display-history override, not another
         synthetic RAS collision in the same eight-T group. */
      display_snow_set_chunk( 0, 0, 0xee, 0xdd );
      tstates = origin + 5;
      ula_snow_observe( origin + 4, 0xc0, 19, 0x9000, ULA_SNOW_M1 );
      CHECK( display_snow_get_chunk( 1, 0, &data, &attr ) );
      CHECK( data == 0x10 + memory_current_screen );
      CHECK( attr == 0x40 + memory_current_screen );
      CHECK( RAM[source][19] == 0x80 + source );
      CHECK( RAM[source][0x1813] == 0x20 + source );
      finish_frame();
      CHECK( chunk( 0, 0 ) == 0xddee );
      CHECK( chunk( 1, 0 ) ==
             ( ( 0x40 + memory_current_screen ) << 8 ) +
               0x10 + memory_current_screen );
    }
  settings_current.late_timings = saved_late;

  /* Capture two different physical pages around a real shadow-screen switch.
     Changing the sources afterward must not retarget either override. */
  CHECK( !prepare( LIBSPECTRUM_MACHINE_128 ) );
  origin = machine_current->line_times[DISPLAY_BORDER_HEIGHT] +
           4 * DISPLAY_BORDER_WIDTH_COLS - 1;
  RAM[1][19] = 0x11; RAM[1][0x1813] = 0x21;
  RAM[3][19] = 0x33; RAM[3][0x1813] = 0x43;
  RAM[7][0] = 0x77; RAM[7][0x1800] = 0x07;
  writeport_internal( 0x7ffd, 1 );
  tstates = origin + 3;
  ula_snow_observe( origin + 2, 0xc0, 19, 0x9000, ULA_SNOW_M1 );
  tstates = origin + 7;
  writeport_internal( 0x7ffd, 9 );
  tstates = origin + 11;
  ula_snow_observe( origin + 10, 0xc0, 19, 0x9000, ULA_SNOW_M1 );
  RAM[1][19] = RAM[3][19] = 0xff;
  RAM[1][0x1813] = RAM[3][0x1813] = 0xff;
  finish_frame();
  CHECK( memory_current_screen == 7 );
  CHECK( chunk( 0, 0 ) == 0x2111 && chunk( 2, 0 ) == 0x4333 );
  finish_frame();
  CHECK( chunk( 0, 0 ) == 0x0777 && chunk( 2, 0 ) == 0 );

  /* A fast paging alias can finish before the first fetch in the next M1.
     Do not preserve an old-page byte merely because its displayed chunk has
     started: the model's first even fetch is inside this subsequent M1. This
     rejects the earlier private current-chunk paging-cache shortcut. */
  CHECK( !prepare( LIBSPECTRUM_MACHINE_128 ) );
  origin = machine_current->line_times[DISPLAY_BORDER_HEIGHT] +
           4 * DISPLAY_BORDER_WIDTH_COLS - 1;
  RAM[7][0] = 0x77; RAM[7][0x1800] = 0x47;
  RAM[5][0] = 0xaa; RAM[5][0x1800] = 0x12;
  RAM[5][1] = 0x55; RAM[5][0x1801] = 0x21;
  writeport_internal( 0x7ffd, 0x18 );
  finish_frame();
  CHECK( chunk( 0, 0 ) == 0x4777 );
  tstates = origin - 3;
  writeport( 0x3ffd, 0x10 );
  CHECK( tstates == origin + 1 && memory_current_screen == 5 );
  z80_reset( 1 ); z80.pc.w = 0x9000; z80.i = 0x40;
  writebyte_internal( 0x9000, 0 );
  event_next_event = machine_current->timings.tstates_per_frame;
  stop = tstates + 1;
  z80_do_opcodes_until( &stop, NULL );
  CHECK( tstates == origin + 5 && z80.r == 1 );
  CHECK( display_snow_get_chunk( 1, 0, &data, &attr ) );
  CHECK( data == 0xaa && attr == 0x12 );
  CHECK( RAM[5][1] == 0x55 && RAM[5][0x1801] == 0x21 );
  finish_frame();
  CHECK( chunk( 0, 0 ) == 0x12aa && chunk( 1, 0 ) == 0x12aa );
  finish_frame();
  CHECK( chunk( 1, 0 ) == 0x2155 );

  /* Frame skipping is presentation-only; stale snow must still expire. */
  CHECK( !prepare( LIBSPECTRUM_MACHINE_48 ) );
  settings_current.frame_rate = 100;
  for( n = 0; n < 4; n++ ) {
    display_snow_set_chunk( 31, 191, n + 1, 0x47 );
    finish_frame();
    CHECK( chunk( 31, 191 ) == 0x4701 + n );
    CHECK( !display_snow_get_chunk( 31, 191, &data, &attr ) );
  }
  finish_frame();
  CHECK( chunk( 31, 191 ) == 0 );
  settings_current.frame_rate = saved_rate;

  /* Reset discards pending and already-committed overrides and rebases the
     critical cursor, including after a snapshot replaces the clock. */
  z80.i = 0x3f;
  RAM[5][0] = 0x33; RAM[5][0x1800] = 0x47;
  snapshot = libspectrum_snap_alloc();
  CHECK( !snapshot_copy_to( snapshot ) );
  display_snow_set_chunk( 0, 0, 0xaa, 0x12 );
  display_snow_commit_first( 30, 191 );
  CHECK( chunk( 0, 0 ) == 0x12aa );
  display_snow_set_chunk( 31, 191, 0xff, 0x47 );
  CHECK( !snapshot_copy_from( snapshot ) );
  CHECK( !display_snow_get_chunk( 0, 0, &data, &attr ) );
  CHECK( !display_snow_get_chunk( 31, 191, &data, &attr ) );
  CHECK( z80.i == 0x3f && ula_snow_active );
  finish_frame();
  CHECK( chunk( 0, 0 ) == 0x4733 && chunk( 31, 191 ) == 0 );
  display_snow_set_chunk( 0, 0, 0xff, 0x12 );
  CHECK( !machine_reset( 0 ) );
  CHECK( !display_snow_get_chunk( 0, 0, &data, &attr ) );
  finish_frame();
  CHECK( chunk( 0, 0 ) == ( RAM[5][0] | ( RAM[5][0x1800] << 8 ) ) );
  ula_snow_set_observer( NULL, NULL );
  CHECK( ula_snow_active );
  display_snow_set_chunk( 0, 0, 0xff, 0x12 );
  CHECK( !machine_select( LIBSPECTRUM_MACHINE_PLUS3 ) );
  CHECK( !ula_snow_active );
  CHECK( !display_snow_get_chunk( 0, 0, &data, &attr ) );
 done:
  if( snapshot ) libspectrum_snap_free( snapshot );
  settings_current.frame_rate = saved_rate;
  settings_current.late_timings = saved_late;
  ula_snow_set_observer( NULL, NULL );
  if( machine_select( saved ) ) error++;
  return error;
}
