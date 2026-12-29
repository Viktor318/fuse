/* host-operations-plus3-snapshot.c: embedded +3 media integration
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
#include "machines/specplus3.h"
#include "peripherals/disk/upd_fdc.h"
#include "peripherals/disk/snapshot-media.h"

extern int null_ui_query_calls;

static fdd_t *
plus3_drive( int slot )
{
  return disk_drive_find( FUSE_DISK_CONTROLLER_PLUS3, slot )->fdd;
}

static libspectrum_dword
plus3_image_hash( const disk_t *disk )
{
  disk_t copy = *disk, *d = &copy;
  libspectrum_dword hash = 5381;
  int track, j;
  for( track = 0; track < d->sides * d->cylinders; track++ ) {
    DISK_SET_TRACK_IDX( d, track );
    for( j = 0; j < d->c_bpt + 3 * DISK_CLEN( d->c_bpt ); j++ )
      hash = ( hash * 33 ) ^ d->track[j];
  }
  return hash;
}

static void
plus3_fixture( libspectrum_byte *data, int extended, int seed )
{
  int side;
  memset( data, 0, 1792 );
  memcpy( data, extended ? "EXTENDED CPC DSK File\r\nDisk-Info\r\n" :
                           "MV - CPCEMU Disk-File\r\nDisk-Info\r\n", 34 );
  data[0x30] = 1; data[0x31] = 2;
  if( extended ) data[0x34] = data[0x35] = 3;
  else data[0x33] = 3;
  for( side = 0; side < 2; side++ ) {
    libspectrum_byte *p = data + 256 + side * 768;
    memcpy( p, "Track-Info\r\n", 12 );
    p[0x11] = p[0x19] = side;
    p[0x14] = p[0x1b] = 2;
    p[0x15] = p[0x1a] = 1;
    p[0x16] = 0x4e; p[0x17] = 0xe5;
    if( extended ) p[0x1f] = 2;
    memset( p + 256, seed + side, 512 );
  }
}

static libspectrum_snap *
plus3_read_snapshot( const char *path )
{
  utils_file file;
  libspectrum_snap *snap = libspectrum_snap_alloc();
  assert( !utils_read_file( path, &file ) );
  assert( !libspectrum_snap_read( snap, file.buffer, file.length,
                                  LIBSPECTRUM_ID_UNKNOWN, path ) );
  utils_close_file( &file );
  return snap;
}

static void
plus3_write_snapshot( const char *path, libspectrum_snap *snap )
{
  libspectrum_byte *data = NULL;
  size_t length = 0;
  int flags;
  assert( !libspectrum_snap_write( &data, &length, &flags, snap,
                                   LIBSPECTRUM_ID_SNAPSHOT_SZX, NULL, 0 ) );
  assert( !utils_write_file( path, data, length ) );
  libspectrum_free( data );
}

static void
plus3_load_images( libspectrum_dword hashes[2] )
{
  int slot;
  for( slot = 0; slot < 2; slot++ ) {
    const char *path = slot ? "source-b.dsk" : "source-a.dsk";
    libspectrum_byte data[1792];
    fuse_open_request request;
    disk_t changed = { 0 };
    fdd_t *fdd;
    char *target;
    plus3_fixture( data, slot, 0x20 + slot * 32 );
    assert( !utils_write_file( path, data, sizeof( data ) ) );
    assert( fuse_host_insert_disk_file( FUSE_DISK_CONTROLLER_PLUS3, slot,
                                       path, &request ) == OK );
    fdd = plus3_drive( slot );
    /* Replace sector contents in memory while retaining the original target;
       the host file still contains the old bytes until it is deleted below. */
    data[512] ^= 0x40;
    changed.flag = DISK_FLAG_PLUS3_CPC;
    assert( disk_read_buffer( &changed, data, sizeof( data ), slot ?
      LIBSPECTRUM_ID_DISK_ECPC : LIBSPECTRUM_ID_DISK_CPC ) == DISK_OK );
    target = fdd->disk.filename; fdd->disk.filename = NULL;
    fdd_unload( fdd ); disk_close( &fdd->disk );
    fdd->disk = changed; fdd->disk.filename = target;
    assert( !fdd_load( fdd, 0 ) );
    fdd->disk.dirty = 1;
    hashes[slot] = plus3_image_hash( &fdd->disk );
    assert( !remove( path ) );
  }
  assert( fuse_host_set_disk_flipped( FUSE_DISK_CONTROLLER_PLUS3, 0, 1 ) == OK );
}

static void
plus3_check_restore( const libspectrum_dword hashes[2] )
{
  fuse_open_request question, next;
  libspectrum_byte *old[2];
  int slot;
  for( slot = 0; slot < 2; slot++ ) {
    old[slot] = plus3_drive( slot )->disk.data;
    plus3_drive( slot )->c_cylinder = 3 + slot;
    plus3_drive( slot )->tr00 = 0;
    specplus3_fdc->pcn[slot] = 3 + slot;
  }
  z80.pc.w = 0x9234;
  assert( fuse_host_open_file( "plus3.szx", &question ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( question.question == FUSE_OPEN_REPLACE_SNAPSHOT_DISK &&
          question.detail.floppy.controller == FUSE_DISK_CONTROLLER_PLUS3 &&
          question.detail.floppy.slot == 0 );
  assert( fuse_host_answer_snapshot_disk( question.id, FUSE_MEDIA_DECISION_DISCARD,
                                         NULL, &next ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( next.id != question.id && next.detail.floppy.slot == 1 );
  assert( z80.pc.w == 0x9234 && plus3_drive( 0 )->disk.data == old[0] &&
          plus3_drive( 1 )->disk.data == old[1] );
  assert( fuse_host_answer_snapshot_disk( next.id, FUSE_MEDIA_DECISION_CANCEL,
                                         NULL, &question ) == FUSE_HOST_OPERATION_CANCELLED );
  assert( z80.pc.w == 0x9234 && plus3_drive( 0 )->disk.data == old[0] &&
          plus3_drive( 1 )->disk.data == old[1] );
  assert( fuse_host_open_file( "plus3.szx", &question ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( fuse_host_answer_snapshot_disk( question.id, FUSE_MEDIA_DECISION_KEEP,
                                         NULL, &next ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( fuse_host_answer_snapshot_disk( next.id, FUSE_MEDIA_DECISION_DISCARD,
                                         NULL, &question ) == OK );
  assert( z80.pc.w == 0x8123 && plus3_drive( 0 )->disk.data == old[0] &&
          plus3_drive( 0 )->disk.dirty && plus3_drive( 0 )->c_cylinder == 3 &&
          specplus3_fdc->pcn[0] == 3 );
  assert( !plus3_drive( 1 )->disk.filename && !plus3_drive( 1 )->disk.dirty &&
          plus3_image_hash( &plus3_drive( 1 )->disk ) == hashes[1] );
  z80.pc.w = 0x9234;
  assert( fuse_host_open_file( "plus3.szx", &question ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( fuse_host_answer_snapshot_disk( question.id, FUSE_MEDIA_DECISION_SAVE,
    "missing-directory/old.dsk", &next ) == FUSE_HOST_OPERATION_MEDIA_ERROR );
  assert( z80.pc.w == 0x9234 && plus3_drive( 0 )->disk.dirty );
  assert( fuse_host_open_file( "plus3.szx", &question ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( fuse_host_answer_snapshot_disk( question.id, FUSE_MEDIA_DECISION_SAVE,
                                         "old-a.dsk", &next ) == OK );
  for( slot = 0; slot < 2; slot++ )
    assert( !plus3_drive( slot )->disk.filename && !plus3_drive( slot )->disk.dirty &&
            plus3_image_hash( &plus3_drive( slot )->disk ) == hashes[slot] );
  assert( plus3_drive( 0 )->upsidedown && !plus3_drive( 1 )->upsidedown );
  assert( !remove( "old-a.dsk" ) );
}

static void
plus3_check_codecs( void )
{
  disk_t disk = { 0 }, decoded = { 0 };
  libspectrum_byte image[1536] = { 0 }, *output = NULL;
  size_t length = 0;
  libspectrum_dword before;
  int side;
  /* Different sector sizes on the two tracks require extended DSK. */
  memcpy( image, "EXTENDED CPC DSK File\r\nDisk-Info\r\n", 34 );
  image[0x30] = 1; image[0x31] = 2;
  image[0x34] = 2; image[0x35] = 3;
  for( side = 0; side < 2; side++ ) {
    libspectrum_byte *p = image + ( side ? 768 : 256 );
    int size = 256 << side;
    memcpy( p, "Track-Info\r\n", 12 );
    p[0x11] = p[0x19] = side;
    p[0x14] = p[0x1b] = side + 1;
    p[0x15] = p[0x1a] = 1;
    p[0x16] = 0x4e; p[0x17] = 0xe5;
    p[0x1f] = size >> 8;
    memset( p + 256, 0x60 + side, size );
  }
  disk.flag = DISK_FLAG_PLUS3_CPC;
  assert( disk_read_buffer( &disk, image, sizeof( image ), LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
  before = plus3_image_hash( &disk );
  disk.dirty = 1; disk.i = 17;
  assert( disk_export_buffer( &disk, DISK_ECPC, &output, &length ) == DISK_OK );
  assert( disk.i == 17 && disk.dirty && plus3_image_hash( &disk ) == before );
  decoded.flag = DISK_FLAG_PLUS3_CPC;
  assert( disk_read_buffer( &decoded, output, length, LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
  assert( plus3_image_hash( &decoded ) == before );
  libspectrum_free( output ); disk_close( &disk ); disk_close( &decoded );
  memset( &disk, 0, sizeof( disk ) );
  assert( disk_new( &disk, 1, 40, DISK_DD, DISK_UDI ) == DISK_OK );
  before = plus3_image_hash( &disk );
  assert( disk_export_buffer( &disk, DISK_ECPC, &output, &length ) == DISK_OK );
  assert( length == 256 + 15 + 40 * 2 &&
          plus3_image_hash( &disk ) == before );
  libspectrum_free( output ); disk_close( &disk );
  memset( &disk, 0, sizeof( disk ) );
  /* Serialize current weak bytes, not the original sample alternatives. */
  memset( image, 0, sizeof( image ) );
  memcpy( image, "EXTENDED CPC DSK File\r\nDisk-Info\r\n", 34 );
  image[0x30] = image[0x31] = 1; image[0x34] = 5;
  memcpy( image + 256, "Track-Info\r\n", 12 );
  image[256 + 0x14] = image[256 + 0x1b] = 2;
  image[256 + 0x15] = image[256 + 0x1a] = 1;
  image[256 + 0x16] = 0x4e; image[256 + 0x1f] = 4;
  memset( image + 512, 0x11, 512 ); memset( image + 1024, 0x22, 512 );
  disk.flag = DISK_FLAG_PLUS3_CPC;
  assert( disk_read_buffer( &disk, image, sizeof( image ), LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
  disk.dirty = 1;
  before = plus3_image_hash( &disk );
  assert( disk_export_buffer( &disk, DISK_ECPC, &output, &length ) == DISK_OK );
  memset( &decoded, 0, sizeof( decoded ) );
  decoded.flag = DISK_FLAG_PLUS3_CPC;
  assert( disk_read_buffer( &decoded, output, length,
                            LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
  assert( plus3_image_hash( &decoded ) == before );
  libspectrum_free( output ); disk_close( &disk ); disk_close( &decoded );
}

static void
plus3_check_absent_invalid( void )
{
  libspectrum_snap *snap = plus3_read_snapshot( "plus3.szx" );
  fuse_open_request request;
  libspectrum_byte *old;
  libspectrum_free( libspectrum_snap_plus3_disk_data( snap, 1 ) );
  libspectrum_snap_set_plus3_disk_data( snap, 1, NULL );
  libspectrum_snap_set_plus3_disk_length( snap, 1, 0 );
  plus3_write_snapshot( "plus3-absent.szx", snap );
  libspectrum_snap_free( snap );
  old = plus3_drive( 1 )->disk.data;
  plus3_drive( 1 )->disk.dirty = 1;
  plus3_drive( 1 )->c_cylinder = 4;
  specplus3_fdc->pcn[1] = 4;
  assert( fuse_host_open_file( "plus3-absent.szx", &request ) == OK );
  assert( plus3_drive( 1 )->disk.data == old && plus3_drive( 1 )->disk.dirty &&
          plus3_drive( 1 )->c_cylinder == 4 && specplus3_fdc->pcn[1] == 4 );
  snap = plus3_read_snapshot( "plus3.szx" );
  /* Preserve the envelope signature but corrupt the second image's geometry. */
  libspectrum_snap_plus3_disk_data( snap, 1 )[0x31] = 3;
  plus3_write_snapshot( "plus3-invalid.szx", snap );
  libspectrum_snap_free( snap );
  old = plus3_drive( 0 )->disk.data;
  z80.pc.w = 0x9234;
  assert( fuse_host_open_file( "plus3-invalid.szx", &request ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR && !request.id );
  assert( z80.pc.w == 0x9234 && plus3_drive( 0 )->disk.data == old );
  snap = plus3_read_snapshot( "plus3.szx" );
  libspectrum_snap_set_machine( snap, LIBSPECTRUM_MACHINE_48 );
  plus3_write_snapshot( "plus3-wrong-machine.szx", snap );
  libspectrum_snap_free( snap );
  assert( fuse_host_open_file( "plus3-wrong-machine.szx", &request ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR && z80.pc.w == 0x9234 );
  {
    char disabled[] = "Disabled";
    char *type = settings_current.drive_plus3b_type;
    settings_current.drive_plus3b_type = disabled;
    assert( fuse_host_open_file( "plus3.szx", &request ) == FUSE_HOST_OPERATION_MEDIA_ERROR );
    settings_current.drive_plus3b_type = type;
    assert( z80.pc.w == 0x9234 && plus3_drive( 0 )->disk.data == old );
  }
  assert( !remove( "plus3-absent.szx" ) && !remove( "plus3-invalid.szx" ) &&
          !remove( "plus3-wrong-machine.szx" ) );
}

static void
plus3_check_loss( void )
{
  libspectrum_snap *snap = libspectrum_snap_alloc();
  int flags = 0;
  fuse_engine_begin_operation();
  upd_fdc_master_reset( specplus3_fdc );
  specplus3_memoryport2_write_internal( 0x1ffd, 8 );
  assert( !snapshot_copy_to( snap ) && !snapshot_capture_media( snap, &flags, 0 ) );
  assert( !( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS ) );
  libspectrum_snap_free( snap );
  snap = libspectrum_snap_alloc(); flags = 0;
  upd_fdc_write_data( specplus3_fdc, 3 ); /* SPECIFY, awaiting its parameters. */
  assert( specplus3_fdc->cycle );
  assert( !snapshot_copy_to( snap ) && !snapshot_capture_media( snap, &flags, 0 ) &&
          ( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS ) );
  libspectrum_snap_free( snap );
  upd_fdc_master_reset( specplus3_fdc );
  specplus3_fdc->seek[1] = 1;
  snap = libspectrum_snap_alloc(); flags = 0;
  assert( !snapshot_copy_to( snap ) && !snapshot_capture_media( snap, &flags, 0 ) &&
          ( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS ) );
  libspectrum_snap_free( snap );
  upd_fdc_master_reset( specplus3_fdc );
  specplus3_fdc->pcn[1] = 4;
  snap = libspectrum_snap_alloc(); flags = 0;
  assert( !snapshot_copy_to( snap ) && !snapshot_capture_media( snap, &flags, 0 ) &&
          ( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MINOR_INFO_LOSS ) &&
          !( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS ) );
  libspectrum_snap_free( snap );
  upd_fdc_master_reset( specplus3_fdc );
  fuse_engine_end_operation();
}

static void
plus3_check_rzx( const libspectrum_dword hashes[2] )
{
  utils_file file;
  libspectrum_rzx *recording;
  libspectrum_rzx_iterator it;
  fuse_open_request request, next;
  libspectrum_byte *mounted[2];
  int slot, frame, snapshots = 0, queries = null_ui_query_calls;
  settings_current.snapshot_include_disks = 0;
  writebyte_internal( 0x8000, 0 ); writebyte_internal( 0x8001, 0x18 );
  writebyte_internal( 0x8002, 0xfd );
  z80.pc.w = 0x8000; z80.sp.w = 0x9000; z80.iff1 = z80.iff2 = 0;
  assert( fuse_host_start_rzx_recording( "plus3.rzx", 1 ) == OK );
  assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  settings_current.snapshot_include_disks = 1;
  assert( fuse_host_insert_rzx_snapshot() == OK );
  assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  assert( fuse_host_stop_rzx() == OK );
  recording = libspectrum_rzx_alloc();
  assert( !utils_read_file( "plus3.rzx", &file ) );
  assert( !libspectrum_rzx_read( recording, file.buffer, file.length ) );
  utils_close_file( &file );
  for( it = libspectrum_rzx_iterator_begin( recording ); it;
       it = libspectrum_rzx_iterator_next( it ) )
    if( libspectrum_rzx_iterator_get_type( it ) == LIBSPECTRUM_RZX_SNAPSHOT_BLOCK ) {
      libspectrum_snap *snap = libspectrum_rzx_iterator_get_snap( it );
      for( slot = 0; slot < 2; slot++ )
        assert( !!libspectrum_snap_plus3_disk_data( snap, slot ) == !snapshots );
      snapshots++;
    }
  assert( snapshots == 3 ); libspectrum_rzx_free( recording );
  for( slot = 0; slot < 2; slot++ ) {
    fuse_media_decision_id id;
    fuse_host_operation_result result = fuse_host_eject_disk(
      FUSE_DISK_CONTROLLER_PLUS3, slot, &id );
    if( result == FUSE_HOST_OPERATION_NEEDS_DECISION )
      assert( fuse_host_answer_disk_eject( id, FUSE_MEDIA_DECISION_DISCARD,
                                           NULL, &request ) == OK );
    else assert( result == OK );
  }
  assert( fuse_host_play_rzx( "plus3.rzx", &request ) == OK );
  for( slot = 0; slot < 2; slot++ ) {
    fdd_t *fdd = plus3_drive( slot );
    assert( fdd->loaded && !fdd->disk.filename &&
            plus3_image_hash( &fdd->disk ) == hashes[slot] );
    mounted[slot] = fdd->disk.data;
    fdd->disk.dirty = 1; fdd->c_cylinder = 3 + slot;
    specplus3_fdc->pcn[slot] = 3 + slot;
  }
  for( frame = 0; frame < 10 && rzx_playback; frame++ ) {
    assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
    for( slot = 0; slot < 2; slot++ )
      assert( plus3_drive( slot )->disk.data == mounted[slot] &&
              plus3_drive( slot )->disk.dirty &&
              plus3_drive( slot )->c_cylinder == 3 + slot &&
              specplus3_fdc->pcn[slot] == 3 + slot );
  }
  assert( !rzx_playback && null_ui_query_calls == queries );
  assert( fuse_host_play_rzx( "plus3.rzx", &request ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( !request.detail.floppy.has_save_target );
  assert( fuse_host_answer_snapshot_disk( request.id, FUSE_MEDIA_DECISION_SAVE,
                                         NULL, &next ) == FUSE_HOST_OPERATION_INVALID_ARGUMENT );
  assert( fuse_host_answer_snapshot_disk( request.id, FUSE_MEDIA_DECISION_CANCEL,
                                         NULL, &next ) == FUSE_HOST_OPERATION_CANCELLED );
  assert( !rzx_playback && !remove( "plus3.rzx" ) );
}

static void
plus3_check_unsupported( void )
{
  disk_t *disk = &plus3_drive( 1 )->disk;
  disk_t before = *disk;
  libspectrum_byte weak;
  fuse_open_request request;
  libspectrum_snap *snap;
  DISK_SET_TRACK( disk, 0, 0 );
  weak = disk->weak[0]; disk->weak[0] |= 1;
  disk->have_weak = disk->dirty = 1;
  settings_current.snapshot_include_disks = 1;
  assert( fuse_host_request_snapshot_save( "plus3-omit.szx", &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( request.question == FUSE_OPEN_SAVE_SNAPSHOT_WITHOUT_MEDIA );
  assert( fuse_host_answer_snapshot_save( request.id, 0 ) == FUSE_HOST_OPERATION_CANCELLED );
  assert( !fopen( "plus3-omit.szx", "rb" ) );
  assert( fuse_host_request_snapshot_save( "plus3-omit.szx", &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( fuse_host_answer_snapshot_save( request.id, 1 ) == OK );
  snap = plus3_read_snapshot( "plus3-omit.szx" );
  assert( !libspectrum_snap_plus3_disk_data( snap, 0 ) &&
          !libspectrum_snap_plus3_disk_data( snap, 1 ) );
  libspectrum_snap_free( snap );
  assert( fuse_host_start_rzx_recording( "plus3-unsupported.rzx", 1 ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR && !rzx_recording );
  assert( !fopen( "plus3-unsupported.rzx", "rb" ) );
  assert( disk->dirty && ( disk->weak[0] & 1 ) );
  disk->weak[0] = weak; *disk = before;
  assert( !remove( "plus3-omit.szx" ) );
}

void
check_plus3_snapshots( void )
{
  libspectrum_dword hashes[2];
  libspectrum_snap *snap;
  int flags = 0, slot;
  plus3_check_codecs();
  assert( fuse_host_select_machine( "plus3" ) == OK );
  assert( settings_current.snapshot_include_disks );
  {
    fuse_media_decision_id id;
    fuse_open_request request;
    assert( fuse_host_new_disk( FUSE_DISK_CONTROLLER_PLUS3, 0, &id ) == OK );
    snap = libspectrum_snap_alloc();
    /* Offset-Info also preserves the formatter's minimal-gap placeholders. */
    hashes[0] = plus3_image_hash( &plus3_drive( 0 )->disk );
    assert( !snapshot_copy_to( snap ) && !disk_snapshot_capture( snap, &flags ) &&
            libspectrum_snap_plus3_disk_data( snap, 0 ) &&
            plus3_image_hash( &plus3_drive( 0 )->disk ) == hashes[0] &&
            plus3_drive( 0 )->disk.dirty );
    libspectrum_snap_free( snap );
    assert( fuse_host_eject_disk( FUSE_DISK_CONTROLLER_PLUS3, 0, &id ) ==
            FUSE_HOST_OPERATION_NEEDS_DECISION );
    assert( fuse_host_answer_disk_eject( id, FUSE_MEDIA_DECISION_DISCARD,
                                         NULL, &request ) == OK );
  }
  flags = 0;
  plus3_load_images( hashes );
  snap = libspectrum_snap_alloc();
  assert( !snapshot_copy_to( snap ) && !disk_snapshot_capture( snap, &flags ) );
  assert( !( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS ) &&
          libspectrum_snap_plus3_drive_count( snap ) == 2 &&
          libspectrum_snap_plus3_disk_side_b( snap, 0 ) );
  for( slot = 0; slot < 2; slot++ )
    assert( libspectrum_snap_plus3_disk_data( snap, slot ) &&
            libspectrum_snap_plus3_disk_format( snap, slot ) ==
              ( slot ? LIBSPECTRUM_ID_DISK_ECPC : LIBSPECTRUM_ID_DISK_CPC ) );
  libspectrum_snap_free( snap );
  writebyte_internal( 0x8123, 0x18 ); writebyte_internal( 0x8124, 0xfe );
  z80.pc.w = 0x8123;
  assert( fuse_host_save_snapshot_file( "plus3.szx" ) == OK );
  if( getenv( "FUSE_TEST_PLUS3_SNAPSHOT_OUTPUT" ) ) {
    snap = plus3_read_snapshot( "plus3.szx" );
    plus3_write_snapshot( getenv( "FUSE_TEST_PLUS3_SNAPSHOT_OUTPUT" ), snap );
    libspectrum_snap_free( snap );
  }
  plus3_check_restore( hashes );
  {
    fuse_open_request request;
    snap = plus3_read_snapshot( "plus3.szx" );
    libspectrum_snap_set_plus3_motor_on( snap, 1 );
    plus3_write_snapshot( "plus3-motor.szx", snap );
    libspectrum_snap_free( snap );
    assert( fuse_host_open_file( "plus3-motor.szx", &request ) == OK );
    assert( plus3_drive( 0 )->motoron && plus3_drive( 1 )->motoron &&
            ( machine_current->ram.last_byte2 & 8 ) );
    assert( !remove( "plus3-motor.szx" ) );
  }
  plus3_check_absent_invalid();
  plus3_check_loss();
  plus3_check_rzx( hashes );
  plus3_check_unsupported();
  assert( !remove( "plus3.szx" ) );
}
