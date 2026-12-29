/* session.c: save the emulated machine on exit and restore it on start
   Copyright (c) 2026 Viktor (GitHub: Viktor318)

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

/* The session is kept next to the settings file:

     fuse-last-session.szx   the machine, with the disks it can hold
     fuse-last-session.tzx   the tape, if one was inserted
     fuse-last-session-C-D.udi (or .dsk)
                             the disk in drive D of controller C, if it is
                             not in a file as it is now
     fuse-last-session.txt   the tape's current block, the files of the
                             disks and whether they had unsaved changes

   The tape is written separately, whether or not the user has chosen to
   include it in snapshots. */

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libspectrum.h>

#include "compat.h"
#include "periph.h"
#include "peripherals/disk/drive.h"
#include "peripherals/disk/fdd.h"
#include "session.h"
#include "settings.h"
#include "snapshot.h"
#include "tape.h"
#include "utils.h"
#include "ui/ui.h"

#define SESSION_NAME "fuse-last-session"

static FILE *session_info;

static int
session_path( char *path, size_t length, const char *extension )
{
  const char *dir = compat_get_config_path();

  if( !dir ) return 1;
  snprintf( path, length, "%s/" SESSION_NAME ".%s", dir, extension );
  return 0;
}

static int
session_disk_path( char *path, size_t length, const disk_drive_info_t *drive,
                   const char *extension )
{
  const char *dir = compat_get_config_path();

  if( !dir ) return 1;
  snprintf( path, length, "%s/" SESSION_NAME "-%d-%d.%s", dir,
            drive->controller_index, drive->drive_index, extension );
  return 0;
}

/* A copy of the disk, as snapshots can't hold all of them: those of the
   DISCiPLE and the Didaktik, of an interface not in use, or with an unusual
   layout. UDI keeps everything but the captured reads of extended DSKs */
static void
session_write_disk_copy( const disk_drive_info_t *drive )
{
  char path[ PATH_MAX ];
  libspectrum_byte *data = NULL;
  size_t length = 0;
  const char *extension = "udi";

  if( disk_export_buffer( &drive->fdd->disk, DISK_UDI, &data, &length ) ) {
    extension = "dsk";
    if( disk_export_buffer( &drive->fdd->disk, DISK_ECPC, &data, &length ) )
      return;
  }

  if( !session_disk_path( path, sizeof( path ), drive, extension ) )
    utils_write_file( path, data, length );
  libspectrum_free( data );
}

/* The snapshot has the contents of the disks; this is what it can't hold */
static void
session_write_disk( const disk_drive_info_t *drive )
{
  const disk_t *disk = &drive->fdd->disk;
  char path[ PATH_MAX ];

  if( !session_disk_path( path, sizeof( path ), drive, "udi" ) ) remove( path );
  if( !session_disk_path( path, sizeof( path ), drive, "dsk" ) ) remove( path );

  if( !session_info || !drive->fdd->loaded ) return;

  if( disk->dirty || !disk->filename ) session_write_disk_copy( drive );

  fprintf( session_info, "disk=%d %d %d %s\n", drive->controller_index,
           drive->drive_index, !!disk->dirty,
           disk->filename ? disk->filename : "" );
}

static void
session_restore_disk( const char *line )
{
  int controller, which, dirty, offset = 0;
  const char *filename;
  char path[ PATH_MAX ];
  disk_drive_info_t *drive;

  if( sscanf( line, "%d %d %d%n", &controller, &which, &dirty, &offset ) != 3 )
    return;
  filename = line + offset;
  if( *filename == ' ' ) filename++;

  drive = disk_drive_find( controller, which );
  if( !drive || !drive->is_available || !drive->is_available() ) return;

  if( !drive->fdd->loaded ) {
    /* Not in the snapshot: our copy, or the unchanged original */
    if( ( session_disk_path( path, sizeof( path ), drive, "udi" ) ||
          !compat_file_exists( path ) ) &&
        ( session_disk_path( path, sizeof( path ), drive, "dsk" ) ||
          !compat_file_exists( path ) ) ) {
      if( !dirty && *filename && compat_file_exists( filename ) )
        disk_drive_insert( drive, filename, 0 );
      return;
    }
    if( disk_drive_insert( drive, path, 0 ) || !drive->fdd->loaded ) return;
  }

  /* Save goes to the original file */
  libspectrum_free( drive->fdd->disk.filename );
  drive->fdd->disk.filename = *filename ? utils_safe_strdup( filename ) : NULL;
  drive->fdd->disk.dirty = dirty;
}

int
session_save( void )
{
  char snapshot[ PATH_MAX ], tape[ PATH_MAX ], info[ PATH_MAX ];
  int block = -1, modified = 0, error = 0;

  if( !settings_current.resume_last_session ) return 0;

  if( session_path( snapshot, sizeof( snapshot ), "szx" ) ||
      session_path( tape, sizeof( tape ), "tzx" ) ||
      session_path( info, sizeof( info ), "txt" ) )
    return 1;

  if( snapshot_write_session( snapshot ) ) return 1;

  remove( tape );
  remove( info );

  if( tape_present() ) {
    block = tape_get_current_block();
    if( block < 0 ) block = 0;
    modified = tape_modified;

    error = tape_write( tape );
  }

  session_info = fopen( info, "w" );
  if( session_info ) {
    if( block >= 0 && !error )
      fprintf( session_info, "tape_block=%d\ntape_modified=%d\n", block,
               !!modified );
    disk_drive_foreach( session_write_disk );
    fclose( session_info );
    session_info = NULL;
  }

  return !!error;
}

/* Read the session snapshot, but keep the peripherals the user has chosen.
   SZX snapshots don't record every peripheral (e.g. the Fuller Box,
   Melodik, Covox or an empty Interface 2), so a plain snapshot_read()
   would switch those off. */
static int
session_read_snapshot( const char *filename )
{
  utils_file file;
  libspectrum_snap *snap;
  int interface2 = settings_current.interface2;
  int error;

  if( utils_read_file( filename, &file ) ) return 1;

  snap = libspectrum_snap_alloc();
  error = libspectrum_snap_read( snap, file.buffer, file.length,
                                 LIBSPECTRUM_ID_UNKNOWN, filename );
  utils_close_file( &file );
  if( error ) { libspectrum_snap_free( snap ); return error; }

  libspectrum_snap_set_fuller_box_active( snap, settings_current.fuller );
  libspectrum_snap_set_melodik_active( snap, settings_current.melodik );
  libspectrum_snap_set_specdrum_active( snap, settings_current.specdrum );
  libspectrum_snap_set_covox_active( snap, settings_current.covox );
  libspectrum_snap_set_uspeech_active( snap, settings_current.uspeech );

  error = snapshot_copy_from( snap );
  libspectrum_snap_free( snap );
  if( error ) return error;

  if( interface2 && !settings_current.interface2 ) {
    settings_current.interface2 = 1;
    periph_update();
  }

  return 0;
}

int
session_restore( void )
{
  char snapshot[ PATH_MAX ], tape[ PATH_MAX ], info[ PATH_MAX ];
  char line[ PATH_MAX + 32 ];
  int block = 0, modified = 0;
  FILE *f;

  if( !settings_current.resume_last_session ) return 0;

  if( session_path( snapshot, sizeof( snapshot ), "szx" ) ||
      session_path( tape, sizeof( tape ), "tzx" ) ||
      session_path( info, sizeof( info ), "txt" ) )
    return 0;

  if( !compat_file_exists( snapshot ) ) return 0;

  if( session_read_snapshot( snapshot ) ) {
    ui_error( UI_ERROR_WARNING, "The last session could not be restored" );
    return 1;
  }

  f = fopen( info, "r" );
  if( f ) {
    while( fgets( line, sizeof( line ), f ) ) {
      line[ strcspn( line, "\r\n" ) ] = '\0';
      if( !strncmp( line, "tape_block=", 11 ) ) block = atoi( line + 11 );
      else if( !strncmp( line, "tape_modified=", 14 ) )
        modified = atoi( line + 14 );
      else if( !strncmp( line, "disk=", 5 ) ) session_restore_disk( line + 5 );
    }
    fclose( f );
  }

  if( compat_file_exists( tape ) && !tape_open( tape, 0 ) ) {
    if( block > 0 ) tape_select_block( block );
    if( modified ) {
      tape_modified = 1;
      ui_tape_browser_update( UI_TAPE_BROWSER_MODIFIED, NULL );
    }
  }

  return 0;
}
