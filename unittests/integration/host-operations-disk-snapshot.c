/* host-operations-disk-snapshot.c: embedded floppy API integration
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
#include "fuse-host-settings.h"
#include "peripherals/disk/snapshot-media.h"
#include "peripherals/disk/beta.h"
#include "peripherals/disk/plusd.h"
#include "peripherals/disk/opus.h"

extern int null_ui_query_calls;
static const struct {
  fuse_disk_controller controller;
  int slot;
} slots[] = {
  { FUSE_DISK_CONTROLLER_BETA, 0 }, { FUSE_DISK_CONTROLLER_BETA, 1 },
  { FUSE_DISK_CONTROLLER_BETA, 2 }, { FUSE_DISK_CONTROLLER_BETA, 3 },
  { FUSE_DISK_CONTROLLER_PLUSD, 0 }, { FUSE_DISK_CONTROLLER_PLUSD, 1 },
  { FUSE_DISK_CONTROLLER_OPUS, 0 }, { FUSE_DISK_CONTROLLER_OPUS, 1 }
};

static fdd_t *
get_drive( int i )
{
  const disk_drive_info_t *drive = disk_drive_find( slots[i].controller, slots[i].slot );
  assert( drive && drive->fdd && drive->is_available() );
  return drive->fdd;
}

static libspectrum_dword image_hashes[8];

static libspectrum_dword
image_hash( const disk_t *disk )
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
check_memory_codec( disk_type_t type, libspectrum_id_t format, size_t size )
{
  disk_t disk = { 0 }, decoded = { 0 };
  libspectrum_byte *input = NULL, *output = NULL, *before;
  size_t length = 0, raw_size;
  int status;
  if( type == DISK_UDI ) assert( disk_new( &disk, 2, 80, DISK_DD, DISK_UDI ) == DISK_OK );
  else {
    input = libspectrum_new0( libspectrum_byte, size );
    assert( disk_read_buffer( &disk, input, size, format ) == DISK_OK );
  }
  assert( !disk.filename );
  raw_size = (size_t)disk.sides * disk.cylinders * disk.tlen;
  before = libspectrum_new( libspectrum_byte, raw_size );
  memcpy( before, disk.data, raw_size );
  disk.dirty = 1;
  DISK_SET_TRACK( (&disk), 0, 2 ); disk.i = 17;
  {
    libspectrum_byte *position = disk.track;
    status = disk_export_buffer( &disk, type, &output, &length );
    if( status ) fprintf( stderr, "memory export type=%d failed: %s\n", type, disk_strerror( status ) );
    assert( status == DISK_OK && output && length );
    assert( disk.track == position && disk.i == 17 && disk.dirty && !disk.filename );
  }
  assert( !memcmp( before, disk.data, raw_size ) );
  assert( disk_read_buffer( &decoded, output, length, format ) == DISK_OK );
  assert( decoded.sides == disk.sides && decoded.cylinders == disk.cylinders );
  disk_close( &disk ); disk_close( &decoded );
  libspectrum_free( before ); libspectrum_free( input ); libspectrum_free( output );
}

static void
load_images( void )
{
  int i;
  for( i = 0; i < 8; i++ ) {
    libspectrum_byte *image;
    size_t length, j;
    char path[40];
    fuse_open_request request;
    if( i < 4 ) {
      disk_t disk = { 0 };
      assert( disk_new( &disk, 2, 80, DISK_DD, DISK_UDI ) == DISK_OK );
      assert( disk_export_buffer( &disk, DISK_UDI, &image, &length ) == DISK_OK );
      disk_close( &disk );
      snprintf( path, sizeof( path ), "snapshot-drive-%d.udi", i );
    } else {
      length = i < 6 ? 819200 : 184320;
      image = libspectrum_new( libspectrum_byte, length );
      for( j = 0; j < length; j++ ) image[j] = ( j / 512 + i ) & 0xff;
      snprintf( path, sizeof( path ), "snapshot-drive-%d.%s", i,
                i < 6 ? ( i == 4 ? "mgt" : "img" ) : "opd" );
    }
    assert( !utils_write_file( path, image, length ) );
    libspectrum_free( image );
    assert( fuse_host_insert_disk_file( slots[i].controller, slots[i].slot,
                                       path, &request ) == OK && !request.id );
    assert( !remove( path ) );
    get_drive( i )->c_cylinder = i + 1;
    fdd_set_head( get_drive( i ), 0 );
    fdd_wrprot( get_drive( i ), i & 1 );
    get_drive( i )->disk.dirty = 1;
    /* Make live, unsaved raw-track edits after deleting the source file. */
    if( i < 4 ) get_drive( i )->disk.data[3] ^= 0x11 + i;
    image_hashes[i] = image_hash( &get_drive( i )->disk );
  }
}

static libspectrum_snap *
read_snapshot( const char *path )
{
  utils_file file;
  libspectrum_snap *snap = libspectrum_snap_alloc();
  assert( !utils_read_file( path, &file ) );
  assert( !libspectrum_snap_read( snap, file.buffer, file.length,
                                  LIBSPECTRUM_ID_UNKNOWN, path ) );
  utils_close_file( &file );
  return snap;
}

static int
count_images( libspectrum_snap *snap )
{
  int i, count = 0;
  for( i = 0; i < 4; i++ ) count += !!libspectrum_snap_beta_disk_data( snap, i );
  for( i = 0; i < 2; i++ ) count += !!libspectrum_snap_plusd_disk_data( snap, i ) +
                                    !!libspectrum_snap_opus_disk_data( snap, i );
  return count;
}

static void
check_atomic_restore( void )
{
  fuse_open_request request, next;
  libspectrum_byte *old[8];
  int i;
  for( i = 0; i < 8; i++ ) {
    old[i] = get_drive( i )->disk.data;
    get_drive( i )->disk.dirty = 1;
    get_drive( i )->c_cylinder = 20 + i;
  }
  z80.pc.w = 0x9234;
  assert( fuse_host_open_file( "disks.szx", &request ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
  for( i = 0; i < 8; i++ ) {
    int j;
    assert( request.question == FUSE_OPEN_REPLACE_SNAPSHOT_DISK &&
            request.detail.floppy.controller == slots[i].controller &&
            request.detail.floppy.slot == slots[i].slot );
    for( j = 0; j < 8; j++ )
      assert( get_drive( j )->disk.data == old[j] && get_drive( j )->disk.dirty &&
              get_drive( j )->c_cylinder == 20 + j );
    assert( z80.pc.w == 0x9234 );
    if( i < 7 ) {
      assert( fuse_host_answer_snapshot_disk( request.id, FUSE_MEDIA_DECISION_DISCARD,
                                             NULL, &next ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
      assert( next.id != request.id );
      request = next;
    }
  }
  assert( fuse_host_answer_snapshot_disk( request.id, FUSE_MEDIA_DECISION_CANCEL,
                                         NULL, &next ) == FUSE_HOST_OPERATION_CANCELLED );
  for( i = 0; i < 8; i++ ) assert( get_drive( i )->disk.data == old[i] && get_drive( i )->disk.dirty );
  assert( z80.pc.w == 0x9234 );

  assert( fuse_host_open_file( "disks.szx", &request ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
  for( i = 0; i < 8; i++ ) {
    fuse_host_operation_result result = fuse_host_answer_snapshot_disk( request.id,
      i ? FUSE_MEDIA_DECISION_DISCARD : FUSE_MEDIA_DECISION_KEEP, NULL, &next );
    assert( result == ( i == 7 ? OK : FUSE_HOST_OPERATION_NEEDS_DECISION ) );
    request = next;
  }
  assert( z80.pc.w == 0x8123 && get_drive( 0 )->disk.data == old[0] &&
          get_drive( 0 )->disk.dirty && get_drive( 0 )->c_cylinder == 20 );
  for( i = 1; i < 8; i++ ) {
    fdd_t *drive = get_drive( i );
    assert( drive->loaded && !drive->disk.filename && !drive->disk.dirty &&
            drive->c_cylinder == i + 1 && drive->wrprot == ( i & 1 ) &&
            image_hash( &drive->disk ) == image_hashes[i] );
  }
  assert( !beta_snapshot_disk_busy() && !plusd_snapshot_disk_busy() && !opus_snapshot_disk_busy() );
  {
    libspectrum_snap *state = libspectrum_snap_alloc();
    assert( !snapshot_copy_to( state ) );
    assert( libspectrum_snap_beta_track( state ) == 2 &&
            libspectrum_snap_beta_sector( state ) == 7 &&
            libspectrum_snap_beta_data( state ) == 9 &&
            libspectrum_snap_plusd_track( state ) == 6 &&
            libspectrum_snap_opus_track( state ) == 8 );
    assert( get_drive( 1 )->selected && !get_drive( 0 )->selected &&
            get_drive( 5 )->selected && !get_drive( 4 )->selected &&
            get_drive( 7 )->selected && !get_drive( 6 )->selected );
    libspectrum_snap_free( state );
  }
  z80.pc.w = 0x9234;
  assert( fuse_host_open_file( "disks.szx", &request ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( fuse_host_answer_snapshot_disk( request.id, FUSE_MEDIA_DECISION_SAVE,
    "missing-directory/old.udi", &next ) == FUSE_HOST_OPERATION_MEDIA_ERROR );
  assert( z80.pc.w == 0x9234 && get_drive( 0 )->disk.dirty );
  assert( fuse_host_open_file( "disks.szx", &request ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( fuse_host_answer_snapshot_disk( request.id, FUSE_MEDIA_DECISION_SAVE,
                                         "old-beta.udi", &next ) == OK );
  assert( !request.id || !next.id );
  assert( !get_drive( 0 )->disk.dirty && !get_drive( 0 )->disk.filename &&
          image_hash( &get_drive( 0 )->disk ) == image_hashes[0] );
  assert( !remove( "old-beta.udi" ) );
}

static void
write_snapshot_object( const char *path, libspectrum_snap *snap )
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
check_absent_and_invalid( void )
{
  libspectrum_snap *snap = read_snapshot( "disks.szx" );
  fuse_open_request request;
  libspectrum_byte *old[8];
  int i;
  /* No image for the last drive must leave its medium and position alone. */
  libspectrum_free( libspectrum_snap_opus_disk_data( snap, 1 ) );
  libspectrum_snap_set_opus_disk_data( snap, 1, NULL );
  libspectrum_snap_set_opus_disk_length( snap, 1, 0 );
  write_snapshot_object( "absent-disk.szx", snap );
  libspectrum_snap_free( snap );
  get_drive( 7 )->disk.dirty = 1;
  get_drive( 7 )->c_cylinder = 25;
  old[7] = get_drive( 7 )->disk.data;
  assert( fuse_host_open_file( "absent-disk.szx", &request ) == OK && !request.id );
  assert( get_drive( 7 )->disk.data == old[7] && get_drive( 7 )->disk.dirty &&
          get_drive( 7 )->c_cylinder == 25 );

  snap = read_snapshot( "disks.szx" );
  libspectrum_snap_set_beta_disk_length( snap, 0, 1 );
  write_snapshot_object( "invalid-disk.szx", snap );
  libspectrum_snap_free( snap );
  for( i = 0; i < 8; i++ ) old[i] = get_drive( i )->disk.data;
  z80.pc.w = 0x9234;
  assert( fuse_host_open_file( "invalid-disk.szx", &request ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR && !request.id );
  assert( z80.pc.w == 0x9234 );
  for( i = 0; i < 8; i++ ) assert( get_drive( i )->disk.data == old[i] );
  snap = read_snapshot( "disks.szx" );
  libspectrum_snap_set_beta_active( snap, 0 );
  write_snapshot_object( "disabled-disk.szx", snap );
  libspectrum_snap_free( snap );
  assert( fuse_host_open_file( "disabled-disk.szx", &request ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR && !request.id );
  assert( z80.pc.w == 0x9234 );
  for( i = 0; i < 8; i++ ) assert( get_drive( i )->disk.data == old[i] );
  {
    disk_snapshot *prepared = NULL;
    snap = read_snapshot( "disks.szx" );
    libspectrum_snap_set_beta_disk_cylinder( snap, 0, -1 );
    assert( disk_snapshot_prepare( snap, &prepared ) && !prepared );
    libspectrum_snap_free( snap );
  }
  assert( !remove( "absent-disk.szx" ) && !remove( "invalid-disk.szx" ) &&
          !remove( "disabled-disk.szx" ) );
}

static void
check_controller_capture_loss( void )
{
  libspectrum_snap *snap;
  int flags = 0, paged = beta_active;
  fuse_engine_begin_operation();
  beta_page();
  fdd_motoron( get_drive( 0 ), 1 );
  snap = libspectrum_snap_alloc();
  assert( !snapshot_copy_to( snap ) && !disk_snapshot_capture( snap, &flags ) &&
          !( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS ) );
  libspectrum_snap_free( snap );
  beta_cr_write( 0x001f, 0x40 );
  assert( beta_snapshot_disk_busy() );
  snap = libspectrum_snap_alloc(); flags = 0;
  assert( !snapshot_copy_to( snap ) && !disk_snapshot_capture( snap, &flags ) &&
          ( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS ) );
  libspectrum_snap_free( snap );
  snap = libspectrum_snap_alloc(); flags = 0;
  assert( !snapshot_copy_to( snap ) && !snapshot_capture_media( snap, &flags, 0 ) &&
          !count_images( snap ) && ( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS ) );
  libspectrum_snap_free( snap );
  beta_cr_write( 0x001f, 0xd0 );
  assert( !beta_snapshot_disk_busy() );
  fdd_motoron( get_drive( 0 ), 0 );
  if( !paged ) beta_unpage();
  fuse_engine_end_operation();
}

static void
check_unsupported_capture( void )
{
  disk_t *disk = &get_drive( 4 )->disk;
  disk_t before = *disk;
  libspectrum_byte weak;
  fuse_open_request request;
  libspectrum_snap *snap;
  int queries = null_ui_query_calls;
  settings_current.snapshot_include_disks = 1;
  DISK_SET_TRACK( disk, 0, 0 );
  weak = disk->weak[0];
  disk->weak[0] |= 1;
  disk->have_weak = 1;
  disk->dirty = 1;
  /* MGT/IMG cannot preserve weak data, and PDSK has no raw-track format. */
  assert( fuse_host_save_snapshot_file( "unsupported-disks.szx" ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR );
  assert( null_ui_query_calls == queries );
  assert( fuse_host_request_snapshot_save( "unsupported-disks.szx", &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( request.question == FUSE_OPEN_SAVE_SNAPSHOT_WITHOUT_MEDIA );
  assert( fuse_host_answer_snapshot_save( request.id, 0 ) == FUSE_HOST_OPERATION_CANCELLED );
  assert( !fopen( "unsupported-disks.szx", "rb" ) && disk->dirty && ( disk->weak[0] & 1 ) );
  assert( fuse_host_request_snapshot_save( "unsupported-disks.szx", &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( fuse_host_answer_snapshot_save( request.id, 1 ) == OK );
  snap = read_snapshot( "unsupported-disks.szx" );
  assert( !count_images( snap ) && !libspectrum_snap_tape_data( snap ) );
  libspectrum_snap_free( snap );
  /* Earlier successfully exported Beta images must not leak into the file. */
  assert( disk->dirty && ( disk->weak[0] & 1 ) );
  disk->weak[0] = weak;
  *disk = before;
  assert( !remove( "unsupported-disks.szx" ) );
}

static void
check_disk_rzx( void )
{
  utils_file file;
  libspectrum_rzx *recording;
  libspectrum_rzx_iterator it;
  fuse_open_request request, next;
  libspectrum_byte *mounted[8];
  int frame, i, snapshots = 0, queries = null_ui_query_calls;
  settings_current.snapshot_include_disks = 0;
  writebyte_internal( 0x8000, 0 );
  writebyte_internal( 0x8001, 0x18 );
  writebyte_internal( 0x8002, 0xfd );
  z80.pc.w = 0x8000; z80.sp.w = 0x9000;
  z80.iff1 = z80.iff2 = 0;
  assert( fuse_host_start_rzx_recording( "disk-media.rzx", 1 ) == OK );
  assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  settings_current.snapshot_include_disks = 1;
  assert( fuse_host_insert_rzx_snapshot() == OK );
  assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  assert( fuse_host_stop_rzx() == OK );
  recording = libspectrum_rzx_alloc();
  assert( !utils_read_file( "disk-media.rzx", &file ) );
  assert( !libspectrum_rzx_read( recording, file.buffer, file.length ) );
  utils_close_file( &file );
  for( it = libspectrum_rzx_iterator_begin( recording ); it;
       it = libspectrum_rzx_iterator_next( it ) )
    if( libspectrum_rzx_iterator_get_type( it ) == LIBSPECTRUM_RZX_SNAPSHOT_BLOCK ) {
      assert( count_images( libspectrum_rzx_iterator_get_snap( it ) ) ==
              ( snapshots ? 0 : 8 ) );
      snapshots++;
    }
  assert( snapshots == 3 );
  libspectrum_rzx_free( recording );
  for( i = 0; i < 8; i++ ) {
    fuse_media_decision_id id;
    fuse_host_operation_result result = fuse_host_eject_disk( slots[i].controller,
                                                             slots[i].slot, &id );
    if( result == FUSE_HOST_OPERATION_NEEDS_DECISION )
      assert( fuse_host_answer_disk_eject( id, FUSE_MEDIA_DECISION_DISCARD, NULL,
                                           &request ) == OK );
    else assert( result == OK );
  }
  assert( fuse_host_play_rzx( "disk-media.rzx", &request ) == OK && !request.id );
  for( i = 0; i < 8; i++ ) {
    assert( get_drive( i )->loaded && !get_drive( i )->disk.filename &&
            image_hash( &get_drive( i )->disk ) == image_hashes[i] );
    mounted[i] = get_drive( i )->disk.data;
    get_drive( i )->disk.dirty = 1;
    get_drive( i )->c_cylinder = 30 + i;
  }
  for( frame = 0; frame < 10 && rzx_playback; frame++ ) {
    assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
    for( i = 0; i < 8; i++ )
      assert( get_drive( i )->disk.data == mounted[i] && get_drive( i )->disk.dirty &&
              get_drive( i )->c_cylinder == 30 + i );
  }
  assert( !rzx_playback && null_ui_query_calls == queries );
  /* Borrowed RZX snapshot decisions must also clean up when cancelled. */
  assert( fuse_host_play_rzx( "disk-media.rzx", &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( request.question == FUSE_OPEN_REPLACE_SNAPSHOT_DISK &&
          !request.detail.floppy.has_save_target );
  assert( fuse_host_answer_snapshot_disk( request.id, FUSE_MEDIA_DECISION_SAVE,
                                         NULL, &next ) == FUSE_HOST_OPERATION_INVALID_ARGUMENT );
  assert( fuse_host_answer_snapshot_disk( request.id, FUSE_MEDIA_DECISION_CANCEL,
                                         NULL, &next ) == FUSE_HOST_OPERATION_CANCELLED );
  assert( !rzx_playback );
  assert( fuse_host_answer_snapshot_disk( request.id, FUSE_MEDIA_DECISION_DISCARD,
                                         NULL, &next ) == FUSE_HOST_OPERATION_STALE );
  assert( !remove( "disk-media.rzx" ) );
}

void
check_disk_snapshots( void )
{
  settings_info *settings;
  libspectrum_snap *snap;
  int i, flags = 0;
  check_memory_codec( DISK_UDI, LIBSPECTRUM_ID_DISK_UDI, 0 );
  check_memory_codec( DISK_MGT, LIBSPECTRUM_ID_DISK_MGT, 819200 );
  check_memory_codec( DISK_IMG, LIBSPECTRUM_ID_DISK_IMG, 819200 );
  check_memory_codec( DISK_OPD, LIBSPECTRUM_ID_DISK_OPD, 184320 );
  assert( settings_current.snapshot_include_disks );
  assert( fuse_host_copy_settings( &settings ) == OK );
  settings->snapshot_include_disks = 0;
  settings->beta128 = settings->plusd = settings->opus = 1;
  settings->beta128_48boot = 0;
  assert( fuse_host_apply_settings( settings, 1 ) == OK );
  fuse_host_free_settings( settings );
  load_images();
  z80.pc.w = 0x8123;
  assert( fuse_host_save_snapshot_file( "no-disks.szx" ) == OK );
  snap = read_snapshot( "no-disks.szx" );
  assert( !count_images( snap ) ); libspectrum_snap_free( snap );
  assert( fuse_host_copy_settings( &settings ) == OK );
  settings->snapshot_include_disks = 1;
  assert( fuse_host_apply_settings( settings, 0 ) == OK );
  fuse_host_free_settings( settings );
  snap = libspectrum_snap_alloc();
  assert( !snapshot_copy_to( snap ) && !disk_snapshot_capture( snap, &flags ) );
  assert( count_images( snap ) == 8 && !flags );
  libspectrum_snap_free( snap );
  assert( fuse_host_save_snapshot_file( "disks.szx" ) == OK );
  snap = read_snapshot( "disks.szx" ); assert( count_images( snap ) == 8 );
  assert( libspectrum_snap_beta_disk_format( snap, 0 ) == LIBSPECTRUM_ID_DISK_UDI &&
          libspectrum_snap_plusd_disk_format( snap, 1 ) == LIBSPECTRUM_ID_DISK_IMG &&
          libspectrum_snap_opus_disk_format( snap, 1 ) == LIBSPECTRUM_ID_DISK_OPD );
  libspectrum_snap_set_beta_track( snap, 2 );
  libspectrum_snap_set_beta_sector( snap, 7 );
  libspectrum_snap_set_beta_data( snap, 9 );
  libspectrum_snap_set_beta_system( snap, 0x3d );
  libspectrum_snap_set_plusd_track( snap, 6 );
  libspectrum_snap_set_plusd_control( snap, 2 );
  libspectrum_snap_set_opus_track( snap, 8 );
  libspectrum_snap_set_opus_data_reg_a( snap, 2 );
  write_snapshot_object( "disks.szx", snap );
  libspectrum_snap_free( snap );
  for( i = 0; i < 8; i++ ) assert( get_drive( i )->disk.dirty );
  check_atomic_restore();
  check_absent_and_invalid();
  check_controller_capture_loss();
  check_unsupported_capture();
  check_disk_rzx();
  settings_current.snapshot_include_disks = 0;
  assert( !remove( "disks.szx" ) && !remove( "no-disks.szx" ) );
}
