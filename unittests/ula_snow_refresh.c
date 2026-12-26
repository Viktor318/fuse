/* ula_snow_refresh.c: real-core refresh observation tests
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
#include "peripherals/ula.h"
#include "peripherals/ula_snow.h"
#include "rzx.h"
#include "settings.h"
#include "spectrum.h"
#include "unittests.h"
#include "z80/z80.h"

#define CHECK(x) do { if( !(x) ) { \
  printf( "Snow refresh assertion at %s:%d: %s\n", __FILE__, __LINE__, #x ); \
  error = 1; goto done; } } while( 0 )

static ula_snow_refresh records[32];
static unsigned int count;

static void
observe( const ula_snow_refresh *refresh, void *user )
{
  (void)user;
  if( count < 32 ) records[count] = *refresh;
  count++;
}

static void
prepare( libspectrum_word pc, const libspectrum_byte *code, size_t length,
         libspectrum_dword time )
{
  size_t n;
  z80_reset( 1 );
  z80.pc.w = pc; z80.sp.w = 0xb000;
  z80.i = 0x40;
  for( n = 0; n < length; n++ ) writebyte_internal( pc + n, code[n] );
  tstates = time;
  event_next_event = machine_current->timings.tstates_per_frame;
  count = 0;
}

static void
step( void )
{
  libspectrum_dword stop = tstates + 1;
  z80_do_opcodes_until( &stop, NULL );
}

int
ula_snow_refresh_unittest( void )
{
  static const struct {
    libspectrum_byte code[5];
    unsigned int length, refreshes, cycles;
  } cases[] = {
    { { 0x00 }, 1, 1, 4 },
    { { 0xcb, 0x00 }, 2, 2, 8 },
    { { 0xed, 0x00 }, 2, 2, 8 },
    { { 0xdd, 0x21, 0x00, 0x90 }, 4, 2, 14 },
    { { 0xfd, 0x21, 0x00, 0x90 }, 4, 2, 14 },
    { { 0xdd, 0xcb, 0x00, 0x46 }, 4, 2, 20 },
    { { 0xfd, 0xcb, 0x00, 0x46 }, 4, 2, 20 },
    { { 0xdd, 0xcb, 0x00, 0x06 }, 4, 2, 23 },
    { { 0xfd, 0xcb, 0x00, 0x06 }, 4, 2, 23 },
    { { 0xdd, 0x00 }, 2, 2, 8 },
    { { 0xdd, 0xdd, 0x00 }, 3, 3, 12 },
    { { 0xdd, 0xfd, 0x00 }, 3, 3, 12 },
    { { 0xdd, 0xed, 0x00 }, 3, 3, 12 }
  };
  static const libspectrum_byte halt[] = { 0x76 };
  static const libspectrum_byte ld_i[] = { 0xed, 0x47, 0x00 };
  static const libspectrum_byte ld_r[] = { 0xed, 0x4f, 0x00 };
  static const libspectrum_byte ld_a_r[] = { 0xed, 0x5f };
  static const libspectrum_byte nop[] = { 0x00 };
  static const libspectrum_byte out_c_zero[] = { 0xed, 0x71 };
  libspectrum_machine saved = machine_current->machine;
  int saved_late = settings_current.late_timings, error = 0, offset;
  int saved_offset = rzx_instructions_offset;
  unsigned int n, k, late, delay, bank;
  memory_page mapping;
  libspectrum_dword origin, limit;

  ula_snow_set_observer( observe, NULL );
  for( late = 0; late < 2; late++ ) {
    settings_current.late_timings = late;
    CHECK( !machine_select( LIBSPECTRUM_MACHINE_48 ) );
    origin = 14335 + late;
    for( n = 0; n < sizeof( cases ) / sizeof( cases[0] ); n++ ) {
      prepare( 0x9000, cases[n].code, cases[n].length, origin );
      z80.ix.w = z80.iy.w = 0xa000;
      offset = rzx_instructions_offset;
      step();
      if( count != cases[n].refreshes )
        printf( "Snow prefix case=%u observed=%u expected=%u\n",
                n, count, cases[n].refreshes );
      if( !count ) printf( "Snow CPU pc=%u I=%u R=%u time=%u event=%u\n",
                            z80.pc.w, z80.i, z80.r, tstates, event_next_event );
      CHECK( count == cases[n].refreshes );
      CHECK( tstates == origin + cases[n].cycles );
      CHECK( z80.r == cases[n].refreshes );
      CHECK( rzx_instructions_offset == offset );
      for( k = 0; k < count; k++ ) {
        CHECK( records[k].time == origin + 3 + k * 4 );
        CHECK( records[k].pc == 0x9000 + k );
        CHECK( records[k].r == k + 1 && records[k].i == 0x40 );
        CHECK( records[k].context.refresh_page == 5 );
      }
    }
    prepare( 0x7000, nop, 1, origin );
    delay = ula_contention[origin];
    step();
    CHECK( count == 1 && records[0].time == origin + delay + 3 );
    CHECK( tstates == origin + delay + 4 );
    /* An opcode in fast RAM still refreshes the slow RAM selected by I. */
    prepare( 0x9000, nop, 1, origin );
    step();
    CHECK( count == 1 && records[0].fetch.effect == ULA_SNOW_NONE );
    CHECK( records[0].context.screen_start == origin );
    prepare( 0x9000, nop, 1, origin - 1 );
    step();
    CHECK( count == 1 && records[0].fetch.effect == ULA_SNOW_REPLACE );
    prepare( 0x9000, halt, 1, origin );
    step(); step();
    CHECK( count == 2 && z80.halted && z80.r == 2 );
    CHECK( records[0].cycle == ULA_SNOW_M1 && records[1].cycle == ULA_SNOW_HALT );
    CHECK( records[1].time == origin + 7 );
    prepare( 0x9000, ld_i, sizeof( ld_i ), origin );
    z80.af.b.h = 0x3f;
    step(); step();
    CHECK( count == 2 && records[1].i == 0x40 && z80.i == 0x3f && z80.r == 3 );
    prepare( 0x9000, ld_i, sizeof( ld_i ), origin );
    z80.i = 0x3f; z80.af.b.h = 0x40;
    limit = origin + 13;
    z80_do_opcodes_until( &limit, NULL );
    CHECK( count == 1 && records[0].r == 3 && records[0].time == origin + 12 );
    CHECK( records[0].pc == 0x9002 );
    prepare( 0x9000, ld_r, sizeof( ld_r ), origin );
    z80.r = 0x20; z80.af.b.h = 0xff;
    step(); step();
    CHECK( count == 3 && records[0].r == 0x21 && records[1].r == 0x22 );
    CHECK( records[2].r == 0x80 );
    prepare( 0x9000, ld_a_r, sizeof( ld_a_r ), origin );
    z80.r = 0x7e; z80.r7 = 0x80;
    step();
    CHECK( count == 2 && records[0].r == 0xff && records[1].r == 0x80 );
    CHECK( z80.af.b.h == 0x80 );
    /* ROM/non-system sources at I's address must not generate collisions. */
    prepare( 0x9000, nop, 1, origin - 1 );
    mapping = memory_map_read[0x4000 >> MEMORY_PAGE_SIZE_LOGARITHM];
    memory_map_read[0x4000 >> MEMORY_PAGE_SIZE_LOGARITHM].source = memory_source_rom;
    step();
    memory_map_read[0x4000 >> MEMORY_PAGE_SIZE_LOGARITHM] = mapping;
    CHECK( count == 1 && records[0].context.refresh_page == -1 );
    CHECK( records[0].fetch.effect == ULA_SNOW_NONE );
    for( n = 0; n < 3; n++ ) {
      prepare( 0x9000, nop, 1, 0 );
      z80.im = n; z80.iff1 = z80.iff2 = 1;
      offset = rzx_instructions_offset;
      CHECK( z80_interrupt() );
      CHECK( count == 1 && records[0].cycle == ULA_SNOW_IRQ );
      CHECK( records[0].time == 5 && records[0].r == 1 );
      CHECK( tstates == ( n == 2 ? 19u : 13u ) );
      CHECK( rzx_instructions_offset == offset - 1 );
    }
    prepare( 0x9000, nop, 1, 0 );
    offset = rzx_instructions_offset;
    event_add( 0, z80_nmi_event );
    CHECK( !event_do_events() );
    CHECK( count == 1 && records[0].cycle == ULA_SNOW_NMI );
    CHECK( records[0].time == 3 && records[0].r == 1 );
    CHECK( z80.pc.w == 0x66 && tstates == 11 && rzx_instructions_offset == offset );

    CHECK( !machine_select( LIBSPECTRUM_MACHINE_128 ) );
    for( bank = 0; bank < 8; bank++ ) {
      writeport_internal( 0x7ffd, bank | ( ( bank & 1 ) ? 8 : 0 ) );
      prepare( 0x9000, nop, 1, 14360 + late );
      z80.i = 0xfe;
      step();
      CHECK( count == 1 && records[0].context.refresh_page == (int)bank );
      CHECK( records[0].fetch.effect == ( bank & 1 ? ULA_SNOW_REPLACE : ULA_SNOW_NONE ) );
    }
    /* Original ULA128's active ED OUT train: the prefix T4 is four T
       after the independently anchored first six-T slot. Its duplicate
       must not disappear by mistaking the first displayed pixel for that
       slot. Opcode times and N:1,C:3 I/O timing remain unchanged. */
    writeport_internal( 0x7ffd, 0x17 );
    prepare( 0x9000, out_c_zero, sizeof( out_c_zero ), 14362 + late );
    z80.i = 0xfe; z80.bc.w = 0x02fe;
    step();
    CHECK( count == 2 && z80.r == 2 && tstates == 14378 + late );
    CHECK( records[0].time == 14365 + late && records[1].time == 14369 + late );
    CHECK( records[0].context.screen_start == 14361 + late );
    CHECK( records[0].fetch.effect == ULA_SNOW_DUPLICATE );
    CHECK( records[0].fetch.column == 1 && records[0].fetch.page == 5 );
    CHECK( records[1].fetch.effect == ULA_SNOW_NONE );
    CHECK( !machine_select( LIBSPECTRUM_MACHINE_16 ) );
    prepare( 0x7000, nop, 1, 0 );
    step();
    CHECK( count == 1 && records[0].context.machine == LIBSPECTRUM_MACHINE_16 );
    CHECK( !machine_select( LIBSPECTRUM_MACHINE_PLUS2 ) );
    prepare( 0x9000, nop, 1, 14360 + late );
    step();
    CHECK( count == 1 && records[0].fetch.effect == ULA_SNOW_REPLACE );
    CHECK( !machine_select( LIBSPECTRUM_MACHINE_PLUS3 ) );
    prepare( 0x9000, nop, 1, 14361 + late );
    step();
    CHECK( count == 0 );
  }
 done:
  ula_snow_set_observer( NULL, NULL );
  settings_current.late_timings = saved_late;
  if( machine_select( saved ) ) error++;
  rzx_instructions_offset = saved_offset;
  return error;
}
