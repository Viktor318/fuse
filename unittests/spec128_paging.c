/* spec128_paging.c: classic bank-register I/O edge checks
   Copyright (c) 2026 Fredrick Meunier

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version. */

#include "config.h"

#include <stdio.h>
#include <string.h>

#include "compat.h"
#include "display.h"
#include "event.h"
#include "machine.h"
#include "memory_pages.h"
#include "periph.h"
#include "rzx.h"
#include "settings.h"
#include "snapshot.h"
#include "spectrum.h"
#include "unittests.h"
#include "z80/z80.h"

#define TEST_PROBE ( (periph_type)0x7015 )
#define TEST_CLAIM ( (periph_type)0x7016 )
#define CHECK(x) do { if( !(x) ) { \
  printf( "128 paging assertion at %s:%d: %s\n", __FILE__, __LINE__, #x ); \
  error = 1; goto done; } } while( 0 )

static int ( *saved_map )( void );
static unsigned int maps, writes, reads;
static libspectrum_dword map_time, write_time, read_time;
static libspectrum_byte seen_bank, read_value;

static int
observe_map( void )
{
  maps++;
  map_time = tstates;
  return saved_map();
}

static void
probe_write( libspectrum_word port GCC_UNUSED,
             libspectrum_byte value GCC_UNUSED )
{
  writes++;
  write_time = tstates;
  seen_bank = machine_current->ram.last_byte;
}

static libspectrum_byte
probe_read( libspectrum_word port GCC_UNUSED, libspectrum_byte *attached )
{
  reads++;
  read_time = tstates;
  *attached = 0xff;
  return read_value;
}

static const periph_port_t probe_ports[] = {
  { 0x8002, 0, probe_read, probe_write },
  { 0, 0, NULL, NULL }
};
static const periph_t probe = {
  NULL, probe_ports, 0, NULL, PERIPH_BUS_SYSTEM
};
static const periph_t claim = {
  NULL, probe_ports, 0, NULL, PERIPH_BUS_ZXBUS
};

/* Literal published contention pattern; do not use production helpers. */
static unsigned int
wait_at( libspectrum_dword time, int late )
{
  static const unsigned int waits[] = { 6, 5, 4, 3, 2, 1, 0, 0 };
  libspectrum_dword origin = 14361 + late, delta;
  if( time < origin ) return 0;
  delta = time - origin;
  if( delta / 228 >= 192 || delta % 228 >= 128 ) return 0;
  return waits[delta % 228 % 8];
}

static libspectrum_dword
io_end( libspectrum_word port, libspectrum_dword time, int late )
{
  unsigned int n;
  int slow = ( port & 0xc000 ) == 0x4000;
  if( slow ) time += wait_at( time, late );
  time++;
  if( !( port & 1 ) ) return time + wait_at( time, late ) + 3;
  for( n = 0; n < 3; n++ ) {
    if( slow ) time += wait_at( time, late );
    time++;
  }
  return time;
}

static void
prepare( libspectrum_dword time )
{
  machine_current->ram.locked = 0;
  writeport_internal( 0x7ffd, 0x10 );
  maps = writes = reads = 0;
  tstates = time;
}

/* Raw ULA/Z80 component bridge samples at half-tacts 7/9/11/13 after
   the first six-T slot. With ULA-before-CPU ordering at IORQ release, an
   integer I/O end at 4/5/6/7 has already sampled that respective byte.
   This tests the candidate fetch contract, not a physical pin calibration. */
static int
check_fetches( int late )
{
  static const libspectrum_word ports[] = { 0x7ffd, 0x3ffd, 0x7ffc, 0x3ffc };
  static const int starts[] = {
    -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,
    15, 16, 17, 126, 127, 128, 129, 227, 228, 229, 231, 232, 233,
    191 * 228 + 7, 191 * 228 + 128
  };
  libspectrum_byte before[2][0x4000], b, old_data, new_data, old_attr, new_attr;
  libspectrum_dword origin = 14361 + late, end, bitmap;
  libspectrum_word actual, expected;
  unsigned int p, n;
  int input, direction, x, y, index, error = 0;

  for( p = 0; p < 4; p++ ) for( n = 0; n < sizeof( starts ) / sizeof( starts[0] ); n++ )
    for( input = 0; input < 2; input++ ) for( direction = 0; direction < 2; direction++ ) {
      tstates = 0; machine_current->ram.locked = 0;
      writeport_internal( 0x7ffd, direction ? 0x18 : 0x10 );
      memset( RAM[5], 0xa5, 0x4000 ); memset( RAM[7], 0x5a, 0x4000 );
      memset( RAM[5] + 0x1800, 0x12, 768 );
      memset( RAM[7] + 0x1800, 0x47, 768 );
      memcpy( before[0], RAM[5], 0x4000 ); memcpy( before[1], RAM[7], 0x4000 );
      display_refresh_main_screen(); display_frame();
      tstates = origin + starts[n];
      end = io_end( ports[p], tstates, late );
      b = direction ? 0x10 : 0x18; read_value = b;
      if( input ) { CHECK( readport( ports[p] ) == b ); }
      else writeport( ports[p], b );
      CHECK( tstates == end );
      tstates = 0; display_frame();
      old_data = direction ? 0x5a : 0xa5; new_data = direction ? 0xa5 : 0x5a;
      old_attr = direction ? 0x47 : 0x12; new_attr = direction ? 0x12 : 0x47;
      for( y = 0; y < 192; y++ ) for( x = 0; x < 32; x++ ) {
        bitmap = origin + y * 228 + ( x / 2 ) * 8 + 4 + 2 * ( x & 1 );
        expected = ( end >= bitmap ? old_data : new_data ) |
                   ( ( end >= bitmap + 1 ? old_attr : new_attr ) << 8 );
        index = ( y + DISPLAY_BORDER_HEIGHT ) * DISPLAY_SCREEN_WIDTH_COLS +
                x + DISPLAY_BORDER_WIDTH_COLS;
        actual = display_last_screen[index] & 0xffff;
        if( actual != expected )
          printf( "Fetch ownership port=%04x input=%d old=%d start=%d "
                  "end=%u xy=%d,%d got=%04x expected=%04x\n", ports[p],
                  input, direction ? 7 : 5, starts[n], (unsigned int)end,
                  x, y, actual, expected );
        CHECK( actual == expected );
      }
      CHECK( !memcmp( before[0], RAM[5], 0x4000 ) );
      CHECK( !memcmp( before[1], RAM[7], 0x4000 ) );
      display_frame();
      for( y = 0; y < 192; y++ ) for( x = 0; x < 32; x++ ) {
        index = ( y + DISPLAY_BORDER_HEIGHT ) * DISPLAY_SCREEN_WIDTH_COLS +
                x + DISPLAY_BORDER_WIDTH_COLS;
        CHECK( ( display_last_screen[index] & 0xffff ) ==
               ( new_data | ( new_attr << 8 ) ) );
      }
    }
 done:
  return error;
}

static int
check_classic( libspectrum_machine model, int late )
{
  static const libspectrum_word ports[] = {
    0x7ffd, 0x3ffd, 0x1ffd, 0x4001, 0x0001, 0x7ffc, 0x3ffc, 0x0000
  };
  unsigned int p, n;
  int capabilities, error = 0, offset;
  libspectrum_dword start, end, early, stop;
  libspectrum_byte b;

  settings_current.late_timings = late;
  if( machine_select( model ) ) return 1;
  capabilities = machine_current->capabilities;
  /* Keep the real mapper and ULA, but exclude optional port responders.
     The probe drives reads before the ULA; its writes follow the mapper. */
  periph_clear();
  periph_activate_type( PERIPH_TYPE_128_MEMORY, 1 );
  periph_activate_type( TEST_PROBE, 1 );
  periph_activate_type( PERIPH_TYPE_ULA, 1 );
  saved_map = machine_current->memory_map;
  machine_current->memory_map = observe_map;
  for( p = 0; p < sizeof( ports ) / sizeof( ports[0] ); p++ ) {
    for( n = 0; n < 12; n++ ) {
      start = n == 0 ? 100 : n == 11 ? 70904 : 14358 + late + n;
      prepare( start );
      end = io_end( ports[p], start, late );
      early = start + ( ( ports[p] & 0xc000 ) == 0x4000 ? wait_at( start, late ) : 0 ) + 1;
      offset = rzx_instructions_offset;
      writeport( ports[p], 0x11 );
      CHECK( rzx_instructions_offset == offset );
      CHECK( tstates == end && maps == 1 && map_time == end );
      CHECK( writes == 1 && write_time == early && seen_bank == 0x10 );
      CHECK( machine_current->ram.last_byte == 0x11 );
      CHECK( machine_current->ram.current_page == 1 );

      /* Readback preserves the sampled byte and legacy response dispatch;
         only the bank register waits for completion. */
      prepare( start ); read_value = 0x13;
      b = readport( ports[p] );
      CHECK( rzx_instructions_offset == offset );
      CHECK( b == 0x13 && reads == 1 && read_time == end - 1 );
      CHECK( tstates == end && maps == 1 && map_time == end );
      CHECK( writes == 1 && write_time == end - 1 && seen_bank == 0x10 );
      CHECK( machine_current->ram.last_byte == b );
    }
  }

  /* Actual ED OUT instructions keep both M1s, R/RZX accounting and the
     independently computed I/O duration, not just direct port callers. */
  for( p = 0; p < sizeof( ports ) / sizeof( ports[0] ); p++ ) {
    start = 14359 + late;
    prepare( start );
    z80_reset( 1 ); z80.pc.w = 0x9000; z80.sp.w = 0xb000;
    z80.bc.w = ports[p]; z80.af.b.h = 0x11; z80.i = 0x3f;
    writebyte_internal( 0x9000, 0xed );
    writebyte_internal( 0x9001, 0x79 );
    event_next_event = machine_current->timings.tstates_per_frame;
    offset = rzx_instructions_offset;
    end = io_end( ports[p], start + 8, late );
    stop = start + 1;
    z80_do_opcodes_until( &stop, NULL );
    CHECK( tstates == end && maps == 1 && map_time == end );
    CHECK( z80.pc.w == 0x9002 && z80.r == 2 );
    CHECK( rzx_instructions_offset == offset );
    CHECK( machine_current->ram.last_byte == 0x11 );
    prepare( start ); read_value = 0x13;
    z80_reset( 1 ); z80.pc.w = 0x9000; z80.sp.w = 0xb000;
    z80.bc.w = ports[p]; z80.i = 0x3f;
    writebyte_internal( 0x9000, 0xed );
    writebyte_internal( 0x9001, 0x78 );
    event_next_event = machine_current->timings.tstates_per_frame;
    offset = rzx_instructions_offset;
    stop = start + 1;
    z80_do_opcodes_until( &stop, NULL );
    CHECK( tstates == end && maps == 1 && map_time == end );
    CHECK( read_time == end - 1 && write_time == end - 1 );
    CHECK( seen_bank == 0x10 && machine_current->ram.last_byte == 0x13 );
    CHECK( z80.pc.w == 0x9002 && z80.r == 2 && z80.af.b.h == 0x13 );
    CHECK( rzx_instructions_offset == offset );
  }

  CHECK( !check_fetches( late ) );
  {
    libspectrum_byte data, attr;
    tstates = 14365 + late;
    writeport_internal( 0x7ffd, 0x18 );
    CHECK( memory_current_screen == 7 );
    CHECK( !display_snow_get_chunk( 0, 0, &data, &attr ) );
  }

  /* Untimed host/debugger operations stay immediate; peeks do not page. */
  prepare( 100 );
  writeport_internal( 0x3ffd, 0x19 );
  CHECK( maps == 1 && map_time == 100 && tstates == 100 );
  CHECK( writes == 1 && seen_bank == 0x19 );
  CHECK( machine_current->ram.current_page == 1 );
  maps = 0; read_value = 0x10;
  CHECK( readport_internal( 0x3ffd ) == 0x10 );
  CHECK( !maps && tstates == 100 && machine_current->ram.last_byte == 0x19 );

  /* Even read aliases retain the ULA's sampled/driven value, not the probe's
     competing byte. Their canonical writeback still latches only at the end. */
  periph_activate_type( TEST_PROBE, 0 );
  periph_activate_type( TEST_PROBE, 1 ); /* Now follows the real ULA. */
  prepare( 100 ); read_value = 0x13;
  b = readport_internal( 0x3ffc );
  maps = writes = reads = 0;
  CHECK( readport( 0x3ffc ) == b );
  CHECK( maps == 1 && map_time == 104 && tstates == 104 );
  CHECK( read_time == 103 && write_time == 103 && seen_bank == 0x10 );
  CHECK( machine_current->ram.last_byte == b );

  /* Bit 5 inhibits subsequent clocked and untimed updates, not other devices. */
  prepare( 100 );
  writeport( 0x7ffd, 0x3b );
  CHECK( map_time == 104 && machine_current->ram.locked );
  CHECK( machine_current->ram.current_page == 3 );
  maps = 0;
  writeport( 0x3ffd, 0x10 ); writeport_internal( 0x7ffd, 0x10 );
  CHECK( !maps && machine_current->ram.last_byte == 0x3b );
  read_value = 0x10;
  CHECK( readport( 0x3ffd ) == 0x10 );
  CHECK( !maps && machine_current->ram.last_byte == 0x3b );
  {
    libspectrum_byte data, attr;
    prepare( 0 ); writeport_internal( 0x7ffd, 0x30 );
    tstates = 14361 + late; maps = 0;
    writeport( 0x3ffd, 0x18 );
    CHECK( !maps && memory_current_screen == 5 );
    CHECK( !display_snow_get_chunk( 0, 0, &data, &attr ) );
  }

  prepare( 100 );
  writeport( 0x7fff, 0x13 ); writeport( 0xfffd, 0x13 );
  CHECK( !maps && machine_current->ram.last_byte == 0x10 );

  /* A claimed transfer must not leave a deferred motherboard write behind. */
  machine_current->capabilities |= LIBSPECTRUM_MACHINE_CAPABILITY_ZXBUS;
  periph_activate_type( TEST_CLAIM, 1 );
  prepare( 100 ); /* Claimed too: establish the bank directly for this case. */
  machine_current->ram.last_byte = 0x10;
  CHECK( !saved_map() );
  maps = writes = 0;
  writeport( 0x7ffd, 0x13 );
  CHECK( !maps && writes == 1 && machine_current->ram.last_byte == 0x10 );
  maps = reads = writes = 0; read_value = 0x13;
  CHECK( readport( 0x7ffd ) == 0x13 );
  CHECK( !maps && reads == 1 && writes == 1 );
  CHECK( machine_current->ram.last_byte == 0x10 );
  {
    libspectrum_byte data, attr;
    tstates = 14361 + late;
    writeport( 0x3ffd, 0x18 );
    CHECK( memory_current_screen == 5 );
    CHECK( !display_snow_get_chunk( 0, 0, &data, &attr ) );
    tstates = 14361 + late; read_value = 0x18;
    CHECK( readport( 0x3ffd ) == 0x18 );
    CHECK( memory_current_screen == 5 );
    CHECK( !display_snow_get_chunk( 0, 0, &data, &attr ) );
  }

 done:
  machine_current->capabilities = capabilities;
  periph_activate_type( TEST_CLAIM, 0 );
  periph_activate_type( TEST_PROBE, 0 );
  machine_current->memory_map = saved_map;
  saved_map = NULL;
  return error;
}

static int
check_lifecycle( void )
{
  libspectrum_snap *saved = NULL, *decoded = NULL;
  libspectrum_byte *buffer = NULL, data, attr;
  size_t length = 0;
  int flags = 0, error = 0;

  settings_current.late_timings = 0;
  CHECK( !machine_select( LIBSPECTRUM_MACHINE_128 ) );
  tstates = 100;
  writeport( 0x3ffd, 0x11 );
  saved = libspectrum_snap_alloc(); decoded = libspectrum_snap_alloc();
  CHECK( saved && decoded && !snapshot_copy_to( saved ) );
  CHECK( !libspectrum_snap_write( &buffer, &length, &flags, saved,
                                 LIBSPECTRUM_ID_SNAPSHOT_SZX, NULL, 0 ) );
  writeport_internal( 0x7ffd, 0x3b );
  CHECK( machine_current->ram.locked && memory_current_screen == 7 );
  CHECK( !libspectrum_snap_read( decoded, buffer, length,
                                LIBSPECTRUM_ID_SNAPSHOT_SZX, NULL ) );
  CHECK( !snapshot_copy_from( decoded ) );
  CHECK( tstates == 104 && machine_current->ram.last_byte == 0x11 );
  CHECK( !machine_current->ram.locked && memory_current_screen == 5 );
  CHECK( machine_current->ram.current_page == 1 );
  tstates = 200; writeport( 0x3ffd, 0x3b );
  CHECK( machine_current->ram.locked );
  CHECK( !machine_reset( 0 ) );
  CHECK( !machine_current->ram.locked );
  tstates = 100; writeport( 0x3ffd, 0x13 );
  CHECK( tstates == 104 && machine_current->ram.last_byte == 0x13 );

  /* Partial normal fetch history is frame-local too: snapshots serialize
     architectural state, not a half-old/half-new display byte. */
  memset( RAM[5], 0xa5, 0x4000 ); memset( RAM[7], 0x5a, 0x4000 );
  RAM[5][0x1800] = 0x12; RAM[7][0x1800] = 0x47;
  tstates = 0; display_refresh_main_screen(); display_frame();
  tstates = 14361; writeport( 0x3ffd, 0x18 );
  CHECK( display_snow_get_chunk( 0, 0, &data, &attr ) );
  CHECK( data == 0xa5 && attr == 0x47 );
  libspectrum_snap_free( saved ); libspectrum_snap_free( decoded );
  libspectrum_free( buffer ); buffer = NULL; length = 0;
  saved = libspectrum_snap_alloc(); decoded = libspectrum_snap_alloc();
  CHECK( saved && decoded && !snapshot_copy_to( saved ) );
  CHECK( !libspectrum_snap_write( &buffer, &length, &flags, saved,
                                 LIBSPECTRUM_ID_SNAPSHOT_SZX, NULL, 0 ) );
  writeport_internal( 0x7ffd, 0x3b );
  CHECK( !libspectrum_snap_read( decoded, buffer, length,
                                LIBSPECTRUM_ID_SNAPSHOT_SZX, NULL ) );
  CHECK( !snapshot_copy_from( decoded ) );
  CHECK( !display_snow_get_chunk( 0, 0, &data, &attr ) );
  CHECK( memory_current_screen == 7 && !machine_current->ram.locked );
  tstates = 0; display_frame(); display_frame();
  CHECK( ( display_last_screen[DISPLAY_BORDER_HEIGHT * DISPLAY_SCREEN_WIDTH_COLS +
                              DISPLAY_BORDER_WIDTH_COLS] & 0xffff ) == 0x475a );
  writeport_internal( 0x7ffd, 0x10 );
  tstates = 14361; writeport( 0x3ffd, 0x18 );
  CHECK( display_snow_get_chunk( 0, 0, &data, &attr ) );
  CHECK( !machine_reset( 0 ) );
  CHECK( !display_snow_get_chunk( 0, 0, &data, &attr ) );
 done:
  if( saved ) libspectrum_snap_free( saved );
  if( decoded ) libspectrum_snap_free( decoded );
  libspectrum_free( buffer );
  return error;
}

int
spec128_paging_unittest( void )
{
  static const libspectrum_machine other[] = {
    LIBSPECTRUM_MACHINE_PLUS3, LIBSPECTRUM_MACHINE_PENT
  };
  libspectrum_machine saved = machine_current->machine;
  unsigned int n;
  int saved_late = settings_current.late_timings, error = 0, late;

  periph_register( TEST_PROBE, &probe );
  periph_register( TEST_CLAIM, &claim );
  for( late = 0; late < 2; late++ ) {
    error += check_classic( LIBSPECTRUM_MACHINE_128, late );
    error += check_classic( LIBSPECTRUM_MACHINE_PLUS2, late );
  }
  /* Neither ASICs nor clones sharing the 128-memory peripheral type inherit
     the classic register's edge policy. */
  for( n = 0; n < sizeof( other ) / sizeof( other[0] ); n++ ) {
    if( machine_select( other[n] ) ) { error++; continue; }
    periph_clear();
    periph_activate_type( n ? PERIPH_TYPE_128_MEMORY : PERIPH_TYPE_PLUS3_MEMORY, 1 );
    saved_map = machine_current->memory_map;
    machine_current->memory_map = observe_map;
    maps = 0; tstates = 100;
    writeport( 0x7ffd, 0x11 );
    if( maps != 1 || map_time != 101 || tstates != 104 ) error++;
    maps = 0;
    (void)readport( 0x7ffd );
    if( maps || tstates != 108 ) error++;
    machine_current->memory_map = saved_map;
    saved_map = NULL;
  }
  error += check_lifecycle();
  settings_current.late_timings = saved_late;
  if( machine_select( saved ) ) error++;
  return error;
}
