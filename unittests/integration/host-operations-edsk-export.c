/* host-operations-edsk-export.c: current-track EDSK export tests
   Copyright (c) 2026 Fredrick Meunier

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License along
   with this program; if not, write to the Free Software Foundation, Inc.,
   51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/
#include "host-operations.h"
#include "bitmap.h"
#include "peripherals/disk/upd_fdc.h"

enum edsk_fixture_kind {
  EDSK_CLASSIC, EDSK_POSITIONS, EDSK_WEAK, EDSK_GAP, EDSK_MANY, EDSK_LARGE,
  EDSK_FM, EDSK_HD, EDSK_MISSING, EDSK_BAD_ID, EDSK_WRAP,
  EDSK_ID_WRAP, EDSK_LARGE_6_7, EDSK_FULL_32K, EDSK_FULL_32K_255,
  EDSK_FULL_32K_GAP, EDSK_FULL_32K_FM
};

/* Independent synthetic records, not redistributed third-party disk images.
   Optional downloaded specification examples are tested separately below. */
static libspectrum_byte *
edsk_fixture( enum edsk_fixture_kind kind, size_t *length )
{
  int full = kind >= EDSK_FULL_32K;
  int count = kind == EDSK_MANY ? 32 : kind == EDSK_CLASSIC ? 9 : full ? 1 : 2;
  int nominal = full ? 32768 :
    kind == EDSK_WRAP || kind == EDSK_CLASSIC ? 512 : 128;
  int mode = kind == EDSK_FM || kind == EDSK_FULL_32K_FM ? 1 : 2;
  int positioned = kind != EDSK_CLASSIC && kind != EDSK_MANY && !full;
  int i, j, stored[32], code[32], position[32], track_size, header_size;
  libspectrum_byte *image, *header, *data, *table;

  header_size = ( 24 + 8 * count + 255 ) & ~255;
  track_size = header_size;
  for( i = 0; i < count; i++ ) {
    stored[i] = nominal;
    code[i] = nominal == 512 ? 2 : 0;
    position[i] = 100 + 1700 * i;
    if( kind == EDSK_WEAK && !i ) stored[i] *= 2;
    if( ( kind == EDSK_GAP || kind == EDSK_FULL_32K_GAP ) && !i ) stored[i] += 7;
    if( kind == EDSK_LARGE ) code[i] = i ? 255 : 8;
    if( kind == EDSK_LARGE_6_7 ) code[i] = i ? 7 : 6;
    if( kind == EDSK_ID_WRAP && i ) position[i] = 6248;
    if( kind == EDSK_FM ) position[i] = 100 + 1300 * i;
    if( kind == EDSK_MISSING && !i ) stored[i] = 0;
    if( kind == EDSK_WRAP ) {
      position[i] = i ? 6000 : 400;
      if( i ) stored[i] *= 2;
    }
    if( full ) code[i] = kind == EDSK_FULL_32K_255 ? 255 : 8;
    track_size += stored[i];
  }
  track_size = ( track_size + 255 ) & ~255;
  *length = 256 + track_size + ( positioned ? 17 + 2 * count : 0 );
  image = libspectrum_new0( libspectrum_byte, *length );
  memcpy( image, "EXTENDED CPC DSK File\r\nDisk-Info\r\n", 34 );
  image[0x30] = image[0x31] = 1;
  image[0x34] = track_size / 256;
  header = image + 256;
  memcpy( header, "Track-Info\r\n", 12 );
  header[0x13] = mode;
  header[0x15] = count;
  header[0x17] = 0xe5;
  data = header + header_size;
  for( i = 0; i < count; i++ ) {
    libspectrum_byte *entry = header + 24 + 8 * i;
    entry[2] = i + 1; entry[3] = code[i];
    entry[5] = kind != EDSK_CLASSIC && ( i & 1 ) ? 0x40 : 0;
    entry[6] = stored[i] & 0xff; entry[7] = stored[i] >> 8;
    memset( data, 0x31 + i, stored[i] );
    if( ( kind == EDSK_WEAK && !i ) || ( kind == EDSK_WRAP && i ) ) {
      /* Disjoint evidence, including a wrapped weak byte in the last field. */
      data[nominal + 7] ^= 0xff;
      data[nominal + nominal - 1] ^= 0xff;
      entry[4] = 0x20; entry[5] |= 0x20;
    }
    if( ( kind == EDSK_GAP || kind == EDSK_FULL_32K_GAP ) && !i ) {
      data[nominal] = 0x12; data[nominal + 1] = 0x34;
      memcpy( data + nominal + 2, "HELLO", 5 );
      entry[4] = entry[5] = 0x20;
    }
    if( kind == EDSK_MISSING && !i ) entry[5] = 1;
    if( kind == EDSK_BAD_ID && !i ) entry[4] = 0x20;
    data += stored[i];
  }
  if( positioned ) {
    table = image + 256 + track_size;
    memcpy( table, "Offset-Info\r\n", 14 );
    j = kind == EDSK_HD ? 12500 : mode == 1 ? 3125 : 6250;
    table[15] = j & 0xff; table[16] = j >> 8;
    for( i = 0; i < count; i++ ) {
      table[17 + 2 * i] = position[i] & 0xff;
      table[18 + 2 * i] = position[i] >> 8;
    }
  }
  return image;
}

static void
edsk_same_tracks( const disk_t *source, const disk_t *decoded )
{
  disk_t a = *source, b = *decoded, *x = &a, *y = &b;
  int track;
  assert( a.sides == b.sides && a.cylinders == b.cylinders );
  assert( ( a.density == DISK_HD ) == ( b.density == DISK_HD ) );
  for( track = 0; track < a.sides * a.cylinders; track++ ) {
    DISK_SET_TRACK_IDX( x, track ); DISK_SET_TRACK_IDX( y, track );
    assert( a.c_bpt == b.c_bpt );
    assert( !memcmp( a.track, b.track, a.c_bpt + 3 * DISK_CLEN( a.c_bpt ) ) );
    if( a.sector_data || b.sector_data ) {
      int start, offset;
      for( start = 0; start < a.c_bpt; start++ ) {
        libspectrum_byte av, bv;
        int ah, bh;
        for( offset = 0; offset <= 65535; offset++ ) {
          ah = disk_read_sector_data( &a, start, offset, &av );
          bh = disk_read_sector_data( &b, start, offset, &bv );
          assert( ah == bh );
          if( !ah ) break;
          assert( av == bv );
        }
      }
    }
  }
}

static libspectrum_byte *
edsk_round_trip( disk_t *disk, size_t *length )
{
  disk_t before, decoded = { 0 };
  libspectrum_byte *output = NULL, *original;
  size_t size = disk->sides * disk->cylinders * disk->tlen, end = 256;
  int track;

  memcpy( &before, disk, sizeof( before ) );
  original = libspectrum_new( libspectrum_byte, size );
  memcpy( original, disk->data, size );
  {
    int error = disk_export_buffer( disk, DISK_ECPC, &output, length );
    if( error ) fprintf( stderr, "EDSK export failed: %s: %s\n",
      disk->filename ? disk->filename : "generated fixture", disk_strerror( error ) );
    assert( error == DISK_OK );
  }
  assert( !memcmp( disk, &before, sizeof( before ) ) );
  assert( !memcmp( original, disk->data, size ) );
  libspectrum_free( original );
  assert( !memcmp( output, "EXTENDED", 8 ) );
  for( track = 0; track < disk->sides * disk->cylinders; track++ )
    end += output[0x34 + track] * 256;
  assert( end + 15 <= *length );
  assert( !memcmp( output + end, "Offset-Info\r\n\0", 15 ) );
  decoded.flag = disk->flag;
  assert( disk_read_buffer( &decoded, output, *length,
                            LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
  edsk_same_tracks( disk, &decoded );
  disk_close( &decoded );
  return output;
}

static void
edsk_check_auto_save( disk_t *disk, int classic )
{
  utils_file file;
  disk_t decoded = { 0 };
  libspectrum_id_t format;
  disk->type = DISK_TYPE_NONE; /* Same selection path as Save/Save As. */
  assert( disk_write( disk, "auto-save.dsk" ) == DISK_OK );
  assert( !utils_read_file( "auto-save.dsk", &file ) );
  if( memcmp( file.buffer, classic ? "MV - CPC" : "EXTENDED", 8 ) )
    fprintf( stderr, "save format: wanted classic=%d, got %.8s\n", classic, file.buffer );
  assert( !memcmp( file.buffer, classic ? "MV - CPC" : "EXTENDED", 8 ) );
  format = classic ? LIBSPECTRUM_ID_DISK_CPC : LIBSPECTRUM_ID_DISK_ECPC;
  decoded.flag = disk->flag;
  assert( disk_read_buffer( &decoded, file.buffer, file.length, format ) == DISK_OK );
  edsk_same_tracks( disk, &decoded );
  utils_close_file( &file ); disk_close( &decoded );
  assert( !remove( "auto-save.dsk" ) );
}

struct edsk_fdc_events {
  upd_fdc *fdc;
  event_t events[8];
  int count;
};

static void
edsk_collect_fdc_events( gpointer item, gpointer user_data )
{
  const event_t *event = item;
  struct edsk_fdc_events *pending = user_data;
  if( event->type == event_type_null || event->user_data != pending->fdc ) return;
  assert( pending->count < 8 );
  pending->events[pending->count++] = *event;
}

static void
edsk_check_sector( const disk_t *disk, int value, int bad_crc, int diagnostic,
                   int wanted, int request_code )
{
  fdd_t drive = { 0 };
  upd_fdc *fdc = upd_fdc_alloc_fdc( UPD765A, UPD_CLOCK_4MHZ );
  struct edsk_fdc_events pending;
  libspectrum_byte command[9] = { 0x46, 0, 0, 0, 1, 8, 1, 0x50, 0xff };
  libspectrum_byte result[7];
  int i, j, id = -1, start, found, mfm, bpt, length;

  drive.disk = *disk; /* borrowed: reads cannot free or modify observations */
  DISK_SET_TRACK_IDX( ( &drive.disk ), 0 );
  for( i = 3; i + 7 < drive.disk.c_bpt; i++ )
    if( drive.disk.track[i] == 0xfe &&
        ( bitmap_test( drive.disk.clocks, i ) || bitmap_test( drive.disk.clocks, i - 1 ) ) &&
        ( wanted < 0 ? drive.disk.track[i + 4] >= 8 :
                       drive.disk.track[i + 3] == wanted ) ) { id = i; break; }
  assert( id >= 0 );
  mfm = !bitmap_test( drive.disk.fm, id );
  bpt = mfm ? 6250 : 3125;
  assert( drive.disk.c_bpt == bpt );
  drive.ready = drive.selected = drive.loaded = drive.motoron = drive.loadhead = 1;
  fdc->drive[0] = fdc->current_drive = &drive; fdc->head_load = 1;
  fdc->speedlock = -1;
  drive.disk.i = id - ( mfm ? 3 : 0 );
  command[0] = diagnostic == 2 ? 0x51 : diagnostic ? 0x42 : 0x46;
  if( !mfm ) command[0] &= ~0x40;
  if( diagnostic == 2 ) {
    command[8] = 1; /* SCAN step, not data length */
    fdc->del_data = 1; /* Must not inherit a preceding READ DELETED command. */
  }
  command[2] = drive.disk.track[id + 1];
  command[3] = drive.disk.track[id + 2];
  command[4] = command[6] = drive.disk.track[id + 3];
  command[5] = request_code < 0 ? drive.disk.track[id + 4] : request_code;
  length = 128 << ( command[5] > 8 ? 8 : command[5] );
  for( i = 0; i < 9; i++ ) upd_fdc_write_data( fdc, command[i] );
  for( j = 0; fdc->read_id && j < 8; j++ ) {
    pending.fdc = fdc; pending.count = 0;
    event_foreach( edsk_collect_fdc_events, &pending );
    found = 0;
    for( i = 0; i < pending.count; i++ )
      if( !strcmp( event_name( pending.events[i].type ), "UPD FDC event" ) ) {
        tstates = pending.events[i].tstates; found = 1; break;
      }
    assert( found && !event_do_events() );
  }
  assert( fdc->state == UPD_FDC_STATE_EXE && !fdc->read_id && fdc->rlen == length );
  start = drive.disk.i;
  pending.fdc = fdc; pending.count = 0;
  event_foreach( edsk_collect_fdc_events, &pending );
  found = 0;
  for( i = 0; i < pending.count; i++ )
    if( !strcmp( event_name( pending.events[i].type ), "UPD FDC timeout" ) ) {
      if( length > bpt )
        assert( pending.events[i].tstates - tstates >
                ( mfm ? 1 : 2 ) * machine_current->timings.processor_speed );
      else
        assert( pending.events[i].tstates - tstates ==
                4 * machine_current->timings.processor_speed / 10 );
      found = 1;
    }
  assert( found );
  for( i = 0; i < length; i++ ) {
    int expected = value >= 0 ? value : value == -2 ?
      ( i < 128 ? 0x31 : i == 128 ? 0x12 : i == 129 ? 0x34 :
        i < 135 ? "HELLO"[i - 130] : 0x4e ) :
      i % bpt == 17 ? 0x19 : i % bpt == 32768 % bpt ? 0x9a : 0x31;
    assert( fdc->state == UPD_FDC_STATE_EXE );
    if( diagnostic == 2 ) upd_fdc_write_data( fdc, expected );
    else assert( upd_fdc_read_data( fdc ) == expected );
  }
  assert( fdc->state == UPD_FDC_STATE_RES );
  assert( drive.disk.i % bpt == ( start + length + 2 ) % bpt );
  for( i = 0; i < 7; i++ ) result[i] = upd_fdc_read_data( fdc );
  assert( !!( result[1] & 0x20 ) == bad_crc && !!( result[2] & 0x20 ) == bad_crc );
  assert( result[6] == command[5] && !( result[2] & 0x40 ) );
  if( diagnostic == 2 ) assert( ( result[2] & 0x0c ) == 0x08 );
  pending.count = 0;
  event_foreach( edsk_collect_fdc_events, &pending );
  for( i = 0; i < pending.count; i++ )
    event_remove_type_user_data( pending.events[i].type, fdc );
  libspectrum_free( fdc );
}

static void
edsk_check_controller( const disk_t *disk, int value, int bad_crc, int diagnostic )
{
  edsk_check_sector( disk, value, bad_crc, diagnostic, -1, -1 );
}

static void
edsk_check_observation_write( disk_t *disk )
{
  fdd_t drive = { 0 };
  libspectrum_byte *output = NULL, value, crc_high, crc_low;
  size_t length = 0;
  int mfm, start, id;
  drive.disk = *disk;
  memset( disk, 0, sizeof( *disk ) ); /* ownership moves to this drive */
  drive.ready = drive.selected = drive.loaded = drive.motoron = drive.loadhead = 1;
  assert( drive.disk.sector_data );
  mfm = !bitmap_test( drive.disk.fm, 32 );
  id = mfm ? 65 : 32; start = id + ( mfm ? 45 : 25 );
  drive.marks = mfm ? 0 : 1;
  assert( disk_read_sector_data( &drive.disk, start, 32768, &crc_high ) );
  assert( disk_read_sector_data( &drive.disk, start, 32769, &crc_low ) );
  drive.disk.wrprot = 1; drive.disk.i = start + 17; drive.data = 0x19;
  assert( fdd_write_data( &drive ) == FDD_RDONLY && drive.disk.sector_data );
  drive.disk.wrprot = 0; drive.disk.i = start + 17;
  assert( fdd_write_data( &drive ) == FDD_OK && drive.disk.sector_data );
  {
    int offset;
    for( offset = 0; offset < 32768; offset++ ) {
      assert( disk_read_sector_data( &drive.disk, start, offset, &value ) );
      assert( value == ( offset % drive.disk.c_bpt == 17 ? 0x19 : 0x31 ) );
    }
  }
  assert( disk_read_sector_data( &drive.disk, start, 32768, &value ) && value == crc_high );
  assert( disk_read_sector_data( &drive.disk, start, 32769, &value ) && value == crc_low );
  output = edsk_round_trip( &drive.disk, &length );
  libspectrum_free( output );
  /* One physical position occurs in both the data and the captured CRC. */
  drive.disk.i = ( start + 32768 ) % drive.disk.c_bpt; drive.data = 0x9a;
  assert( fdd_write_data( &drive ) == FDD_OK && drive.disk.sector_data );
  assert( disk_read_sector_data( &drive.disk, start, 32768, &value ) && value == 0x9a );
  assert( disk_read_sector_data( &drive.disk, start, 32769, &value ) && value == crc_low );
  edsk_check_controller( &drive.disk, -1, 1, 0 );
  output = edsk_round_trip( &drive.disk, &length );
  libspectrum_free( output );
  /* Destroying the ID invalidates the old address, not unrelated payload. */
  drive.disk.i = id; drive.data = 0xfd;
  assert( fdd_write_data( &drive ) == FDD_OK && !drive.disk.sector_data );
  assert( !disk_read_sector_data( &drive.disk, start, 32000, &value ) );
  *disk = drive.disk;
}

static void
edsk_check_large_snapshot( void )
{
  libspectrum_byte *image;
  size_t length;
  fuse_open_request request;
  fuse_media_decision_id id;
  fdd_t *drive;
  disk_sector_data_t *retained;
  int frame;

  image = edsk_fixture( EDSK_FULL_32K, &length );
  assert( !utils_write_file( "large-sector.dsk", image, length ) );
  libspectrum_free( image );
  assert( fuse_host_select_machine( "plus3" ) == OK );
  assert( fuse_host_insert_disk_file( FUSE_DISK_CONTROLLER_PLUS3, 0,
                                     "large-sector.dsk", &request ) == OK );
  drive = disk_drive_find( FUSE_DISK_CONTROLLER_PLUS3, 0 )->fdd;
  assert( drive->disk.sector_data );
  assert( !remove( "large-sector.dsk" ) );
  assert( fuse_host_save_snapshot_file( "large-sector.szx" ) == OK );
  assert( fuse_host_eject_disk( FUSE_DISK_CONTROLLER_PLUS3, 0, &id ) == OK );
  assert( !drive->disk.sector_data );
  assert( fuse_host_open_file( "large-sector.szx", &request ) == OK );
  assert( drive->disk.sector_data );
  edsk_check_controller( &drive->disk, 0x31, 0, 0 );
  settings_current.snapshot_include_disks = 0;
  writebyte_internal( 0x8000, 0x18 ); writebyte_internal( 0x8001, 0xfe );
  z80.pc.w = 0x8000; z80.sp.w = 0x9000; z80.iff1 = z80.iff2 = 0;
  assert( fuse_host_start_rzx_recording( "large-sector.rzx", 1 ) == OK );
  assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  assert( fuse_host_insert_rzx_snapshot() == OK );
  assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  assert( fuse_host_stop_rzx() == OK );
  settings_current.snapshot_include_disks = 1;
  assert( fuse_host_eject_disk( FUSE_DISK_CONTROLLER_PLUS3, 0, &id ) == OK );
  assert( fuse_host_play_rzx( "large-sector.rzx", &request ) == OK );
  retained = drive->disk.sector_data; assert( retained );
  for( frame = 0; frame < 4 && rzx_playback; frame++ ) {
    assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
    assert( drive->disk.sector_data == retained );
  }
  assert( !rzx_playback );
  edsk_check_controller( &drive->disk, 0x31, 0, 0 );
  assert( fuse_host_eject_disk( FUSE_DISK_CONTROLLER_PLUS3, 0, &id ) == OK );
  assert( !remove( "large-sector.szx" ) && !remove( "large-sector.rzx" ) );
  {
    utils_file file;
    disk_t decoded = { 0 };
    image = edsk_fixture( EDSK_WEAK, &length );
    assert( !utils_write_file( "weak-source.dsk", image, length ) );
    libspectrum_free( image );
    assert( fuse_host_insert_disk_file( FUSE_DISK_CONTROLLER_PLUS3, 0,
                                       "weak-source.dsk", &request ) == OK );
    drive->disk.dirty = 1;
    assert( fuse_host_save_disk_file( FUSE_DISK_CONTROLLER_PLUS3, 0,
                                     "weak-saved.dsk" ) == OK );
    assert( !drive->disk.dirty && drive->disk.type == DISK_ECPC );
    assert( !utils_read_file( "weak-saved.dsk", &file ) );
    assert( !memcmp( file.buffer, "EXTENDED", 8 ) );
    decoded.flag = DISK_FLAG_PLUS3_CPC;
    assert( disk_read_buffer( &decoded, file.buffer, file.length,
                              LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
    edsk_same_tracks( &drive->disk, &decoded );
    utils_close_file( &file ); disk_close( &decoded );
    drive->disk.dirty = 1;
    assert( fuse_host_save_disk_file( FUSE_DISK_CONTROLLER_PLUS3, 0, NULL ) == OK );
    assert( !drive->disk.dirty );
    assert( fuse_host_eject_disk( FUSE_DISK_CONTROLLER_PLUS3, 0, &id ) == OK );
    assert( !remove( "weak-source.dsk" ) && !remove( "weak-saved.dsk" ) );
  }
}

static void
edsk_check_large_save_merge( void )
{
  disk_t a = { 0 }, b = { 0 }, merged = { 0 }, decoded = { 0 };
  libspectrum_byte *image, *output;
  size_t length, output_length;
  utils_file file;
  disk_type_t type;
  disk_t blank = { 0 };

  assert( disk_new( &blank, 1, 40, DISK_DD, DISK_UDI ) == DISK_OK );
  edsk_check_auto_save( &blank, 0 ); disk_close( &blank );
  image = edsk_fixture( EDSK_FULL_32K, &length );
  a.flag = b.flag = merged.flag = decoded.flag = DISK_FLAG_PLUS3_CPC;
  assert( disk_read_buffer( &a, image, length, LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
  memset( image + 512, 0x42, 32768 );
  assert( disk_read_buffer( &b, image, length, LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
  libspectrum_free( image );
  assert( disk_write( &a, "large-save.dsk" ) == DISK_OK );
  assert( !utils_read_file( "large-save.dsk", &file ) );
  assert( disk_read_buffer( &decoded, file.buffer, file.length,
                            LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
  utils_close_file( &file );
  edsk_same_tracks( &a, &decoded ); disk_close( &decoded );
  assert( !remove( "large-save.dsk" ) );
  assert( !utils_write_file( "large-preserve.udi", (const unsigned char *)"keep", 4 ) );
  type = a.type; a.type = DISK_UDI;
  assert( disk_write( &a, "large-preserve.udi" ) == DISK_GEOM ); a.type = type;
  assert( !utils_read_file( "large-preserve.udi", &file ) );
  assert( file.length == 4 && !memcmp( file.buffer, "keep", 4 ) );
  utils_close_file( &file ); assert( !remove( "large-preserve.udi" ) );
  assert( disk_merge_sides( &merged, &a, &b, -1 ) == DISK_OK );
  output = edsk_round_trip( &merged, &output_length );
  libspectrum_free( output ); disk_close( &merged );
}

static void
edsk_check_unrepresentable( void )
{
  int test;
  for( test = 0; test < 10; test++ ) {
    disk_t disk = { 0 }, before;
    libspectrum_byte *image, *output = NULL, *original;
    size_t length, output_length = 0, size;
    image = edsk_fixture( EDSK_POSITIONS, &length );
    disk.flag = DISK_FLAG_PLUS3_CPC;
    assert( disk_read_buffer( &disk, image, length, LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
    libspectrum_free( image );
    switch( test ) {
    case 0: disk.track[0] = 0xfc; bitmap_set( disk.clocks, 0 ); break; /* index mark */
    case 1: disk.track[110] = 0x55; break;               /* non-standard gap2 */
    case 2: disk.track[90] = 1; break;                   /* malformed ID sync */
    case 3: bitmap_reset( disk.clocks, 98 ); break;      /* missing A1 clock */
    case 4: disk.track[105] ^= 0x40; break;              /* unencodable ID CRC */
    case 5: bitmap_set( disk.clocks, 150 ); break;       /* clock in payload */
    case 6: bitmap_set( disk.weak, 0 ); break;           /* weak gap */
    case 7: bitmap_set( disk.fm, 0 ); break;             /* mixed encoding */
    case 8: bitmap_set( disk.clocks, disk.c_bpt ); break;/* noncanonical map tail */
    case 9: disk.data[0] = disk.data[1] = 0; break;      /* invalid physical size */
    }
    memcpy( &before, &disk, sizeof( before ) );
    size = disk.tlen * disk.sides * disk.cylinders;
    original = libspectrum_new( libspectrum_byte, size );
    memcpy( original, disk.data, size );
    {
      int error = disk_export_buffer( &disk, DISK_ECPC, &output, &output_length );
      if( error != DISK_GEOM ) fprintf( stderr, "unrepresentable case %d: %d\n", test, error );
      assert( error == DISK_GEOM );
    }
    assert( !output && !output_length && !memcmp( &disk, &before, sizeof( disk ) ) );
    assert( !memcmp( original, disk.data, size ) );
    libspectrum_free( original ); disk_close( &disk );
  }
}

static void
edsk_check_generated( void )
{
  enum edsk_fixture_kind kind;
  for( kind = EDSK_CLASSIC; kind <= EDSK_FULL_32K_FM; kind++ ) {
    disk_t disk = { 0 }, before;
    libspectrum_byte *image, *output;
    size_t length, output_length;
    int error, start, j;

    image = edsk_fixture( kind, &length );
    disk.flag = DISK_FLAG_PLUS3_CPC;
    error = disk_read_buffer( &disk, image, length, LIBSPECTRUM_ID_DISK_ECPC );
    libspectrum_free( image );
    assert( error == DISK_OK );
    disk.dirty = disk.wrprot = 1; disk.i = 37;
    disk.filename = utils_safe_strdup( "deleted-source.dsk" );
    if( kind == EDSK_WEAK || kind == EDSK_WRAP ) {
      start = kind == EDSK_WEAK ? 145 : 6045;
      for( j = 0; j < ( kind == EDSK_WEAK ? 128 : 512 ); j++ )
        assert( !!bitmap_test( disk.weak, ( start + j ) % disk.c_bpt ) ==
                ( j == 7 || j == ( kind == EDSK_WEAK ? 127 : 511 ) ) );
    }
    if( kind == EDSK_GAP ) {
      assert( disk.track[145 + 128] == 0x12 );
      assert( !memcmp( disk.track + 145 + 130, "HELLO", 5 ) );
    }
    if( kind == EDSK_POSITIONS ) disk.track[0] = 0x5a; /* literal gap across index */
    if( kind == EDSK_GAP ) edsk_check_sector( &disk, -2, 1, 1, 1, 1 );
    if( kind == EDSK_MANY ) assert( disk.c_bpt == 6250 );
    if( kind >= EDSK_FULL_32K ) {
      assert( disk.sector_data &&
              disk.c_bpt == ( kind == EDSK_FULL_32K_FM ? 3125 : 6250 ) );
      edsk_check_controller( &disk, 0x31, kind == EDSK_FULL_32K_GAP, 0 );
      edsk_check_controller( &disk, 0x31, kind == EDSK_FULL_32K_GAP, 1 );
      edsk_check_controller( &disk, 0x31, kind == EDSK_FULL_32K_GAP, 2 );
      assert( disk_export_buffer( &disk, DISK_UDI, &output, &output_length ) == DISK_GEOM );
    }
    output = edsk_round_trip( &disk, &output_length );
    assert( output[256 + 18] == ( kind == EDSK_HD ? 2 : 1 ) );
    assert( output[256 + 19] ==
            ( kind == EDSK_FM || kind == EDSK_FULL_32K_FM ? 1 : 2 ) );
    if( kind == EDSK_MANY )
      assert( output[256 + 21] == 32 && output[256 + 22] == 3 );
    if( kind == EDSK_LARGE_6_7 )
      assert( output[256 + 27] == 6 && output[256 + 35] == 7 );
    if( kind == EDSK_LARGE ) {
      assert( output[256 + 27] == 8 && output[256 + 35] == 255 );
      assert( utils_read_le16( output + 256 + 30 ) < 32768 );
    }
    libspectrum_free( output );
    edsk_check_auto_save( &disk, kind == EDSK_CLASSIC );
    if( kind >= EDSK_FULL_32K ) edsk_check_observation_write( &disk );
    if( kind == EDSK_WEAK ) {
      /* EDSK cannot combine copies and literal gap bytes in one record.
         Never flatten that state or substitute unchanged source bytes. */
      disk.track[145 + 130] = 0x5a;
      memcpy( &before, &disk, sizeof( before ) );
      output = NULL; output_length = 0;
      assert( disk_export_buffer( &disk, DISK_ECPC, &output,
                                   &output_length ) == DISK_GEOM );
      assert( !output && !output_length && !memcmp( &disk, &before, sizeof( disk ) ) );
    }
    disk_close( &disk );
  }
}

static void
edsk_check_manifest( void )
{
  const char *manifest = getenv( "FUSE_TEST_EDSK_MANIFEST" );
  char path[PATH_MAX];
  FILE *list;
  unsigned int accepted = 0, rejected = 0;

  if( !manifest ) return;
  list = fopen( manifest, "r" ); assert( list );
  while( fgets( path, sizeof( path ), list ) ) {
    utils_file file;
    disk_t disk = { 0 };
    libspectrum_id_t format;
    libspectrum_byte *output;
    size_t length, size = strlen( path );
    int error;
    assert( size && path[size - 1] == '\n' );
    path[size - 1] = 0;
    assert( !utils_read_file( path, &file ) );
    format = file.length >= 8 && !memcmp( file.buffer, "EXTENDED", 8 ) ?
      LIBSPECTRUM_ID_DISK_ECPC : LIBSPECTRUM_ID_DISK_CPC;
    disk.flag = DISK_FLAG_PLUS3_CPC;
    error = disk_read_buffer( &disk, file.buffer, file.length, format );
    if( error ) {
      fprintf( stderr, "EDSK manifest read rejected: %s: %s\n",
               path, disk_strerror( error ) );
      rejected++;
      utils_close_file( &file ); disk_close( &disk );
      continue;
    }
    utils_close_file( &file );
    disk.filename = utils_safe_strdup( path );
    output = edsk_round_trip( &disk, &length );
    libspectrum_free( output ); disk_close( &disk );
    accepted++;
  }
  assert( !ferror( list ) && !fclose( list ) && accepted + rejected );
  printf( "EDSK manifest: %u exact codec round trips; %u read rejections\n",
          accepted, rejected );
}

void
check_edsk_examples( void )
{
  static const char *names[] = {
    "copies.dsk", "32k.dsk", "32sectors.dsk", "gap3.dsk", "offsets.dsk"
  };
  const char *directory = getenv( "FUSE_TEST_EDSK_EXAMPLES" );
  const char *destination = getenv( "FUSE_TEST_EDSK_OUTPUT" );
  size_t i;

  edsk_check_generated();
  edsk_check_unrepresentable();
  edsk_check_large_save_merge();
  edsk_check_large_snapshot();
  edsk_check_manifest();
  if( !directory ) return;
  for( i = 0; i < sizeof( names ) / sizeof( names[0] ); i++ ) {
    char path[PATH_MAX];
    utils_file file;
    disk_t disk = { 0 };
    libspectrum_byte *output;
    size_t length;
    int error;
    assert( snprintf( path, sizeof( path ), "%s/%s", directory, names[i] ) < sizeof( path ) );
    assert( !utils_read_file( path, &file ) );
    disk.flag = DISK_FLAG_PLUS3_CPC;
    error = disk_read_buffer( &disk, file.buffer, file.length, LIBSPECTRUM_ID_DISK_ECPC );
    utils_close_file( &file );
    {
      assert( error == DISK_OK );
      if( i == 1 ) {
        int sector;
        edsk_check_controller( &disk, 8, 1, 0 );
        for( sector = 0; sector < 8; sector++ )
          edsk_check_sector( &disk, sector, 0, 0, sector, -1 );
      }
      output = edsk_round_trip( &disk, &length );
      if( destination ) {
        assert( snprintf( path, sizeof( path ), "%s/%s", destination, names[i] ) < sizeof( path ) );
        assert( !utils_write_file( path, output, length ) );
      }
      printf( "%s: exact track/maps/read-stream round trip (%lu bytes)\n",
              names[i], (unsigned long)length );
      libspectrum_free( output );
    }
    disk_close( &disk );
  }
}
