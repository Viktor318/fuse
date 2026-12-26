/* host-operations-rzx-media.c: founding media and RZX checkpoint tests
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

extern int null_ui_query_calls;
static const libspectrum_byte media[] = { 2,0,0xff,0xff, 2,0,0x42,0x42 };

static void
discard_tape( void )
{
  fuse_media_decision_id id;
  fuse_host_operation_result result = fuse_host_request_tape_eject( &id );
  if( result == FUSE_HOST_OPERATION_NEEDS_DECISION )
    assert( fuse_host_answer_tape_eject( id, FUSE_MEDIA_DECISION_DISCARD, NULL ) == OK );
  else assert( result == OK && !id );
}

static void
load_recording_tape( void )
{
  fuse_media_decision_id id;
  discard_tape();
  assert( !utils_write_file( "founding.tap", media, sizeof( media ) ) );
  assert( fuse_host_insert_tape_file( "founding.tap", &id ) == OK && !id );
  assert( !remove( "founding.tap" ) );
  assert( fuse_host_select_tape_block( 1 ) == OK );
  tape_modified = 1;
  /* A small, deterministic program which does not touch the tape. */
  writebyte_internal( 0x8000, 0 );
  writebyte_internal( 0x8001, 0x18 );
  writebyte_internal( 0x8002, 0xfd );
  z80.pc.w = 0x8000;
  z80.sp.w = 0x9000;
  z80.iff1 = z80.iff2 = 0;
}

static void
inspect_snapshots( libspectrum_rzx *recording, int founding_media,
                    size_t expected_snapshots, size_t expected_automatic )
{
  libspectrum_rzx_iterator it;
  size_t snapshots = 0, automatic = 0;
  for( it = libspectrum_rzx_iterator_begin( recording ); it;
       it = libspectrum_rzx_iterator_next( it ) ) {
    libspectrum_snap *snap;
    if( libspectrum_rzx_iterator_get_type( it ) != LIBSPECTRUM_RZX_SNAPSHOT_BLOCK )
      continue;
    snap = libspectrum_rzx_iterator_get_snap( it );
    assert( snap );
    if( !snapshots && founding_media ) {
      assert( libspectrum_snap_tape_format( snap ) == LIBSPECTRUM_ID_TAPE_TAP &&
              libspectrum_snap_tape_block( snap ) == 1 &&
              libspectrum_snap_tape_length( snap ) == sizeof( media ) &&
              !memcmp( libspectrum_snap_tape_data( snap ), media, sizeof( media ) ) );
    } else assert( !libspectrum_snap_tape_data( snap ) );
    automatic += !!libspectrum_rzx_iterator_snap_is_automatic( it );
    snapshots++;
  }
  assert( snapshots == expected_snapshots && automatic == expected_automatic );
}

static void
inspect_recording( const char *path, int founding_media,
                    size_t expected_snapshots, size_t expected_automatic )
{
  utils_file file;
  libspectrum_rzx *recording = libspectrum_rzx_alloc();
  assert( !utils_read_file( path, &file ) );
  assert( !libspectrum_rzx_read( recording, file.buffer, file.length ) );
  utils_close_file( &file );
  inspect_snapshots( recording, founding_media, expected_snapshots,
                     expected_automatic );
  libspectrum_rzx_free( recording );
}

static void
check_restored_tape( void )
{
  utils_file file;
  assert( tape_present() && !tape_playing && !tape_modified &&
          tape_get_current_block() == 1 && !phantom_typist_is_active() );
  assert( fuse_host_save_tape_file( "restored.tap" ) == OK );
  assert( !utils_read_file( "restored.tap", &file ) );
  assert( file.length == sizeof( media ) && !memcmp( file.buffer, media, sizeof( media ) ) );
  utils_close_file( &file );
  assert( !remove( "restored.tap" ) );
}

static void
check_checkpoint_playback( void )
{
  fuse_open_request request;
  fuse_media_decision_id id;
  int frame, queries = null_ui_query_calls;

  discard_tape();
  assert( fuse_host_play_rzx( "media.rzx", &request ) == OK && !request.id );
  check_restored_tape();
  /* Later snapshots must retain a deliberately changed mounted medium and
     position, not eject it, remount it, or invoke a legacy tape question. */
  assert( fuse_host_select_tape_block( 0 ) == OK );
  tape_modified = 1;
  for( frame = 0; frame < 260 && rzx_playback; frame++ ) {
    assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
    assert( tape_present() && tape_modified && tape_get_current_block() == 0 );
  }
  assert( !rzx_playback && frame >= 250 && null_ui_query_calls == queries );

  /* The founding restore itself still protects dirty media. */
  assert( fuse_host_play_rzx( "media.rzx", &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( request.question == FUSE_OPEN_REPLACE_SNAPSHOT_TAPE && !rzx_playback );
  id = request.id;
  assert( fuse_host_answer_snapshot_tape( id, FUSE_MEDIA_DECISION_CANCEL,
                                         NULL, &request ) ==
          FUSE_HOST_OPERATION_CANCELLED );
  assert( !rzx_playback && tape_modified && tape_get_current_block() == 0 );
  assert( fuse_host_play_rzx( "media.rzx", &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION && request.id != id );
  assert( fuse_host_answer_snapshot_tape( request.id, FUSE_MEDIA_DECISION_KEEP,
                                         NULL, &request ) == OK );
  assert( rzx_playback && !request.id && tape_modified && tape_get_current_block() == 0 );
  assert( fuse_host_stop_rzx() == OK );
  assert( fuse_host_play_rzx( "media.rzx", &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION );
  assert( fuse_host_answer_snapshot_tape( request.id, FUSE_MEDIA_DECISION_DISCARD,
                                         NULL, &request ) == OK );
  check_restored_tape();
  assert( fuse_host_stop_rzx() == OK && null_ui_query_calls == queries );
}

static void
check_media_rollback( void )
{
  fuse_open_request request;
  fuse_rzx_rollback_list *list;
  load_recording_tape();
  assert( fuse_host_start_rzx_recording( "media-rollback.rzx", 1 ) == OK );
  assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  assert( fuse_host_insert_rzx_snapshot() == OK );
  assert( fuse_host_select_tape_block( 0 ) == OK );
  tape_modified = 1;
  assert( fuse_host_rollback_rzx( &request ) == OK && !request.id );
  assert( tape_modified && tape_get_current_block() == 0 );
  /* Selecting the founding state is different: it actually contains media,
     so its usual keep/replace decision still applies. */
  assert( fuse_host_copy_rzx_rollback_list( &list ) == OK && list->count == 2 );
  assert( fuse_host_select_rzx_rollback_point( list->generation, 0, &request ) ==
          FUSE_HOST_OPERATION_NEEDS_DECISION );
  fuse_rzx_rollback_list_free( list );
  assert( request.question == FUSE_OPEN_REPLACE_SNAPSHOT_TAPE );
  assert( fuse_host_answer_snapshot_tape( request.id, FUSE_MEDIA_DECISION_KEEP,
                                         NULL, &request ) == OK );
  assert( rzx_recording && !request.id && tape_modified && tape_get_current_block() == 0 );
  assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  assert( fuse_host_stop_rzx() == OK );
  inspect_recording( "media-rollback.rzx", 1, 2, 0 );
  assert( !remove( "media-rollback.rzx" ) );
}

static void
check_snapshot_start_and_continue( void )
{
  fuse_open_request request;
  load_recording_tape();
  settings_current.snapshot_include_tape = 1;
  assert( fuse_host_save_snapshot_file( "media-start.szx" ) == OK );
  settings_current.snapshot_include_tape = 0;
  discard_tape();
  assert( fuse_host_record_rzx_from_snapshot( "media-start.szx", "media-continue.rzx",
                                              1, &request ) == OK && !request.id );
  assert( !remove( "media-start.szx" ) );
  check_restored_tape();
  assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  assert( fuse_host_stop_rzx() == OK );
  inspect_recording( "media-continue.rzx", 1, 2, 0 );
  assert( fuse_host_select_tape_block( 0 ) == OK );
  tape_modified = 1;
  assert( fuse_host_continue_rzx_recording( "media-continue.rzx", &request ) == OK );
  assert( !request.id && tape_modified && tape_get_current_block() == 0 );
  assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  assert( fuse_host_stop_rzx() == OK );
  inspect_recording( "media-continue.rzx", 1, 3, 0 );
  assert( !remove( "media-continue.rzx" ) );
}

static void
unsupported_comment( libspectrum_tape_block *block, void *context )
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
check_failed_foundation( void )
{
  libspectrum_byte bytes[] = {
    'Z','X','T','a','p','e','!',0x1a,1,20,
    0x30,3,'a','b','c', 0x31,1,3,'m','s','g'
  };
  fuse_rzx_state state;
  discard_tape();
  fuse_engine_begin_operation();
  assert( !tape_read_buffer( bytes, sizeof( bytes ), LIBSPECTRUM_ID_TAPE_TZX,
                             NULL, 0 ) );
  fuse_engine_end_operation();
  tape_foreach( unsupported_comment, NULL );
  tape_modified = 1;
  assert( fuse_host_start_rzx_recording( "failed-media.rzx", 1 ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR );
  assert( fuse_host_copy_rzx_state( &state ) == OK && state.mode == FUSE_RZX_IDLE );
  assert( tape_modified && !fopen( "failed-media.rzx", "rb" ) );
  /* Explicitly requesting no founding snapshot does not attempt media export. */
  assert( fuse_host_start_rzx_recording( "no-foundation.rzx", 0 ) == OK );
  assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  assert( fuse_host_stop_rzx() == OK );
  inspect_recording( "no-foundation.rzx", 0, 1, 0 );
  assert( !remove( "no-foundation.rzx" ) );
  load_recording_tape();
  assert( fuse_host_start_rzx_recording( "retry-media.rzx", 1 ) == OK );
  /* A later unsupported medium must not break checkpoint creation, even
     with ordinary snapshot tape inclusion enabled. */
  discard_tape();
  fuse_engine_begin_operation();
  assert( !tape_read_buffer( bytes, sizeof( bytes ), LIBSPECTRUM_ID_TAPE_TZX,
                             NULL, 0 ) );
  fuse_engine_end_operation();
  tape_foreach( unsupported_comment, NULL );
  tape_modified = 1;
  settings_current.snapshot_include_tape = 1;
  assert( fuse_host_insert_rzx_snapshot() == OK && tape_modified );
  settings_current.snapshot_include_tape = 0;
  assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  assert( fuse_host_stop_rzx() == OK );
  inspect_recording( "retry-media.rzx", 1, 3, 0 );
  assert( !remove( "retry-media.rzx" ) );
}

/* Optional external fixture shared with the snapshot restoration tests. */
static void
check_rzx_media_fixture( const char *path )
{
  fuse_open_request request;
  libspectrum_snap *expected = libspectrum_snap_alloc();
  libspectrum_rzx *recording;
  libspectrum_rzx_iterator it;
  utils_file file;
  fuse_tape_info *info;
  int frame, flags = 0;
  size_t snapshots = 0;

  discard_tape();
  assert( fuse_host_open_file( path, &request ) == OK && !request.id );
  assert( !tape_snapshot_capture( expected, &flags ) &&
          libspectrum_snap_tape_data( expected ) );
  assert( fuse_host_start_rzx_recording( "fixture-media.rzx", 1 ) == OK );
  for( frame = 0; frame < 5; frame++ )
    assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  assert( fuse_host_stop_rzx() == OK );
  recording = libspectrum_rzx_alloc();
  assert( !utils_read_file( "fixture-media.rzx", &file ) );
  assert( !libspectrum_rzx_read( recording, file.buffer, file.length ) );
  utils_close_file( &file );
  for( it = libspectrum_rzx_iterator_begin( recording ); it;
       it = libspectrum_rzx_iterator_next( it ) ) {
    libspectrum_snap *snap;
    if( libspectrum_rzx_iterator_get_type( it ) != LIBSPECTRUM_RZX_SNAPSHOT_BLOCK )
      continue;
    snap = libspectrum_rzx_iterator_get_snap( it );
    if( !snapshots ) {
      assert( libspectrum_snap_tape_format( snap ) ==
                libspectrum_snap_tape_format( expected ) &&
              libspectrum_snap_tape_block( snap ) ==
                libspectrum_snap_tape_block( expected ) &&
              libspectrum_snap_tape_length( snap ) ==
                libspectrum_snap_tape_length( expected ) );
      assert( !memcmp( libspectrum_snap_tape_data( snap ),
                       libspectrum_snap_tape_data( expected ),
                       libspectrum_snap_tape_length( expected ) ) );
    } else assert( !libspectrum_snap_tape_data( snap ) );
    snapshots++;
  }
  assert( snapshots == 2 );
  libspectrum_rzx_free( recording );
  discard_tape();
  assert( fuse_host_play_rzx( "fixture-media.rzx", &request ) == OK && !request.id );
  assert( fuse_host_copy_tape_info( &info ) == OK );
  assert( !info->modified && !info->playing && info->block_count &&
          info->current_block == libspectrum_snap_tape_block( expected ) );
  printf( "RZX tape fixture: block=%d blocks=%lu; founding image matches\n",
          info->current_block, (unsigned long)info->block_count );
  fuse_tape_info_free( info );
  for( frame = 0; frame < 16 && rzx_playback; frame++ )
    assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
  assert( !rzx_playback );
  libspectrum_snap_free( expected );
  assert( !remove( "fixture-media.rzx" ) );
}

void
check_rzx_media( void )
{
  int preference, frame;
  int old_autosaves = settings_current.rzx_autosaves;
  int old_competition = settings_current.competition_mode;
  int old_preference = settings_current.snapshot_include_tape;
  settings_current.competition_mode = 0;
  settings_current.rzx_autosaves = 1;
  for( preference = 0; preference < 2; preference++ ) {
    settings_current.snapshot_include_tape = preference;
    load_recording_tape();
    assert( fuse_host_start_rzx_recording( "media.rzx", 1 ) == OK );
    assert( tape_modified && tape_get_current_block() == 1 );
    settings_current.snapshot_include_tape = !preference;
    assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
    assert( fuse_host_insert_rzx_snapshot() == OK );
    for( frame = 1; frame < 250; frame++ )
      assert( fuse_run_frame() == FUSE_RUN_COMPLETED );
    inspect_snapshots( rzx, 1, 3, 1 );
    assert( fuse_host_stop_rzx() == OK );
    /* Automatic status is an in-memory pruning property, not persisted. */
    inspect_recording( "media.rzx", 1, 4, 0 );
    check_checkpoint_playback();
    assert( fuse_host_finalise_rzx( "media.rzx" ) == OK );
    inspect_recording( "media.rzx", 1, 1, 0 );
    discard_tape();
    {
      fuse_open_request request;
      assert( fuse_host_play_rzx( "media.rzx", &request ) == OK && !request.id );
      check_restored_tape();
      assert( fuse_host_stop_rzx() == OK );
    }
    assert( !remove( "media.rzx" ) );
  }
  settings_current.rzx_autosaves = 0;
  check_media_rollback();
  check_snapshot_start_and_continue();
  check_failed_foundation();
  if( getenv( "FUSE_TEST_EMBEDDED_TAPE_SNAPSHOT" ) )
    check_rzx_media_fixture( getenv( "FUSE_TEST_EMBEDDED_TAPE_SNAPSHOT" ) );
  discard_tape();
  settings_current.rzx_autosaves = old_autosaves;
  settings_current.competition_mode = old_competition;
  settings_current.snapshot_include_tape = old_preference;
}
