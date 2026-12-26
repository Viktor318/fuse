/* z80_halt.c: HALT dummy-fetch address and compatibility checks
   Copyright (c) 2026 Fredrick Meunier

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version. */

#include "config.h"

#include <stdio.h>
#include <string.h>

#include "event.h"
#include "machine.h"
#include "memory_pages.h"
#include "periph.h"
#include "peripherals/if1.h"
#include "peripherals/ula_snow.h"
#include "rzx.h"
#include "settings.h"
#include "snapshot.h"
#include "spectrum.h"
#include "unittests.h"
#include "z80/z80.h"

#define CHECK(x) do { if( !(x) ) { \
  printf( "HALT bus assertion at %s:%d: %s\n", __FILE__, __LINE__, #x ); \
  error = 1; goto done; } } while( 0 )

static ula_snow_refresh records[8];
static unsigned int count;

static void
observe( const ula_snow_refresh *r, void *user )
{
  (void)user;
  if( count < 8 ) records[count] = *r;
  count++;
}

static void
step( void )
{
  libspectrum_dword stop = tstates + 1;
  z80_do_opcodes_until( &stop, NULL );
}

/* Literal M1 contention, independent of production lookup/observation code. */
static unsigned int
wait_at( libspectrum_word address, libspectrum_dword time, int banked,
         int bank, int late )
{
  static const unsigned int waits[] = { 6, 5, 4, 3, 2, 1, 0, 0 };
  libspectrum_dword first = ( banked ? 14361 : 14335 ) + late;
  libspectrum_dword delta;
  unsigned int line = banked ? 228 : 224;
  if( ( address & 0xc000 ) != 0x4000 &&
      !( banked && ( bank & 1 ) && address >= 0xc000 ) ) return 0;
  if( time < first ) return 0;
  delta = time - first;
  if( delta / line >= 192 || delta % line >= 128 ) return 0;
  return waits[delta % line % 8];
}

static int
check_case( libspectrum_word halt, int prefix, int mutate, int phase,
            int banked, int bank, int late )
{
  libspectrum_word next = halt + 1, entry = halt - ( prefix != 0 );
  libspectrum_byte shadows[2][MEMORY_PAGE_SIZE];
  memory_page saved[2];
  unsigned int slots[2], k, n, delay;
  int error = 0, offset = rzx_instructions_offset;
  libspectrum_dword expected;

  slots[0] = halt >> MEMORY_PAGE_SIZE_LOGARITHM;
  slots[1] = next >> MEMORY_PAGE_SIZE_LOGARITHM;
  for( k = 0; k < 2; k++ ) {
    saved[k] = memory_map_read[slots[k]];
    memcpy( shadows[k], saved[k].page, MEMORY_PAGE_SIZE );
    memory_map_read[slots[k]].page = shadows[k];
  }
  /* Private CPU read views leave actual ROM/RAM untouched, with the real
     mapping's contention/source metadata. The next byte is a prefix which
     MUST be ignored, not decoded while halted. */
  shadows[0][halt & MEMORY_PAGE_SIZE_MASK] = 0x76;
  shadows[1][next & MEMORY_PAGE_SIZE_MASK] = 0xdd;
  if( prefix ) shadows[0][entry & MEMORY_PAGE_SIZE_MASK] = prefix == 1 ? 0xdd : 0xfd;
  z80_reset( 1 ); z80.pc.w = entry; z80.sp.w = 0xb000; z80.i = 0x40;
  tstates = phase < 8 ? ( banked ? 14361 : 14335 ) + late + phase : 100;
  event_next_event = machine_current->timings.tstates_per_frame;
  expected = tstates; count = 0;
  for( n = 0; n < ( prefix ? 2u : 1u ); n++ ) {
    libspectrum_word address = entry + n;
    delay = wait_at( address, expected, banked, bank, late );
    expected += delay + 4;
  }
  step();
  CHECK( tstates == expected && z80.halted && z80.pc.w == halt );
  CHECK( count == ( prefix ? 2u : 1u ) && z80.r == count );
  if( mutate ) shadows[0][halt & MEMORY_PAGE_SIZE_MASK] = 0xc3;
  for( n = 0; n < 3; n++ ) {
    delay = wait_at( next, expected, banked, bank, late );
    expected += delay + 4;
    k = count; step();
    if( tstates != expected )
      printf( "HALT=%04x next=%04x prefix=%d phase=%d actual=%u expected=%u\n",
              halt, next, prefix, phase, (unsigned int)tstates, (unsigned int)expected );
    CHECK( tstates == expected );
    CHECK( z80.halted && z80.pc.w == halt );
    CHECK( count == k + 1 && z80.r == count );
    CHECK( records[k].time == expected - 1 );
    CHECK( records[k].pc == next && records[k].cycle == ULA_SNOW_HALT );
    CHECK( rzx_instructions_offset == offset );
  }
 done:
  for( k = 0; k < 2; k++ ) memory_map_read[slots[k]] = saved[k];
  return error;
}

static int
check_resume( libspectrum_word halt )
{
  libspectrum_snap *snap = NULL, *decoded = NULL;
  libspectrum_byte *buffer = NULL;
  size_t length = 0;
  int flags = 0;
  libspectrum_word next = halt + 1;
  int kind, error = 0, offset = rzx_instructions_offset;

  /* Keep Fuse's existing HALT PC/snapshot convention; bus correction must
     not add another PC increment on IRQ/NMI exit or change RZX accounting. */
  for( kind = 0; kind < 2; kind++ ) {
    z80_reset( 1 ); z80.pc.w = halt; z80.sp.w = 0xb000;
    z80.i = 0x40; z80.halted = 1; z80.im = 1;
    z80.iff1 = z80.iff2 = kind == 0;
    tstates = 0; event_next_event = machine_current->timings.tstates_per_frame;
    count = 0;
    if( !kind ) {
      CHECK( z80_interrupt() );
      CHECK( z80.pc.w == 0x38 && rzx_instructions_offset == offset - 1 );
      rzx_instructions_offset = offset;
    } else {
      event_add( 0, z80_nmi_event ); CHECK( !event_do_events() );
      CHECK( z80.pc.w == 0x66 && rzx_instructions_offset == offset );
    }
    CHECK( !z80.halted && z80.sp.w == 0xaffe );
    CHECK( readbyte_internal( 0xaffe ) == ( next & 0xff ) );
    CHECK( readbyte_internal( 0xafff ) == ( next >> 8 ) );
  }
  z80_reset( 1 ); z80.pc.w = halt; z80.sp.w = 0xb000;
  z80.i = 0x40; z80.halted = 1; tstates = 100;
  snap = libspectrum_snap_alloc(); CHECK( snap && !snapshot_copy_to( snap ) );
  decoded = libspectrum_snap_alloc(); CHECK( decoded );
  CHECK( !libspectrum_snap_write( &buffer, &length, &flags, snap,
                                 LIBSPECTRUM_ID_SNAPSHOT_SZX, NULL, 0 ) );
  CHECK( !libspectrum_snap_read( decoded, buffer, length,
                                LIBSPECTRUM_ID_SNAPSHOT_SZX, NULL ) );
  CHECK( libspectrum_snap_halted( decoded ) && libspectrum_snap_pc( decoded ) == halt );
  z80.halted = 0; z80.pc.w = 0x9000;
  CHECK( !snapshot_copy_from( decoded ) );
  CHECK( z80.halted && z80.pc.w == halt );
  event_next_event = machine_current->timings.tstates_per_frame;
  count = 0; step();
  CHECK( z80.halted && z80.pc.w == halt );
  CHECK( count == 1 && records[0].pc == next );
 done:
  if( snap ) libspectrum_snap_free( snap );
  if( decoded ) libspectrum_snap_free( decoded );
  libspectrum_free( buffer );
  rzx_instructions_offset = offset;
  return error;
}

static int
check_mapper( void )
{
  int old_if1 = settings_current.interface1, error = 0;
  settings_current.interface1 = 1;
  CHECK( !machine_select( LIBSPECTRUM_MACHINE_48 ) );
  CHECK( if1_available && !if1_active );
  z80_reset( 1 ); z80.i = 0x40; z80.halted = 1; z80.pc.w = 0x0007;
  tstates = 100; event_next_event = machine_current->timings.tstates_per_frame;
  count = 0; step();
  CHECK( if1_active && z80.halted && z80.pc.w == 0x0007 );
  CHECK( count == 1 && records[0].pc == 0x0008 );
  z80.pc.w = 0x06ff; count = 0; step();
  CHECK( !if1_active && z80.halted && z80.pc.w == 0x06ff );
  CHECK( count == 1 && records[0].pc == 0x0700 );
 done:
  settings_current.interface1 = old_if1;
  if( machine_select( LIBSPECTRUM_MACHINE_48 ) ) error++;
  return error;
}

int
z80_halt_unittest( void )
{
  static const libspectrum_word boundaries[] = { 0x3fff, 0x7fff, 0xbfff, 0xffff };
  static const libspectrum_machine models[] = {
    LIBSPECTRUM_MACHINE_48, LIBSPECTRUM_MACHINE_128, LIBSPECTRUM_MACHINE_PLUS2
  };
  libspectrum_machine saved = machine_current->machine;
  int saved_late = settings_current.late_timings, error = 0;
  unsigned int model, late, bank, address, prefix, mutate, phase;

  ula_snow_set_observer( observe, NULL );
  for( model = 0; model < 3; model++ ) for( late = 0; late < 2; late++ ) {
    settings_current.late_timings = late;
    CHECK( !machine_select( models[model] ) );
    for( bank = 0; bank < ( model ? 2u : 1u ); bank++ ) {
      if( model ) writeport_internal( 0x7ffd, 0x10 | bank );
      for( address = 0; address < 4; address++ )
        for( prefix = 0; prefix < 3; prefix++ ) for( mutate = 0; mutate < 2; mutate++ )
          for( phase = 0; phase < 9; phase++ )
            CHECK( !check_case( boundaries[address], prefix, mutate, phase,
                                model != 0, bank, late ) );
    }
  }
  settings_current.late_timings = 0;
  CHECK( !machine_select( LIBSPECTRUM_MACHINE_48 ) );
  for( address = 0; address < 4; address++ ) CHECK( !check_resume( boundaries[address] ) );
  CHECK( !check_mapper() );
 done:
  settings_current.late_timings = saved_late;
  ula_snow_set_observer( NULL, NULL );
  if( machine_select( saved ) ) error++;
  return error;
}
