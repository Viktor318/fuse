/* snapshot.c: snapshot handling routines
   Copyright (c) 1999-2012 Philip Kendall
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

   Author contact information:

   E-mail: philip-fuse@shadowmagic.org.uk

*/

#include "config.h"

#include "libspectrum.h"

#include "display.h"
#include "fuse.h"
#include "fuse-engine.h"
#include "keyboard.h"
#include "machine.h"
#include "memory_pages.h"
#include "machines/specplus3.h"
#include "module.h"
#include "peripherals/joystick.h"
#include "peripherals/disk/snapshot-media.h"
#include "peripherals/disk/fdd.h"
#include "pokefinder/pokemem.h"
#include "rzx.h"
#include "settings.h"
#include "snapshot.h"
#include "sound.h"
#include "tape.h"
#include "ui/ui.h"
#include "utils.h"

static struct snapshot_save {
  libspectrum_snap *snap;
  char *filename;
  libspectrum_id_t format;
  int flags;
  fuse_media_decision_id id;
} pending_snapshot_save;

static void
snapshot_cancel_save( void )
{
  if( pending_snapshot_save.snap )
    libspectrum_snap_free( pending_snapshot_save.snap );
  libspectrum_free( pending_snapshot_save.filename );
  pending_snapshot_save = (struct snapshot_save){ 0 };
  fuse_engine_retire_decision( FUSE_DECISION_SNAPSHOT_SAVE );
}

int snapshot_read( const char *filename )
{
  utils_file file;
  libspectrum_snap *snap = libspectrum_snap_alloc();
  int error;

  error = utils_read_file( filename, &file );
  if( error ) { libspectrum_snap_free( snap ); return error; }

  error = libspectrum_snap_read( snap, file.buffer, file.length,
				 LIBSPECTRUM_ID_UNKNOWN, filename );
  if( error ) {
    utils_close_file( &file ); libspectrum_snap_free( snap );
    return error;
  }

  utils_close_file( &file );

  error = snapshot_copy_from( snap );
  if( error ) { libspectrum_snap_free( snap ); return error; }

  error = libspectrum_snap_free( snap ); if( error ) return error;

  return 0;
}

int
snapshot_read_buffer( const unsigned char *buffer, size_t length,
		      libspectrum_id_t type )
{
  libspectrum_snap *snap = libspectrum_snap_alloc();
  int error;

  error = libspectrum_snap_read( snap, buffer, length, type, NULL );
  if( error ) { libspectrum_snap_free( snap ); return error; }
    
  error = snapshot_copy_from( snap );
  if( error ) { libspectrum_snap_free( snap ); return error; }

  error = libspectrum_snap_free( snap ); if( error ) return error;

  return 0;
}

static int
snapshot_restore( libspectrum_snap *snap, const joystick_type_t *outputs )
{
  int error;
  libspectrum_machine machine;

  /* Restored source state/time is not a continuation of consumed audio. */
  sound_suspend_subframe();
  specplus3_bus_invalidate();
  periph_disable_optional();
  joystick_snapshot_set_outputs( outputs );
  module_snapshot_enabled( snap );
  joystick_snapshot_set_outputs( NULL );

  machine = libspectrum_snap_machine( snap );

  settings_current.late_timings = libspectrum_snap_late_timings( snap );

  /* Drop stale banks; register this snapshot's ROMs between machine setup
     and peripheral reset, before ROM files are consulted. */
  machine_clear_snapshot_rom_banks();

  if( machine != machine_current->machine ) {
    error = machine_select_from_snapshot( machine, snap );
    if( error ) {
      ui_error( UI_ERROR_ERROR,
		"Loading a %s snapshot, but that's not available",
		libspectrum_machine_name( machine ) );
      return error;
    }
  } else {
    error = machine_reset_from_snapshot( 0, snap );
    if( error ) return error;
  }


  keyboard_release_all();

  specplus3_bus_invalidate();
  module_snapshot_from( snap );

  /* Need to reset memory_map_[read|write] after all modules have had a turn
     initialising from the snapshot */
  machine_current->memory_map();
  specplus3_bus_rebase();

  return 0;
}

/* All questions and image validation precede this destructive restore. */
static int
snapshot_commit_restore( libspectrum_snap *snap, const joystick_type_t *outputs,
                         libspectrum_tape **prepared, disk_snapshot *disks )
{
  int error;

  if( tape_recording ) {
    error = tape_record_stop(); if( error ) return error;
  }
  disk_snapshot_preserve( disks );
  error = snapshot_restore( snap, outputs );
  if( !error ) error = disk_snapshot_commit( disks );
  if( !error && *prepared ) {
    error = tape_snapshot_install( *prepared );
    if( !error ) *prepared = NULL;
  }
  return error;
}

int
snapshot_copy_from( libspectrum_snap *snap )
{
  libspectrum_tape *prepared = NULL;
  disk_snapshot *disks = NULL;
  char *filename;
  int error = tape_snapshot_prepare( snap, &prepared );

  if( !error ) error = disk_snapshot_prepare( snap, &disks );
  if( error ) {
    if( prepared ) libspectrum_tape_free( prepared );
    return error;
  }
  if( prepared && ( tape_modified || tape_recording ) ) {
    if( ui_query( "The snapshot contains a tape.\nKeep the current modified tape?" ) ) {
      libspectrum_tape_free( prepared );
      prepared = NULL;
    } else {
      switch( ui_confirm_save( "Tape has been modified.\nDo you want to save it?" ) ) {
      case UI_CONFIRM_SAVE_SAVE:
        filename = ui_get_save_filename( "Fuse - Write Tape" );
        error = filename ? tape_write( filename ) : 1;
        libspectrum_free( filename );
        break;
      case UI_CONFIRM_SAVE_DONTSAVE:
        break;
      default:
        error = 1;
        break;
      }
    }
  }
  if( !error ) error = disk_snapshot_confirm( disks );
  if( !error ) error = snapshot_commit_restore( snap, NULL, &prepared, disks );
  disk_snapshot_free( disks );
  if( prepared ) libspectrum_tape_free( prepared );
  return error;
}

/* Keep decisions outside the restore pass: no machine or input state is
   changed while the host is answering. Walk in snapshot order, using the
   proposed outputs to decide which subsequent questions are still needed. */
static struct {
  libspectrum_snap *snap;
  libspectrum_tape *tape;
  disk_snapshot *disks;
  size_t disk_index;
  int disk_save_target;
  int tape_decided;
  fuse_open_question question;
  char *filename;
  size_t index;
  enum { SNAPSHOT_FILE, SNAPSHOT_RZX_EMBEDDED, SNAPSHOT_RZX_EXTERNAL,
         SNAPSHOT_RZX_RECORDING, SNAPSHOT_RZX_ROLLBACK } source;
  int borrowed;
  fuse_media_decision_id id;
  joystick_type_t outputs[3];
} pending_snapshot;

void
snapshot_cancel_pending( void )
{
  snapshot_cancel_save();
  if( pending_snapshot.snap && !pending_snapshot.borrowed )
    libspectrum_snap_free( pending_snapshot.snap );
  libspectrum_free( pending_snapshot.filename );
  if( pending_snapshot.tape ) libspectrum_tape_free( pending_snapshot.tape );
  pending_snapshot.tape = NULL;
  disk_snapshot_free( pending_snapshot.disks );
  pending_snapshot.disks = NULL;
  pending_snapshot.disk_index = 0;
  pending_snapshot.disk_save_target = 0;
  pending_snapshot.tape_decided = 0;
  pending_snapshot.question = FUSE_OPEN_NO_QUESTION;
  pending_snapshot.snap = NULL;
  pending_snapshot.filename = NULL;
  pending_snapshot.id = 0;
  pending_snapshot.source = SNAPSHOT_FILE;
  pending_snapshot.borrowed = 0;
  fuse_engine_retire_decision( FUSE_DECISION_SNAPSHOT );
}

static void
snapshot_next_joystick( fuse_open_request *request )
{
  size_t count = libspectrum_snap_joystick_active_count( pending_snapshot.snap );
  while( !rzx_playback && pending_snapshot.index < count ) {
    joystick_type_t type = joystick_snapshot_type( libspectrum_snap_joystick_list(
      pending_snapshot.snap, pending_snapshot.index ) );
    if( type != JOYSTICK_TYPE_NONE && type != pending_snapshot.outputs[0] &&
        type != pending_snapshot.outputs[1] &&
        type != pending_snapshot.outputs[2] ) {
      request->id = pending_snapshot.id =
        fuse_engine_request_decision( FUSE_DECISION_SNAPSHOT );
      request->question = pending_snapshot.question = FUSE_OPEN_MAP_JOYSTICK;
      request->detail.joystick.type = libspectrum_snap_joystick_list(
        pending_snapshot.snap, pending_snapshot.index );
      request->detail.joystick.inputs = libspectrum_snap_joystick_inputs(
        pending_snapshot.snap, pending_snapshot.index );
      return;
    }
    pending_snapshot.index++;
  }
}

static int
snapshot_continue_restore( fuse_open_request *request )
{
  const disk_drive_info_t *drive;
  snapshot_next_joystick( request );
  if( request->id ) return 0;
  if( pending_snapshot.tape && !pending_snapshot.tape_decided &&
      ( tape_modified || tape_recording ) ) {
    request->id = pending_snapshot.id =
      fuse_engine_request_decision( FUSE_DECISION_SNAPSHOT );
    if( !request->id ) return 1;
    request->question = pending_snapshot.question = FUSE_OPEN_REPLACE_SNAPSHOT_TAPE;
    return 0;
  }
  drive = disk_snapshot_next( pending_snapshot.disks, &pending_snapshot.disk_index );
  if( drive ) {
    request->id = pending_snapshot.id =
      fuse_engine_request_decision( FUSE_DECISION_SNAPSHOT );
    if( !request->id ) return 1;
    request->question = pending_snapshot.question = FUSE_OPEN_REPLACE_SNAPSHOT_DISK;
    request->detail.floppy.controller = drive->controller_index;
    request->detail.floppy.slot = drive->drive_index;
    request->detail.floppy.has_save_target = pending_snapshot.disk_save_target =
      !!drive->fdd->disk.filename;
    return 0;
  }
  return snapshot_commit_restore( pending_snapshot.snap,
                                   pending_snapshot.outputs,
                                   &pending_snapshot.tape, pending_snapshot.disks );
}

static int
snapshot_stage_restore( fuse_open_request *request )
{
  int error = tape_snapshot_prepare( pending_snapshot.snap,
                                      &pending_snapshot.tape );
  if( !error ) error = disk_snapshot_prepare( pending_snapshot.snap,
                                               &pending_snapshot.disks );
  if( error ) return error;
  pending_snapshot.disk_index = 0;
  pending_snapshot.index = 0;
  pending_snapshot.outputs[0] = settings_current.joystick_1_output;
  pending_snapshot.outputs[1] = settings_current.joystick_2_output;
  pending_snapshot.outputs[2] = settings_current.joystick_keyboard_output;
  return snapshot_continue_restore( request );
}

int
snapshot_request_rzx_restore( libspectrum_snap *snap,
                              fuse_open_request *request )
{
  int error;
  pending_snapshot.snap = snap;
  pending_snapshot.source = SNAPSHOT_RZX_EMBEDDED;
  pending_snapshot.borrowed = 1;
  error = snapshot_stage_restore( request );
  if( !request->id ) snapshot_cancel_pending();
  return error;
}

static int
snapshot_read_pending_path( const char *filename )
{
  utils_file file;
  int error = utils_read_file( filename, &file );
  if( !error ) {
    pending_snapshot.snap = libspectrum_snap_alloc();
    error = libspectrum_snap_read( pending_snapshot.snap, file.buffer,
                                   file.length, LIBSPECTRUM_ID_UNKNOWN,
                                   filename );
  }
  utils_close_file( &file );
  return error;
}

int
snapshot_request_rzx_external( const char *filename,
                               fuse_open_request *request )
{
  int error = snapshot_read_pending_path( filename );
  pending_snapshot.source = SNAPSHOT_RZX_EXTERNAL;
  if( !error ) error = snapshot_stage_restore( request );
  if( !request->id ) snapshot_cancel_pending();
  return error;
}

int
snapshot_request_rzx_recording( libspectrum_snap *snap, const char *filename,
                                fuse_open_request *request )
{
  int error = 0;
  pending_snapshot.source = SNAPSHOT_RZX_RECORDING;
  if( snap ) {
    pending_snapshot.snap = snap;
    pending_snapshot.borrowed = 1;
  } else {
    error = snapshot_read_pending_path( filename );
  }
  if( !error ) error = snapshot_stage_restore( request );
  if( !request->id ) snapshot_cancel_pending();
  return error;
}

int
snapshot_rzx_rollback_pending( void )
{
  return pending_snapshot.source == SNAPSHOT_RZX_ROLLBACK;
}

void
snapshot_cancel_rzx_rollback( void )
{
  if( snapshot_rzx_rollback_pending() )
    snapshot_cancel_pending();
}

int
snapshot_request_rzx_rollback( libspectrum_snap *snap,
                               fuse_open_request *request )
{
  int error;
  pending_snapshot.snap = snap;
  pending_snapshot.borrowed = 1;
  pending_snapshot.source = SNAPSHOT_RZX_ROLLBACK;
  error = snapshot_stage_restore( request );
  if( !request->id ) snapshot_cancel_pending();
  return error;
}

int
snapshot_request_open( const libspectrum_file *file,
                       fuse_open_request *request )
{
  int error;
  pending_snapshot.snap = libspectrum_snap_alloc();
  error = libspectrum_snap_read( pending_snapshot.snap, file->buffer, file->length,
                                file->type, NULL );
  if( !error ) {
    error = snapshot_stage_restore( request );
    if( request->id ) {
      pending_snapshot.filename = utils_safe_strdup( file->filename );
      return 0;
    }
  }
  snapshot_cancel_pending();
  return error;
}

static int
snapshot_decision_matches( fuse_media_decision_id id )
{
  return id && id == pending_snapshot.id &&
         fuse_engine_pending_decision() == FUSE_DECISION_SNAPSHOT;
}

static fuse_host_operation_result
snapshot_finish_answer( fuse_open_request *next, int error )
{
  if( next->id ) return FUSE_HOST_OPERATION_NEEDS_DECISION;
  if( pending_snapshot.source == SNAPSHOT_RZX_EXTERNAL ) {
    snapshot_cancel_pending();
    error = rzx_continue_requested_playback( next, error );
  } else {
    if( pending_snapshot.source == SNAPSHOT_RZX_EMBEDDED )
      error = rzx_finish_requested_playback( pending_snapshot.snap, error );
    else if( pending_snapshot.source == SNAPSHOT_RZX_RECORDING )
      error = rzx_finish_requested_recording( error );
    else if( pending_snapshot.source == SNAPSHOT_RZX_ROLLBACK )
      error = rzx_finish_rollback( error );
    else if( !error )
      pokemem_find_pokfile( pending_snapshot.filename );
    snapshot_cancel_pending();
  }
  if( !next->id ) display_refresh_all();
  if( error ) return FUSE_HOST_OPERATION_MEDIA_ERROR;
  return next->id ? FUSE_HOST_OPERATION_NEEDS_DECISION : FUSE_HOST_OPERATION_OK;
}

fuse_host_operation_result
fuse_host_answer_snapshot_joystick( fuse_media_decision_id id,
                                   const fuse_host_joystick *slot,
                                   fuse_open_request *next )
{
  int error;
  fuse_host_operation_result result;

  if( !next ) return FUSE_HOST_OPERATION_INVALID_ARGUMENT;
  *next = (fuse_open_request){ 0 };
  result = fuse_engine_check_operation();
  if( result != FUSE_HOST_OPERATION_OK ) return result;
  if( !snapshot_decision_matches( id ) ||
      pending_snapshot.question != FUSE_OPEN_MAP_JOYSTICK )
    return FUSE_HOST_OPERATION_STALE;
  if( slot && ( *slot < FUSE_HOST_JOYSTICK_1 || *slot > FUSE_HOST_JOYSTICK_KEYBOARD ) )
    return FUSE_HOST_OPERATION_INVALID_ARGUMENT;

  fuse_engine_begin_operation();
  if( slot ) pending_snapshot.outputs[*slot] = joystick_snapshot_type(
    libspectrum_snap_joystick_list( pending_snapshot.snap, pending_snapshot.index ) );
  pending_snapshot.index++;
  fuse_engine_retire_decision( FUSE_DECISION_SNAPSHOT );
  error = snapshot_continue_restore( next );
  result = snapshot_finish_answer( next, error );
  fuse_engine_end_operation();
  return result;
}

fuse_host_operation_result
fuse_host_answer_snapshot_tape( fuse_media_decision_id id,
                                fuse_media_decision_choice choice,
                                const char *filename, fuse_open_request *next )
{
  fuse_host_operation_result result;
  int error = 0;

  if( !next ) return FUSE_HOST_OPERATION_INVALID_ARGUMENT;
  *next = (fuse_open_request){ 0 };
  result = fuse_engine_check_operation();
  if( result != FUSE_HOST_OPERATION_OK ) return result;
  if( !snapshot_decision_matches( id ) ||
      pending_snapshot.question != FUSE_OPEN_REPLACE_SNAPSHOT_TAPE )
    return FUSE_HOST_OPERATION_STALE;
  if( choice == FUSE_MEDIA_DECISION_KEEP ) {
    if( filename ) return FUSE_HOST_OPERATION_INVALID_ARGUMENT;
  } else {
    result = fuse_engine_validate_decision( FUSE_DECISION_SNAPSHOT, id, choice,
                                            filename, 1 );
    if( result != FUSE_HOST_OPERATION_OK ) return result;
  }

  fuse_engine_begin_operation();
  fuse_engine_retire_decision( FUSE_DECISION_SNAPSHOT );
  pending_snapshot.tape_decided = 1;
  if( choice == FUSE_MEDIA_DECISION_CANCEL ) error = 1;
  else if( choice == FUSE_MEDIA_DECISION_SAVE ) error = tape_write( filename );
  else if( choice == FUSE_MEDIA_DECISION_KEEP ) {
    libspectrum_tape_free( pending_snapshot.tape );
    pending_snapshot.tape = NULL;
  }
  if( !error ) error = snapshot_continue_restore( next );
  result = snapshot_finish_answer( next, error );
  if( choice == FUSE_MEDIA_DECISION_CANCEL )
    result = FUSE_HOST_OPERATION_CANCELLED;
  fuse_engine_end_operation();
  return result;
}

fuse_host_operation_result
fuse_host_answer_snapshot_disk( fuse_media_decision_id id,
                                fuse_media_decision_choice choice,
                                const char *filename, fuse_open_request *next )
{
  fuse_host_operation_result result;
  int error = 0;

  if( !next ) return FUSE_HOST_OPERATION_INVALID_ARGUMENT;
  *next = (fuse_open_request){ 0 };
  result = fuse_engine_check_operation();
  if( result != FUSE_HOST_OPERATION_OK ) return result;
  if( !snapshot_decision_matches( id ) ||
      pending_snapshot.question != FUSE_OPEN_REPLACE_SNAPSHOT_DISK )
    return FUSE_HOST_OPERATION_STALE;
  if( choice == FUSE_MEDIA_DECISION_KEEP ) {
    if( filename ) return FUSE_HOST_OPERATION_INVALID_ARGUMENT;
  } else {
    result = fuse_engine_validate_decision( FUSE_DECISION_SNAPSHOT, id, choice,
                                            filename, !pending_snapshot.disk_save_target );
    if( result != FUSE_HOST_OPERATION_OK ) return result;
  }
  fuse_engine_begin_operation();
  fuse_engine_retire_decision( FUSE_DECISION_SNAPSHOT );
  if( choice == FUSE_MEDIA_DECISION_CANCEL ) error = 1;
  else if( choice == FUSE_MEDIA_DECISION_SAVE )
    error = disk_snapshot_save( pending_snapshot.disks, pending_snapshot.disk_index,
                                filename );
  else if( choice == FUSE_MEDIA_DECISION_KEEP )
    disk_snapshot_keep( pending_snapshot.disks, pending_snapshot.disk_index );
  pending_snapshot.disk_index++;
  if( !error ) error = snapshot_continue_restore( next );
  result = snapshot_finish_answer( next, error );
  if( choice == FUSE_MEDIA_DECISION_CANCEL ) result = FUSE_HOST_OPERATION_CANCELLED;
  fuse_engine_end_operation();
  return result;
}

void
snapshot_report_loss( int flags )
{
  if( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS ) {
    ui_error(
      UI_ERROR_WARNING,
      "A large amount of information has been lost in conversion; the snapshot probably won't work"
    );
  } else if( flags & LIBSPECTRUM_FLAG_SNAPSHOT_MINOR_INFO_LOSS ) {
    ui_error(
      UI_ERROR_WARNING,
      "Some information has been lost in conversion; the snapshot may not work"
    );
  }
}

int
snapshot_capture_media( libspectrum_snap *snap, int *flags, int media )
{
  int error = 0;
  *flags |= disk_snapshot_loss( snap );
  if( media & SNAPSHOT_MEDIA_DISKS ) error = disk_snapshot_capture( snap, flags );
  if( !error && ( media & SNAPSHOT_MEDIA_TAPE ) )
    error = tape_snapshot_capture( snap, flags );
  if( error ) {
    disk_snapshot_clear( snap );
    libspectrum_free( libspectrum_snap_tape_data( snap ) );
    libspectrum_snap_set_tape_data( snap, NULL );
    libspectrum_snap_set_tape_length( snap, 0 );
    libspectrum_snap_set_tape_format( snap, LIBSPECTRUM_ID_UNKNOWN );
    libspectrum_snap_set_tape_block( snap, 0 );
  }
  return error;
}

static int
snapshot_write_captured( const char *filename, libspectrum_snap *snap,
                         libspectrum_id_t format, int capture_flags )
{
  libspectrum_byte *buffer = NULL;
  size_t length = 0;
  int flags = 0;
  int error = libspectrum_snap_write( &buffer, &length, &flags, snap, format,
                                      fuse_creator, 0 );
  if( error ) { libspectrum_free( buffer ); return error; }
  snapshot_report_loss( flags | capture_flags );
  error = utils_write_file( filename, buffer, length );
  libspectrum_free( buffer );
  return error;
}

static int
snapshot_finish_save( void )
{
  int error = snapshot_write_captured( pending_snapshot_save.filename,
    pending_snapshot_save.snap, pending_snapshot_save.format,
    pending_snapshot_save.flags );
  snapshot_cancel_save();
  return error;
}

int
snapshot_request_save( const char *filename, fuse_open_request *request )
{
  libspectrum_id_t format;
  libspectrum_class_t class;
  libspectrum_snap *snap;
  int error, flags = 0;

  *request = (fuse_open_request){ 0 };
  if( fuse_engine_pending_decision() != FUSE_DECISION_NONE ) return 1;
  error = libspectrum_identify_file_with_class( &format, &class, filename,
                                                NULL, 0 );
  if( error ) return error;
  if( class != LIBSPECTRUM_CLASS_SNAPSHOT || format == LIBSPECTRUM_ID_UNKNOWN )
    format = LIBSPECTRUM_ID_SNAPSHOT_SZX;
  snap = libspectrum_snap_alloc();
  error = snapshot_copy_to( snap );
  if( error ) { libspectrum_snap_free( snap ); return error; }
  error = snapshot_capture_media( snap, &flags,
    ( settings_current.snapshot_include_tape ? SNAPSHOT_MEDIA_TAPE : 0 ) |
    ( settings_current.snapshot_include_disks ? SNAPSHOT_MEDIA_DISKS : 0 ) );
  if( error == LIBSPECTRUM_ERROR_INVALID || error == LIBSPECTRUM_ERROR_LIMIT ) {
    pending_snapshot_save.snap = snap;
    pending_snapshot_save.filename = utils_safe_strdup( filename );
    pending_snapshot_save.format = format;
    pending_snapshot_save.flags = flags;
    request->id = pending_snapshot_save.id =
      fuse_engine_request_decision( FUSE_DECISION_SNAPSHOT_SAVE );
    if( !request->id ) { snapshot_cancel_save(); return 1; }
    request->question = settings_current.snapshot_include_disks ?
      FUSE_OPEN_SAVE_SNAPSHOT_WITHOUT_MEDIA : FUSE_OPEN_SAVE_SNAPSHOT_WITHOUT_TAPE;
    return 0;
  }
  if( !error ) error = snapshot_write_captured( filename, snap, format, flags );
  libspectrum_snap_free( snap );
  return error;
}

int
snapshot_write_no_prompt( const char *filename )
{
  fuse_open_request request;
  int error = snapshot_request_save( filename, &request );
  if( request.id ) { snapshot_cancel_save(); return 1; }
  return error;
}

int
snapshot_write( const char *filename )
{
  fuse_open_request request;
  int error = snapshot_request_save( filename, &request );
  if( !request.id ) return error;
  if( ui_query( request.question == FUSE_OPEN_SAVE_SNAPSHOT_WITHOUT_TAPE ?
                "The tape cannot be included in this snapshot.\nSave without the tape?" :
                "Requested media cannot be included in this snapshot.\nSave without media?" ) )
    return snapshot_finish_save();
  snapshot_cancel_save();
  return 1;
}

fuse_host_operation_result
fuse_host_answer_snapshot_save( fuse_media_decision_id id, int save_without_media )
{
  fuse_host_operation_result result = fuse_engine_check_operation();
  int error;

  if( result != FUSE_HOST_OPERATION_OK ) return result;
  if( !id || id != pending_snapshot_save.id ||
      fuse_engine_pending_decision() != FUSE_DECISION_SNAPSHOT_SAVE )
    return FUSE_HOST_OPERATION_STALE;
  if( save_without_media != 0 && save_without_media != 1 )
    return FUSE_HOST_OPERATION_INVALID_ARGUMENT;
  fuse_engine_begin_operation();
  if( save_without_media ) {
    fuse_emulation_pause();
    error = snapshot_finish_save();
    fuse_emulation_unpause();
    result = error ? FUSE_HOST_OPERATION_MEDIA_ERROR : FUSE_HOST_OPERATION_OK;
  } else {
    snapshot_cancel_save();
    result = FUSE_HOST_OPERATION_CANCELLED;
  }
  fuse_engine_end_operation();
  return result;
}

int
snapshot_copy_to( libspectrum_snap *snap )
{
  libspectrum_snap_set_machine( snap, machine_current->machine );
  libspectrum_snap_set_late_timings( snap, settings_current.late_timings );

  module_snapshot_to( snap );

  return 0;
}
