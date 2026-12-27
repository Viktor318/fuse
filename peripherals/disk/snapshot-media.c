/* snapshot-media.c: staged snapshot disk images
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
#include "config.h"
#include <string.h>
#include "snapshot-media.h"
#include "beta.h"
#include "plusd.h"
#include "opus.h"
#include "fdd.h"
#include "ui/ui.h"
#include "ui/uimedia.h"

static const struct {
  fuse_disk_controller controller;
  int slots;
  int (*active)( libspectrum_snap * );
  int (*busy)( void );
  libspectrum_byte *(*data)( libspectrum_snap *, int );
  void (*set_data)( libspectrum_snap *, int, libspectrum_byte * );
  size_t (*length)( libspectrum_snap *, int );
  void (*set_length)( libspectrum_snap *, int, size_t );
  libspectrum_id_t (*format)( libspectrum_snap *, int );
  void (*set_format)( libspectrum_snap *, int, libspectrum_id_t );
  libspectrum_byte (*cylinder)( libspectrum_snap *, int );
  void (*set_cylinder)( libspectrum_snap *, int, libspectrum_byte );
  int (*protected)( libspectrum_snap *, int );
  void (*set_protected)( libspectrum_snap *, int, int );
} kinds[] = {
#define DISK_KIND( prefix, controller, slots ) \
  { controller, slots, libspectrum_snap_##prefix##_active, \
    prefix##_snapshot_disk_busy, \
    libspectrum_snap_##prefix##_disk_data, libspectrum_snap_set_##prefix##_disk_data, \
    libspectrum_snap_##prefix##_disk_length, libspectrum_snap_set_##prefix##_disk_length, \
    libspectrum_snap_##prefix##_disk_format, libspectrum_snap_set_##prefix##_disk_format, \
    libspectrum_snap_##prefix##_disk_cylinder, libspectrum_snap_set_##prefix##_disk_cylinder, \
    libspectrum_snap_##prefix##_disk_write_protected, \
    libspectrum_snap_set_##prefix##_disk_write_protected }
  DISK_KIND( beta, FUSE_DISK_CONTROLLER_BETA, 4 ),
  DISK_KIND( plusd, FUSE_DISK_CONTROLLER_PLUSD, 2 ),
  DISK_KIND( opus, FUSE_DISK_CONTROLLER_OPUS, 2 ),
#undef DISK_KIND
};

typedef struct disk_snapshot_entry {
  const disk_drive_info_t *drive;
  disk_t disk;
  int present, keep, cylinder, write_protected, upside;
} disk_snapshot_entry;
struct disk_snapshot { disk_snapshot_entry entries[8]; };

void
disk_snapshot_clear( libspectrum_snap *snap )
{
  size_t k;
  int slot;
  for( k = 0; k < 3; k++ )
    for( slot = 0; slot < kinds[k].slots; slot++ ) {
      libspectrum_free( kinds[k].data( snap, slot ) );
      kinds[k].set_data( snap, slot, NULL );
      kinds[k].set_length( snap, slot, 0 );
      kinds[k].set_format( snap, slot, LIBSPECTRUM_ID_UNKNOWN );
      kinds[k].set_cylinder( snap, slot, 0 );
      kinds[k].set_protected( snap, slot, 0 );
    }
}

int
disk_snapshot_loss( libspectrum_snap *snap )
{
  size_t k;
  for( k = 0; k < 3; k++ )
    if( kinds[k].active( snap ) && kinds[k].busy() )
      return LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS;
  return 0;
}

int
disk_snapshot_capture( libspectrum_snap *snap, int *flags )
{
  libspectrum_snap *images = libspectrum_snap_alloc();
  size_t k;
  int slot, error = 0;

  *flags |= disk_snapshot_loss( snap );
  for( k = 0; k < 3 && !error; k++ ) {
    for( slot = 0; slot < kinds[k].slots; slot++ )
      if( kinds[k].data( snap, slot ) ) { error = LIBSPECTRUM_ERROR_INVALID; break; }
    if( error ) break;
    if( !kinds[k].active( snap ) ) continue;
    for( slot = 0; slot < kinds[k].slots; slot++ ) {
      const disk_drive_info_t *drive = disk_drive_find( kinds[k].controller, slot );
      disk_type_t type;
      libspectrum_id_t format;
      libspectrum_byte *data = NULL;
      size_t length;
      fdd_t *fdd;
      const fdd_params_t *params;
      int status;
      if( !drive || !drive->is_available || !drive->is_available() ||
          !drive->get_params || !( params = drive->get_params() ) || !params->enabled ||
          !drive->fdd || !drive->fdd->loaded ) continue;
      fdd = drive->fdd;
      if( kinds[k].data( snap, slot ) || fdd->c_cylinder < 0 || fdd->c_cylinder > 86 ) {
        error = LIBSPECTRUM_ERROR_INVALID; break;
      }
      if( fdd->upsidedown ) *flags |= LIBSPECTRUM_FLAG_SNAPSHOT_MAJOR_INFO_LOSS;
      type = k == 0 ? DISK_UDI : k == 2 ? DISK_OPD :
             fdd->disk.type == DISK_IMG ? DISK_IMG : DISK_MGT;
      format = type == DISK_UDI ? LIBSPECTRUM_ID_DISK_UDI :
               type == DISK_OPD ? LIBSPECTRUM_ID_DISK_OPD :
               type == DISK_IMG ? LIBSPECTRUM_ID_DISK_IMG : LIBSPECTRUM_ID_DISK_MGT;
      status = disk_export_buffer( &fdd->disk, type, &data, &length );
      if( status ) {
        error = status == DISK_GEOM || status == DISK_UNSUP ? LIBSPECTRUM_ERROR_INVALID :
                status == DISK_MEM ? LIBSPECTRUM_ERROR_MEMORY : LIBSPECTRUM_ERROR_CORRUPT;
        break;
      }
      kinds[k].set_data( images, slot, data );
      kinds[k].set_length( images, slot, length );
      kinds[k].set_format( images, slot, format );
      kinds[k].set_cylinder( images, slot, fdd->c_cylinder );
      kinds[k].set_protected( images, slot, fdd->wrprot );
    }
  }
  if( !error )
    for( k = 0; k < 3; k++ )
      for( slot = 0; slot < kinds[k].slots; slot++ ) {
        kinds[k].set_data( snap, slot, kinds[k].data( images, slot ) );
        kinds[k].set_data( images, slot, NULL );
        kinds[k].set_length( snap, slot, kinds[k].length( images, slot ) );
        kinds[k].set_format( snap, slot, kinds[k].format( images, slot ) );
        kinds[k].set_cylinder( snap, slot, kinds[k].cylinder( images, slot ) );
        kinds[k].set_protected( snap, slot, kinds[k].protected( images, slot ) );
      }
  libspectrum_snap_free( images );
  return error;
}

void
disk_snapshot_free( disk_snapshot *prepared )
{
  size_t i;
  if( !prepared ) return;
  for( i = 0; i < 8; i++ ) disk_close( &prepared->entries[i].disk );
  libspectrum_free( prepared );
}

int
disk_snapshot_prepare( libspectrum_snap *snap, disk_snapshot **prepared )
{
  disk_snapshot *copy = libspectrum_new0( disk_snapshot, 1 );
  size_t k, index = 0;
  int slot, error = 0, present = 0;
  *prepared = NULL;
  for( k = 0; k < 3 && !error; k++ )
    for( slot = 0; slot < kinds[k].slots; slot++, index++ ) {
      disk_snapshot_entry *entry = &copy->entries[index];
      fdd_t prospective = { 0 };
      const fdd_params_t *params;
      entry->drive = disk_drive_find( kinds[k].controller, slot );
      if( !kinds[k].data( snap, slot ) ) {
        /* Controller reset seeks its current drive to track zero. Even an
           absent image must retain the existing medium's physical position. */
        if( entry->drive && entry->drive->fdd && entry->drive->fdd->loaded ) {
          entry->present = entry->keep = 1;
          present = 1;
        }
        continue;
      }
      if( !kinds[k].active( snap ) || !entry->drive ||
          !entry->drive->fdd || !entry->drive->get_params ||
          !( params = entry->drive->get_params() ) || !params->enabled ) {
        ui_error( UI_ERROR_ERROR, "Snapshot disk requires an enabled controller and drive" );
        error = 1; break;
      }
      error = disk_read_buffer( &entry->disk, kinds[k].data( snap, slot ),
        kinds[k].length( snap, slot ), kinds[k].format( snap, slot ) );
      prospective.type = FDD_SHUGART;
      if( !error ) error = fdd_validate_image( &prospective, &entry->disk );
      if( error || kinds[k].cylinder( snap, slot ) < 0 ||
          kinds[k].cylinder( snap, slot ) > 86 ) { error = 1; break; }
      entry->present = 1;
      entry->cylinder = kinds[k].cylinder( snap, slot );
      entry->write_protected = kinds[k].protected( snap, slot );
      entry->disk.wrprot = entry->write_protected;
      present = 1;
    }
  if( error || !present ) disk_snapshot_free( copy );
  else *prepared = copy;
  return error;
}

const disk_drive_info_t *
disk_snapshot_next( disk_snapshot *prepared, size_t *index )
{
  if( !prepared ) return NULL;
  while( *index < 8 ) {
    disk_snapshot_entry *entry = &prepared->entries[*index];
    if( entry->present && !entry->keep && entry->drive->fdd->loaded &&
        entry->drive->fdd->disk.dirty ) return entry->drive;
    (*index)++;
  }
  return NULL;
}

void
disk_snapshot_keep( disk_snapshot *prepared, size_t index )
{
  disk_snapshot_entry *entry = &prepared->entries[index];
  disk_close( &entry->disk );
  entry->keep = 1;
}

int
disk_snapshot_save( disk_snapshot *prepared, size_t index, const char *path )
{
  return disk_drive_save_snapshot( prepared->entries[index].drive, path );
}

int
disk_snapshot_confirm( disk_snapshot *prepared )
{
  size_t index = 0;
  const disk_drive_info_t *drive;
  while( ( drive = disk_snapshot_next( prepared, &index ) ) ) {
    if( ui_query( "The snapshot contains a disk for %s.\nKeep the current modified disk?",
                  drive->name ) ) disk_snapshot_keep( prepared, index );
    else switch( ui_media_confirm_dirty( drive->name ) ) {
    case UI_CONFIRM_SAVE_SAVE:
      if( disk_drive_save( drive->controller_index, drive->drive_index, 0 ) ) return 1;
      break;
    case UI_CONFIRM_SAVE_DONTSAVE: break;
    default: return 1;
    }
    index++;
  }
  return 0;
}

void
disk_snapshot_preserve( disk_snapshot *prepared )
{
  size_t i;
  if( !prepared ) return;
  for( i = 0; i < 8; i++ ) {
    disk_snapshot_entry *entry = &prepared->entries[i];
    if( entry->keep ) {
      entry->cylinder = entry->drive->fdd->c_cylinder;
      entry->write_protected = entry->drive->fdd->wrprot;
      entry->upside = entry->drive->fdd->upsidedown;
    }
  }
}

int
disk_snapshot_commit( disk_snapshot *prepared )
{
  size_t i;
  if( !prepared ) return 0;
  /* Check every target before replacing even the first disk. */
  for( i = 0; i < 8; i++ ) {
    disk_snapshot_entry *entry = &prepared->entries[i];
    if( entry->present && !entry->keep && ( !entry->drive->is_available ||
        !entry->drive->is_available() ||
        fdd_validate_image( entry->drive->fdd, &entry->disk ) ) )
      return 1;
  }
  for( i = 0; i < 8; i++ ) {
    disk_snapshot_entry *entry = &prepared->entries[i];
    fdd_t *fdd;
    if( !entry->present ) continue;
    fdd = entry->drive->fdd;
    if( !entry->keep ) {
      fdd_unload( fdd );
      disk_close( &fdd->disk );
      fdd->disk = entry->disk;
      entry->disk = (disk_t){ 0 };
      fdd->disk.dirty = 0;
      /* The checks above cover every fdd_load failure; it does not allocate. */
      fdd_load( fdd, 0 );
    }
    fdd->c_cylinder = entry->cylinder;
    fdd->tr00 = !entry->cylinder;
    fdd->upsidedown = entry->upside;
    fdd_wrprot( fdd, entry->write_protected );
    fdd_set_head( fdd, fdd->c_head );
    ui_media_drive_update_menus( entry->drive, UI_MEDIA_DRIVE_UPDATE_ALL );
  }
  return 0;
}
