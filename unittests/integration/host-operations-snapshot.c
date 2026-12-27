/* host-operations-snapshot.c: snapshot media capture integration tests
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

extern int null_ui_query_calls;
extern int (*ui_null_query_test_hook)( const char *message );
static int capture_diagnostics, major_warnings, minor_warnings;

void
check_snapshot_diagnostic( void *context, fuse_diagnostic_level level,
                           const char *message )
{
  (void)context;
  if( !capture_diagnostics || level != FUSE_DIAGNOSTIC_WARNING ) return;
  if( strstr( message, "A large amount" ) ) major_warnings++;
  if( strstr( message, "Some information" ) ) minor_warnings++;
}

static int
decline_omission( const char *message )
{
  assert( strstr( message, settings_current.snapshot_include_disks ?
                  "Save without media" : "Save without the tape" ) );
  return 0;
}

static libspectrum_snap *
read_saved( const char *filename )
{
  utils_file file;
  libspectrum_snap *snap = libspectrum_snap_alloc();
  assert( !utils_read_file( filename, &file ) );
  assert( !libspectrum_snap_read( snap, file.buffer, file.length,
                                  LIBSPECTRUM_ID_UNKNOWN, filename ) );
  utils_close_file( &file );
  return snap;
}

static void
check_saved_tape( const char *filename, int included )
{
  libspectrum_snap *snap = read_saved( filename );
  assert( !!libspectrum_snap_tape_data( snap ) == included );
  if( included ) {
    assert( libspectrum_snap_tape_format( snap ) == LIBSPECTRUM_ID_TAPE_TAP );
    assert( libspectrum_snap_tape_length( snap ) == 8 &&
            libspectrum_snap_tape_block( snap ) == 1 );
    assert( libspectrum_snap_tape_data( snap )[6] == 0x42 &&
            libspectrum_snap_tape_data( snap )[7] == 0x42 );
  }
  libspectrum_snap_free( snap );
}

static void
modify_tape( libspectrum_tape_block *block, void *context )
{
  int *index = context;
  if( (*index)++ == 1 ) {
    libspectrum_byte *data = libspectrum_tape_block_data( block );
    data[0] = data[1] = 0x42;
  }
}

static void
long_comment( libspectrum_tape_block *block, void *context )
{
  char *text;
  (void)context;
  if( libspectrum_tape_block_type( block ) != LIBSPECTRUM_TAPE_BLOCK_COMMENT )
    return;
  text = libspectrum_new( char, 301 ); memset( text, 'x', 300 ); text[300] = 0;
  libspectrum_free( libspectrum_tape_block_text( block ) );
  libspectrum_tape_block_set_text( block, text );
}

static void
corrupt_recording( libspectrum_tape_block *block, void *context )
{
  libspectrum_byte *data;
  (void)context;
  assert( libspectrum_tape_block_type( block ) == LIBSPECTRUM_TAPE_BLOCK_RLE_PULSE );
  libspectrum_free( libspectrum_tape_block_data( block ) );
  data = libspectrum_new0( libspectrum_byte, 1 );
  libspectrum_tape_block_set_data( block, data );
  libspectrum_tape_block_set_data_length( block, 1 ); /* truncated RLE escape */
}

static void
install_bytes( libspectrum_byte *data, size_t length, libspectrum_id_t format )
{
  fuse_engine_begin_operation();
  tape_modified = 0;
  assert( !tape_read_buffer( data, length, format, NULL, 0 ) );
  fuse_engine_end_operation();
}

static void
check_capture_omission( void )
{
  libspectrum_byte unsupported[] = {
    'Z','X','T','a','p','e','!',0x1a,1,20,
    0x12,100,0,2,0, 0x30,3,'a','b','c', 0x31,1,3,'m','s','g'
  };
  libspectrum_byte csw[54] = { 0 };
  fuse_open_request request, next;
  fuse_media_decision_id id;
  libspectrum_snap *saved;
  int queries = null_ui_query_calls;

  install_bytes( unsupported, sizeof( unsupported ), LIBSPECTRUM_ID_TAPE_TZX );
  tape_foreach( long_comment, NULL );
  tape_modified = 1;
  z80.pc.w = 0x8123;
  /* The old prompt-free host API must fail, not open a linked UI dialog. */
  assert( fuse_host_save_snapshot_file( "omit.szx" ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR );
  assert( null_ui_query_calls == queries && tape_modified );
  assert( !fopen( "omit.szx", "rb" ) );
  assert( fuse_host_request_snapshot_save( "omit.szx", &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( request.question == ( settings_current.snapshot_include_disks ?
    FUSE_OPEN_SAVE_SNAPSHOT_WITHOUT_MEDIA : FUSE_OPEN_SAVE_SNAPSHOT_WITHOUT_TAPE ) );
  id = request.id;
  assert( fuse_run_frame() == FUSE_RUN_NEEDS_DECISION );
  assert( fuse_host_save_snapshot_file( "busy.szx" ) == FUSE_HOST_OPERATION_BUSY );
  assert( fuse_host_answer_snapshot_tape( id, FUSE_MEDIA_DECISION_KEEP,
                                         NULL, &next ) == FUSE_HOST_OPERATION_STALE );
  assert( fuse_host_answer_snapshot_save( id, 2 ) ==
          FUSE_HOST_OPERATION_INVALID_ARGUMENT );
  assert( fuse_host_answer_snapshot_save( id, 0 ) == FUSE_HOST_OPERATION_CANCELLED );
  assert( fuse_host_answer_snapshot_save( id, 1 ) == FUSE_HOST_OPERATION_STALE );
  assert( !fopen( "omit.szx", "rb" ) && tape_modified && z80.pc.w == 0x8123 );

  assert( fuse_host_request_snapshot_save( "omit.szx", &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION );
  z80.pc.w = 0x9234; /* Prove the reply writes the retained capture. */
  assert( fuse_host_answer_snapshot_save( request.id, 1 ) == OK );
  saved = read_saved( "omit.szx" );
  assert( !libspectrum_snap_tape_data( saved ) &&
          libspectrum_snap_pc( saved ) == 0x8123 );
  libspectrum_snap_free( saved );
  assert( tape_modified && z80.pc.w == 0x9234 );
  assert( !remove( "omit.szx" ) );

  assert( fuse_host_request_snapshot_save( "missing-directory/omit.szx",
                                           &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( fuse_host_answer_snapshot_save( request.id, 1 ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR );
  assert( tape_modified );

  /* A cancelled legacy save must leave an existing target untouched. */
  {
    FILE *file = fopen( "legacy-omit.szx", "wb" );
    char sentinel[4];
    assert( file && fwrite( "keep", 1, 4, file ) == 4 && !fclose( file ) );
    ui_null_query_test_hook = decline_omission;
    fuse_engine_begin_operation();
    assert( snapshot_write( "legacy-omit.szx" ) );
    fuse_engine_end_operation();
    ui_null_query_test_hook = NULL;
    file = fopen( "legacy-omit.szx", "rb" );
    assert( file && fread( sentinel, 1, 4, file ) == 4 && !fclose( file ) );
    assert( !memcmp( sentinel, "keep", 4 ) );
    fuse_engine_begin_operation();
    assert( !snapshot_write( "legacy-omit.szx" ) ); /* default Yes */
    fuse_engine_end_operation();
    saved = read_saved( "legacy-omit.szx" );
    assert( !libspectrum_snap_tape_data( saved ) );
    libspectrum_snap_free( saved );
    assert( !remove( "legacy-omit.szx" ) );
  }

  /* The common cancellation/teardown path retires a staged save. */
  assert( fuse_host_request_snapshot_save( "cancelled.szx", &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION );
  id = request.id;
  fuse_engine_begin_operation();
  snapshot_cancel_pending();
  fuse_engine_end_operation();
  assert( fuse_host_answer_snapshot_save( id, 1 ) == FUSE_HOST_OPERATION_STALE );
  assert( !fopen( "cancelled.szx", "rb" ) );

  /* Corrupt data is a real failure, not a reason to offer omission. */
  memcpy( csw, "Compressed Square Wave\x1a", 23 );
  csw[23] = 2; csw[25] = 0x44; csw[26] = 0xac;
  csw[29] = 2; csw[33] = 1; csw[52] = 100; csw[53] = 150;
  install_bytes( csw, sizeof( csw ), LIBSPECTRUM_ID_TAPE_CSW );
  tape_foreach( corrupt_recording, NULL );
  tape_modified = 1;
  queries = null_ui_query_calls;
  assert( fuse_host_request_snapshot_save( "corrupt.szx", &request ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR );
  assert( !request.id && null_ui_query_calls == queries && tape_modified );
  assert( !fopen( "corrupt.szx", "rb" ) );
}

void
check_snapshot_capture( void )
{
  const libspectrum_byte input[] = { 2,0,0xff,0xff, 2,0,0,0 };
  settings_info *candidate;
  libspectrum_snap *snap;
  fuse_open_request request;
  fuse_media_decision_id id;
  FILE *file;
  int index = 0, flags, pauses = fuse_emulation_paused;
  int traps = settings_current.tape_traps;

  assert( !settings_current.snapshot_include_tape );
  tape_modified = 0;
  file = fopen( "capture-source.tap", "wb" );
  assert( file && fwrite( input, 1, sizeof( input ), file ) == sizeof( input ) &&
          !fclose( file ) );
  assert( fuse_host_insert_tape_file( "capture-source.tap", &id ) == OK && !id );
  assert( !remove( "capture-source.tap" ) );
  tape_foreach( modify_tape, &index );
  tape_modified = 1;
  assert( fuse_host_select_tape_block( 1 ) == OK );
  capture_diagnostics = 1;
  major_warnings = minor_warnings = 0;
  assert( fuse_host_save_snapshot_file( "capture.szx" ) == OK );
  check_saved_tape( "capture.szx", 0 );
  assert( !major_warnings && !minor_warnings && tape_modified );
  assert( fuse_emulation_paused == pauses );

  /* Preference applies through the runtime settings API, with no reset. */
  assert( fuse_host_copy_settings( &candidate ) == OK );
  candidate->snapshot_include_tape = 1;
  assert( fuse_host_apply_settings( candidate, 0 ) == OK );
  fuse_host_free_settings( candidate );
  assert( settings_current.snapshot_include_tape );
  assert( fuse_host_request_snapshot_save( "capture.szx", &request ) == OK );
  assert( !request.id && tape_modified && tape_get_current_block() == 1 );
  check_saved_tape( "capture.szx", 1 );
  assert( !major_warnings && !minor_warnings );
  /* Base capture remains media-free for RZX and internal checkpoints. */
  snap = libspectrum_snap_alloc();
  assert( !snapshot_copy_to( snap ) && !libspectrum_snap_tape_data( snap ) );
  libspectrum_snap_free( snap );
  /* No format-capability policy belongs in Fuse. Both legacy formats save. */
  assert( fuse_host_save_snapshot_file( "capture.z80" ) == OK );
  check_saved_tape( "capture.z80", 0 );
  assert( fuse_host_save_snapshot_file( "capture.sna" ) == OK );
  check_saved_tape( "capture.sna", 0 );
  assert( tape_modified );
  assert( fuse_host_save_snapshot_file( "missing-directory/capture.szx" ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR );
  assert( tape_modified && fuse_emulation_paused == pauses );

  /* Active transport and stopped partial intervals report major loss without
     being stopped or otherwise consumed by capture. */
  major_warnings = minor_warnings = 0;
  assert( fuse_host_toggle_tape_play() == OK && tape_playing );
  assert( fuse_host_save_snapshot_file( "active.szx" ) == OK );
  assert( major_warnings == 1 && tape_playing && tape_modified );
  z80.pc.w = 0x8000; writebyte_internal( 0x8000, 0 );
  assert( fuse_run_tstates( 1 ) == FUSE_RUN_COMPLETED );
  assert( fuse_host_stop_tape() == OK );
  snap = libspectrum_snap_alloc(); flags = 0;
  assert( !tape_snapshot_capture( snap, &flags ) &&
          ( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS ) );
  libspectrum_snap_free( snap );

  /* An unnamed, modified recording can be included without a backing file. */
  tape_modified = 0;
  assert( fuse_host_request_tape_eject( &id ) == OK && !id );
  assert( fuse_host_save_snapshot_file( "empty.szx" ) == OK );
  check_saved_tape( "empty.szx", 0 );
  settings_current.tape_traps = 0;
  assert( fuse_host_start_tape_recording() == OK );
  tstates += 100; tape_record_edge( 1 ); tstates += 100;
  major_warnings = 0;
  assert( fuse_host_save_snapshot_file( "recording.szx" ) == OK );
  assert( tape_recording );
  snap = libspectrum_snap_alloc(); flags = 0;
  assert( !tape_snapshot_capture( snap, &flags ) &&
          ( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS ) );
  libspectrum_snap_free( snap );
  assert( fuse_host_stop_tape_recording() == OK && tape_modified );
  assert( fuse_host_save_snapshot_file( "unnamed.szx" ) == OK && tape_modified );
  snap = read_saved( "unnamed.szx" );
  assert( libspectrum_snap_tape_data( snap ) && libspectrum_snap_tape_length( snap ) );
  libspectrum_snap_free( snap );
  tape_modified = 0;
  assert( fuse_host_request_tape_eject( &id ) == OK && !id );
  assert( fuse_host_open_file( "unnamed.szx", &request ) == OK && !request.id );
  assert( tape_present() && !tape_modified );
  settings_current.tape_traps = traps;

  check_capture_omission();
  settings_current.snapshot_include_tape = 0;
  capture_diagnostics = 0;
  assert( fuse_emulation_paused == pauses );
  tape_modified = 0;
  assert( fuse_host_request_tape_eject( &id ) == OK && !id );
  assert( !remove( "capture.szx" ) && !remove( "capture.z80" ) &&
          !remove( "capture.sna" ) && !remove( "active.szx" ) &&
          !remove( "empty.szx" ) && !remove( "recording.szx" ) &&
          !remove( "unnamed.szx" ) );
}
