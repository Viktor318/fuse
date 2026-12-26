/* host-operations-open.c: host operation integration tests: open
   Copyright (c) 2026 Fredrick Meunier

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License along
   with this program; if not, write to the Free Software Foundation, Inc.,
   51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/

#include "host-operations.h"

/* Exercise the same staged restoration in codec and legacy-source builds. */
static void
write_tape_snapshot( const char *path, int block, int corrupt )
{
  static const libspectrum_byte bytes[] = { 2, 0, 0xff, 0xff, 2, 0, 0, 0 };
  libspectrum_snap *snap = libspectrum_snap_alloc();
  libspectrum_byte *image = libspectrum_new( libspectrum_byte, sizeof( bytes ) );
  libspectrum_byte *output = NULL;
  size_t length = 0;
  int flags;

  memcpy( image, bytes, sizeof( bytes ) );
  if( corrupt ) image[0] = 0xff;
  assert( !snapshot_copy_to( snap ) );
  libspectrum_snap_set_pc( snap, 0x8123 );
  libspectrum_snap_set_tape_data( snap, image );
  libspectrum_snap_set_tape_length( snap, sizeof( bytes ) );
  libspectrum_snap_set_tape_format( snap, LIBSPECTRUM_ID_TAPE_TAP );
  libspectrum_snap_set_tape_block( snap, block );
  assert( !libspectrum_snap_write( &output, &length, &flags, snap,
    LIBSPECTRUM_ID_SNAPSHOT_SZX, NULL,
    LIBSPECTRUM_FLAG_SNAPSHOT_NO_COMPRESSION ) );
  assert( !utils_write_file( path, output, length ) );
  libspectrum_free( output );
  libspectrum_snap_free( snap );
}

void
check_snapshot_tape( void )
{
  libspectrum_byte original[] = { 2, 0, 0xff, 0xff };
  fuse_open_request request, next;
  fuse_media_decision_id id;
  int choice;

  write_tape_snapshot( "embedded.szx", 1, 0 );
  write_tape_snapshot( "bad-block.szx", 2, 0 );
  write_tape_snapshot( "bad-image.szx", 1, 1 );
  assert( !snapshot_write( "no-tape.szx" ) );

  /* Empty and clean decks replace without a question or autoload. */
  assert( fuse_host_request_tape_eject( &id ) == OK && !id );
  z80.pc.w = 0x9234;
  assert( fuse_host_open_file( "embedded.szx", &request ) == OK );
  assert( !request.id && z80.pc.w == 0x8123 && tape_get_current_block() == 1 );
  assert( !tape_modified && !tape_playing && !phantom_typist_is_active() );
  assert( !tape_select_block( 0 ) );
  assert( fuse_host_open_file( "embedded.szx", &request ) == OK );
  assert( tape_get_current_block() == 1 );

  /* Invalid image/position must not touch the machine or mounted tape. */
  tape_modified = 1;
  z80.pc.w = 0x9234;
  assert( fuse_host_open_file( "bad-block.szx", &request ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR );
  assert( !request.id && z80.pc.w == 0x9234 && tape_modified &&
          tape_get_current_block() == 1 );
  assert( fuse_host_open_file( "bad-image.szx", &request ) ==
          FUSE_HOST_OPERATION_MEDIA_ERROR );
  assert( !request.id && z80.pc.w == 0x9234 && tape_modified );
  assert( fuse_host_open_file( "no-tape.szx", &request ) == OK );
  assert( !request.id && tape_modified && tape_get_current_block() == 1 );

  for( choice = 0; choice < 5; choice++ ) {
    tape_modified = 0;
    assert( !tape_read_buffer( original, sizeof( original ),
                              LIBSPECTRUM_ID_TAPE_TAP, NULL, 0 ) );
    tape_modified = 1;
    z80.pc.w = 0x9234;
    assert( fuse_host_open_file( "embedded.szx", &request ) ==
            FUSE_HOST_OPERATION_NEEDS_DECISION );
    assert( request.question == FUSE_OPEN_REPLACE_SNAPSHOT_TAPE );
    assert( z80.pc.w == 0x9234 && tape_get_current_block() == 0 && tape_modified );
    id = request.id;
    if( choice == 4 ) assert( !remove( "embedded.szx" ) );
    assert( fuse_host_answer_snapshot_joystick( id, NULL, &next ) ==
            FUSE_HOST_OPERATION_STALE );
    assert( fuse_host_answer_snapshot_tape( id, FUSE_MEDIA_DECISION_SAVE,
                                           NULL, &next ) ==
            FUSE_HOST_OPERATION_INVALID_ARGUMENT );
    if( choice == 0 ) {
      assert( fuse_host_answer_snapshot_tape( id, FUSE_MEDIA_DECISION_CANCEL,
                                             NULL, &next ) ==
              FUSE_HOST_OPERATION_CANCELLED );
      assert( z80.pc.w == 0x9234 && tape_modified && tape_get_current_block() == 0 );
    } else if( choice == 1 ) {
      assert( fuse_host_answer_snapshot_tape( id, FUSE_MEDIA_DECISION_KEEP,
                                             NULL, &next ) == OK );
      assert( z80.pc.w == 0x8123 && tape_modified && tape_get_current_block() == 0 );
    } else if( choice == 2 ) {
      assert( fuse_host_answer_snapshot_tape( id, FUSE_MEDIA_DECISION_SAVE,
        "missing-directory/old.tap", &next ) == FUSE_HOST_OPERATION_MEDIA_ERROR );
      assert( z80.pc.w == 0x9234 && tape_modified && tape_get_current_block() == 0 );
    } else {
      assert( fuse_host_answer_snapshot_tape( id,
        choice == 3 ? FUSE_MEDIA_DECISION_DISCARD : FUSE_MEDIA_DECISION_SAVE,
        choice == 3 ? NULL : "old-tape.tap", &next ) == OK );
      assert( z80.pc.w == 0x8123 && !tape_modified && tape_get_current_block() == 1 );
      if( choice == 4 ) assert( !remove( "old-tape.tap" ) );
    }
    assert( !next.id );
    assert( fuse_host_answer_snapshot_tape( id, FUSE_MEDIA_DECISION_DISCARD,
                                           NULL, &next ) ==
            FUSE_HOST_OPERATION_STALE );
  }

  write_tape_snapshot( "embedded.szx", 1, 0 );

  /* Declining the tape after choosing a joystick slot applies neither. */
  {
    int old_1 = settings_current.joystick_1_output;
    int old_2 = settings_current.joystick_2_output;
    int old_keyboard = settings_current.joystick_keyboard_output;
    const fuse_host_joystick keyboard = FUSE_HOST_JOYSTICK_KEYBOARD;
    settings_current.joystick_1_output = JOYSTICK_TYPE_KEMPSTON;
    settings_current.joystick_2_output = JOYSTICK_TYPE_NONE;
    settings_current.joystick_keyboard_output = JOYSTICK_TYPE_NONE;
    write_tape_snapshot( "tape-joystick.szx", 1, 0 );
    settings_current.joystick_1_output = JOYSTICK_TYPE_NONE;
    tape_modified = 1;
    z80.pc.w = 0x9234;
    assert( fuse_host_open_file( "tape-joystick.szx", &request ) ==
            FUSE_HOST_OPERATION_NEEDS_DECISION );
    assert( request.question == FUSE_OPEN_MAP_JOYSTICK );
    id = request.id;
    assert( fuse_host_answer_snapshot_joystick( id, &keyboard, &next ) ==
            FUSE_HOST_OPERATION_NEEDS_DECISION );
    assert( next.id != id && next.question == FUSE_OPEN_REPLACE_SNAPSHOT_TAPE );
    assert( settings_current.joystick_keyboard_output == JOYSTICK_TYPE_NONE );
    assert( fuse_host_answer_snapshot_tape( next.id, FUSE_MEDIA_DECISION_CANCEL,
                                           NULL, &request ) ==
            FUSE_HOST_OPERATION_CANCELLED );
    assert( z80.pc.w == 0x9234 && tape_modified );
    assert( settings_current.joystick_keyboard_output == JOYSTICK_TYPE_NONE );
    settings_current.joystick_1_output = old_1;
    settings_current.joystick_2_output = old_2;
    settings_current.joystick_keyboard_output = old_keyboard;
    assert( !remove( "tape-joystick.szx" ) );
  }

  /* Cancelling a load must not stop an active recording. */
  {
    int traps = settings_current.tape_traps;
    settings_current.tape_traps = 0;
    assert( fuse_host_start_tape_recording() == OK );
    assert( fuse_host_open_file( "embedded.szx", &request ) ==
            FUSE_HOST_OPERATION_NEEDS_DECISION );
    assert( request.question == FUSE_OPEN_REPLACE_SNAPSHOT_TAPE && tape_recording );
    assert( fuse_host_answer_snapshot_tape( request.id, FUSE_MEDIA_DECISION_CANCEL,
                                           NULL, &next ) ==
            FUSE_HOST_OPERATION_CANCELLED );
    assert( tape_recording );
    assert( fuse_host_stop_tape_recording() == OK );
    settings_current.tape_traps = traps;
  }

  /* The legacy query keeps a dirty tape; clean restoration installs it. */
  assert( !tape_select_block( 0 ) );
  tape_modified = 1;
  fuse_engine_begin_operation();
  assert( !snapshot_read( "embedded.szx" ) && tape_get_current_block() == 0 &&
          tape_modified );
  fuse_engine_end_operation();
  tape_modified = 0;
  fuse_engine_begin_operation();
  assert( !snapshot_read( "embedded.szx" ) && tape_get_current_block() == 1 );
  fuse_engine_end_operation();
  {
    int traps = settings_current.tape_traps;
    settings_current.tape_traps = 0;
    assert( fuse_host_start_tape_recording() == OK );
    tstates += 100;
    tape_record_edge( 1 );
    tstates += 100;
    assert( fuse_host_stop_tape_recording() == OK );
    settings_current.tape_traps = traps;
  }
  assert( tape_modified ); /* Recorder references the newly installed tape. */
  tape_modified = 0;

  /* Optional external interoperability fixture; do not redistribute games. */
  {
    const char *path = getenv( "FUSE_TEST_EMBEDDED_TAPE_SNAPSHOT" );
    if( path ) {
      utils_file source, exported;
      libspectrum_snap *snap = libspectrum_snap_alloc();
      libspectrum_tape *expected = libspectrum_tape_alloc();
      libspectrum_byte *bytes = NULL;
      size_t length = 0;
      fuse_tape_info *info;
      assert( !utils_read_file( path, &source ) );
      assert( !libspectrum_snap_read( snap, source.buffer, source.length,
                                      LIBSPECTRUM_ID_UNKNOWN, path ) );
      assert( libspectrum_snap_tape_data( snap ) );
      assert( !libspectrum_snap_multiface_paged( snap ) );
      assert( !libspectrum_tape_read( expected, libspectrum_snap_tape_data( snap ),
        libspectrum_snap_tape_length( snap ),
        libspectrum_snap_tape_format( snap ), NULL ) );
      assert( !libspectrum_tape_write( &bytes, &length, expected,
                                       LIBSPECTRUM_ID_TAPE_TZX ) );
      assert( fuse_host_open_file( path, &request ) == OK && !request.id );
      assert( z80.pc.w == libspectrum_snap_pc( snap ) &&
              machine_current->machine == libspectrum_snap_machine( snap ) );
      assert( fuse_host_copy_tape_info( &info ) == OK );
      assert( info->block_count && !info->playing && !info->modified &&
              info->current_block == libspectrum_snap_tape_block( snap ) );
      assert( !phantom_typist_is_active() );
      assert( fuse_host_save_tape_file( "fixture-tape.tzx" ) == OK );
      assert( !utils_read_file( "fixture-tape.tzx", &exported ) );
      assert( exported.length == length &&
              !memcmp( exported.buffer, bytes, length ) );
      printf( "Embedded tape fixture: PC=%04x block=%d blocks=%lu; tape export matches\n",
              z80.pc.w, info->current_block, (unsigned long)info->block_count );
      fuse_tape_info_free( info );
      utils_close_file( &exported );
      utils_close_file( &source );
      libspectrum_free( bytes );
      libspectrum_tape_free( expected );
      libspectrum_snap_free( snap );
      assert( !remove( "fixture-tape.tzx" ) );
    }
  }
  assert( !remove( "embedded.szx" ) && !remove( "bad-block.szx" ) &&
          !remove( "bad-image.szx" ) && !remove( "no-tape.szx" ) );
}

void
check_file_open( const char *mode )
{
  const unsigned char bytes[] = { 2, 0, 0xff, 0xff };
  FILE *file;
  int i, requests, error;
  int autoload = settings_current.auto_load && !provider.custom;
  int (*reset)( int, libspectrum_snap * ) = machine_current->reset;
  libspectrum_dword clock;

  assert( settings_current.auto_load == ( strcmp( mode, "open-noauto" ) != 0 ) );
  fuse_open_request request = { .id = 1, .question = FUSE_OPEN_SAVE_TAPE };
  assert( fuse_host_open_file( NULL,
                               &request ) ==
          FUSE_HOST_OPERATION_INVALID_ARGUMENT );
  assert( !request.id && request.question == FUSE_OPEN_NO_QUESTION );
  assert( fuse_host_open_file( "",
                               &request ) ==
          FUSE_HOST_OPERATION_INVALID_ARGUMENT );
  file = fopen( "open.tap", "wb" ); assert( file );
  assert( fwrite( bytes, 1, sizeof(bytes), file ) == sizeof(bytes) && !fclose(file) );
  if( !strcmp( mode, "open-reset-failure" ) ) {
    machine_current->reset = fail_autoload_reset;
    assert( fuse_host_open_file( "open.tap",
                                 &request ) ==
            FUSE_HOST_OPERATION_MEDIA_ERROR );
    machine_current->reset = reset;
    assert( tape_present() && !phantom_typist_is_active() );
    /* No execution/retry after destructive failure; caller will shut down. */
  } else if( !strcmp( mode, "open-snapshot" ) || !strcmp( mode, "open-fallback" ) ) {
    if( !strcmp( mode, "open-fallback" ) ) {
      assert( fuse_host_select_machine( "128" ) == OK );
      /* Custom official ROMs must still bypass the failing provider. */
      memory_map_rom[MEMORY_PAGES_IN_16K].save_to_snapshot = 1;
    }
    settings_current.late_timings = 1; z80.pc.w = 0x8123;
    assert( !snapshot_write( "open.szx" ) );
    if( !strcmp( mode, "open-fallback" ) ) {
      assert( fuse_host_select_machine( "48" ) == OK );
      provider.fail_name = "128-0.rom";
    }
    settings_current.late_timings = 0; z80.pc.w = 0x9234;
    assert( fuse_host_spectrum_key_event( FUSE_HOST_KEY_A, 1 ) == OK );
    assert( fuse_host_open_file( "open.szx", &request ) == OK );
    assert( !request.id && request.question == FUSE_OPEN_NO_QUESTION );
    assert( z80.pc.w == 0x8123 && settings_current.late_timings == 1 );
    if( !strcmp( mode, "open-fallback" ) ) {
      libspectrum_snap *snap = libspectrum_snap_alloc();
      libspectrum_byte *buffer = NULL;
      size_t length = 0;
      int flags = 0;

      /* Embedded ROMs bypass the failing provider and retain the model. */
      assert( machine_current->machine == LIBSPECTRUM_MACHINE_128 &&
              provider.rejected == 0 );
      assert( !snapshot_copy_to( snap ) );
      /* Retain coverage of older snapshots without embedded ROMs. */
      libspectrum_snap_set_custom_rom( snap, 0 );
      assert( !libspectrum_snap_write( &buffer, &length, &flags, snap,
                                      LIBSPECTRUM_ID_SNAPSHOT_SZX, NULL, 0 ) );
      assert( !utils_write_file( "open.szx", buffer, length ) );
      libspectrum_free( buffer );
      libspectrum_snap_free( snap );
      assert( fuse_host_select_machine( "48" ) == OK );
      assert( fuse_host_open_file( "open.szx", &request ) == OK );
      assert( machine_current->machine == LIBSPECTRUM_MACHINE_48 &&
              provider.rejected == 1 );
      assert( fuse_host_keyboard_event( INPUT_KEY_space, 0 ) == OK );
    }
    for( i = 0; i < KEYBOARD_HALFROWS; i++ ) assert( keyboard_return_values[i] == 0xff );
    assert( !remove( "open.szx" ) );
  } else if( !strcmp( mode, "open-rzx-stop" ) ) {
    assert( !rzx_start_recording( "open-recording.rzx", 0 ) && rzx_recording );
    assert( fuse_host_open_file( "missing-open.tap",
                                 &request ) ==
            FUSE_HOST_OPERATION_MEDIA_ERROR );
    assert( !rzx_recording ); /* Stop occurs before even failed identification. */
    assert( !remove( "open-recording.rzx" ) );
    assert( fuse_host_open_file( "open.tap", &request ) == OK ); /* Ordinary read error permits retry. */
  } else {
    assert( !fuse_emulation_pause() );
    for( i = 0; i < 2; i++ ) {
      if( i ) { assert( fuse_host_reset( FUSE_HOST_RESET_SOFT ) == OK ); tape_modified = 1; }
      z80.pc.w = 0x8123; clock = tstates; requests = provider.acquired;
      if( !i ) {
        fuse_engine_begin_operation();
        error = utils_open_file( "open.tap", tape_can_autoload(), NULL );
        display_refresh_all();
        fuse_engine_end_operation();
        assert( !error );
      } else {
        static const unsigned char pok[] = "NTest\nM 8 32768 99 0\nY\n";
        libspectrum_tape_block *old = libspectrum_tape_current_block( tape );
        assert( fuse_host_open_file( "open.tap", &request ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
        assert( request.id && request.question == FUSE_OPEN_SAVE_TAPE );
        assert( fuse_run_frame() == FUSE_RUN_NEEDS_DECISION );
        assert( fuse_host_answer_tape_eject( request.id,
                                             FUSE_MEDIA_DECISION_CANCEL,
                                             NULL ) ==
                FUSE_HOST_OPERATION_CANCELLED );
        assert( tape_modified && libspectrum_tape_current_block( tape ) == old );
        assert( fuse_host_open_file( "open.tap", &request ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
        assert( fuse_host_answer_tape_eject( request.id, FUSE_MEDIA_DECISION_SAVE,
                                             "missing-directory/out.pzx" ) == FUSE_HOST_OPERATION_MEDIA_ERROR );
        assert( tape_modified && libspectrum_tape_current_block( tape ) == old );
        assert( !rzx_start_recording( "open-recording.rzx", 0 ) && rzx_recording );
        assert( fuse_host_open_file( "open.tap", &request ) == FUSE_HOST_OPERATION_NEEDS_DECISION );
        assert( !rzx_recording && provider.acquired == requests );
        assert( !remove( "open-recording.rzx" ) && !remove( "open.tap" ) );
        assert( !utils_write_file( "open.pok", pok, sizeof( pok ) ) );
        assert( fuse_host_answer_tape_eject( request.id,
                                             FUSE_MEDIA_DECISION_DISCARD,
                                             NULL ) == OK );
        assert( !pokemem_autoload_pokfile() );
        assert( !remove( "open.pok" ) );
        assert( !utils_write_file( "open.tap", bytes, sizeof( bytes ) ) );
      }
      assert( provider.acquired == requests + autoload );
      assert( phantom_typist_is_active() == autoload );
      assert( z80.pc.w == ( autoload ? 0 : 0x8123 ) && tstates == clock );
      assert( tape_present() && !tape_modified && !tape_is_playing() && fuse_emulation_paused == 1 );
    }
    assert( !fuse_emulation_unpause() );
  }
  assert( !remove( "open.tap" ) );
}
