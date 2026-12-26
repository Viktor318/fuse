/* snowsnapshot.c: deterministic SZX workloads for snow host checks.

   Copyright (c) 2026 Fredrick Meunier

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version.

   Each snapshot runs a contended or fast port-write loop with the I
   register deliberately eligible (or ineligible, for the idle mode) for
   ULA snow, an IM 2 vector table in bank 5 at 0x4000 and a handler at
   0x4181 that restores I=0x41 and returns.  The fast and slow stub
   placements exercise uncontended and contended fetches; the flip modes
   toggle the 128-family screen page every loop iteration while the
   const modes pin it, isolating bank-edge behaviour from the always
   eligible refresh path.  No external media is required. */

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libspectrum.h>

/* Eight 16K pages; kept static because libspectrum_snap_set_pages()
   stores the pointers without copying. */
static libspectrum_byte page[8][0x4000];

static int
machine_for( const char *name, libspectrum_machine *machine )
{
  if( !strcmp( name, "16" ) ) { *machine = LIBSPECTRUM_MACHINE_16; return 0; }
  if( !strcmp( name, "48" ) ) { *machine = LIBSPECTRUM_MACHINE_48; return 0; }
  if( !strcmp( name, "128" ) ) { *machine = LIBSPECTRUM_MACHINE_128; return 0; }
  if( !strcmp( name, "plus2" ) ) { *machine = LIBSPECTRUM_MACHINE_PLUS2; return 0; }
  if( !strcmp( name, "plus3" ) ) { *machine = LIBSPECTRUM_MACHINE_PLUS3; return 0; }
  return 1;
}

int
main( int argc, char **argv )
{
  libspectrum_snap *snap; libspectrum_creator *creator;
  libspectrum_byte *out = NULL; size_t out_len = 0; int flags = 0, i, bank;
  libspectrum_machine machine; libspectrum_word pc, addr;
  int flip_hi, idle, late = 0, error; FILE *f;
  char mode[32], *suffix;

  if( argc != 4 ) {
    fprintf( stderr, "usage: %s 16|48|128|plus2|plus3 out.szx "
             "flip|const|idle|flip-slow|const-slow|idle-slow[-late]\n",
             argv[0] );
    return 1;
  }
  if( machine_for( argv[1], &machine ) ) return 1;
  if( strlen( argv[3] ) >= sizeof( mode ) ) return 1;
  strcpy( mode, argv[3] );
  /* A -late suffix bakes the SZX alternate-timings flag into the
     snapshot; SZX defines that flag only for the 16K, 48K and 128K. */
  suffix = strstr( mode, "-late" );
  if( suffix ) { late = 1; *suffix = '\0'; }

  /* Stub placement: the slow variants run in bank 5 at 0x5000, inside
     the contended 0x4000-0x7FFF window on every supported model.  The
     fast variants run in bank 2, which does not exist on the 16K. */
  idle = !strncmp( mode, "idle", 4 );
  flip_hi = !strcmp( mode, "flip" ) || !strcmp( mode, "flip-slow" );
  if( strstr( mode, "-slow" ) ) {
    addr = 0x5000;
  } else if( machine == LIBSPECTRUM_MACHINE_16 ) {
    fprintf( stderr, "the 16K has no uncontended RAM; use a -slow mode\n" );
    return 1;
  } else {
    addr = machine == LIBSPECTRUM_MACHINE_48 ? 0x9000 : 0x8010;
  }

  /* The Spectrum's end-of-frame interrupt leaves 0xFF on the data bus,
     so IM 2 reads the handler pointer from I*256+0xFF.  With I=0x40 a
     0x81 fill of bank 5 from 0x4000 to 0x41FF supplies the low byte at
     0x40FF; patching the high byte to 0x41 vectors into the handler at
     0x4181, which is visible RAM on every supported model. */
  memset( page[5], 0x81, 0x200 );
  page[5][0x100] = 0x41;
  page[5][0x181] = 0x3e; page[5][0x182] = 0x40; page[5][0x183] = 0xed;
  page[5][0x184] = 0x47; page[5][0x185] = 0xed; page[5][0x186] = 0x7d;
  /* LD A,64 / LD I,A / RETN */

  /* Stub: LD A,64 / LD I,A / LD BC,0x7FFD / LD A,lo / OUT (C),A /
     LD A,hi / OUT (C),A / JR -17.  OUT (n),A cannot page the 128
     family because the accumulator forms the port's low byte, so the
     loop uses OUT (C),A.  0x7FFD decodes the 128/+2 memory port
     (mask 0x8002, value 0) and the +3 memory port (mask 0xC002,
     value 0x4000); the 48K variant instead targets 0x00FE, the ULA
     port, and the 16K decodes neither. */
  bank = addr < 0x6000 ? 5 : addr < 0x8000 ? -1 : addr < 0xc000 ? 2 : 0;
  if( bank < 0 ) { fprintf( stderr, "addr %04x not visible\n", addr ); return 1; }
  {
    libspectrum_word base = bank == 5 ? 0x4000 : bank == 2 ? 0x8000 : 0xc000;
    libspectrum_byte *ram = page[bank];
    libspectrum_word off = addr - base;
    int ula48 = machine == LIBSPECTRUM_MACHINE_48;
    libspectrum_byte hi = flip_hi ? 0x08 : 0x00;
    ram[off+0] = 0x3e; ram[off+1] = 0x40; ram[off+2] = 0xed; ram[off+3] = 0x47;
    if( idle ) { /* keep I at the snapshot's ineligible 0x3F */
      ram[off+0] = 0x00; ram[off+1] = 0x00; ram[off+2] = 0x00; ram[off+3] = 0x00;
    }
    ram[off+4] = 0x01; ram[off+5] = ula48 ? 0xfe : 0xfd;
    ram[off+6] = ula48 ? 0x00 : 0x7f;
    ram[off+7] = 0x3e; ram[off+8] = 0x00; ram[off+9] = 0xed; ram[off+10] = 0x79;
    ram[off+11] = 0x3e; ram[off+12] = hi; ram[off+13] = 0xed; ram[off+14] = 0x79;
    ram[off+15] = 0x18; ram[off+16] = 0xef;   /* JR -17 */
    pc = addr;
  }

  if( libspectrum_init() ) return 1;
  snap = libspectrum_snap_alloc();
  libspectrum_snap_set_machine( snap, machine );
  libspectrum_snap_set_late_timings( snap, late );
  libspectrum_snap_set_pc( snap, pc );
  /* The 16K has no RAM at or above 0x8000, so its stack must live in
     the single RAM bank. */
  libspectrum_snap_set_sp( snap,
                           machine == LIBSPECTRUM_MACHINE_16 ? 0x7ff0
                                                             : 0xff58 );
  libspectrum_snap_set_i( snap, idle ? 0x3f : 0x40 );
  libspectrum_snap_set_r( snap, 0 );
  /* Idle keeps interrupts off so the ineligible control never vectors. */
  libspectrum_snap_set_iff1( snap, idle ? 0 : 1 );
  libspectrum_snap_set_iff2( snap, idle ? 0 : 1 );
  libspectrum_snap_set_im( snap, 2 );
  libspectrum_snap_set_tstates( snap, 0 );
  libspectrum_snap_set_out_ula( snap, 0 );
  libspectrum_snap_set_out_128_memoryport( snap, 0 );
  libspectrum_snap_set_out_plus3_memoryport( snap, 0 );
  for( i = 0; i < 8; i++ ) libspectrum_snap_set_pages( snap, i, page[i] );

  creator = libspectrum_creator_alloc();
  libspectrum_creator_set_program( creator, "snowsnapshot" );
  error = libspectrum_snap_write( &out, &out_len, &flags, snap,
                                  LIBSPECTRUM_ID_SNAPSHOT_SZX, creator, 0 );
  if( error ) {
    fprintf( stderr, "snapshot write failed: %d\n", (int)error );
    return 1;
  }
  f = fopen( argv[2], "wb" );
  if( !f ) { perror( argv[2] ); return 1; }
  if( fwrite( out, 1, out_len, f ) != out_len ) { fclose( f ); return 1; }
  if( fclose( f ) ) { perror( argv[2] ); return 1; }
  return 0;
}
