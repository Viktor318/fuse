/* snapshot-media.h: staged floppy snapshot media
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
#ifndef FUSE_DISK_SNAPSHOT_MEDIA_H
#define FUSE_DISK_SNAPSHOT_MEDIA_H

#include <libspectrum.h>
#include "drive.h"

typedef struct disk_snapshot disk_snapshot;
int disk_snapshot_loss( libspectrum_snap *snap );
int disk_snapshot_capture( libspectrum_snap *snap, int *flags );
void disk_snapshot_clear( libspectrum_snap *snap );
/* Preparation owns decoded candidates, but leaves live drives untouched.
   Free the batch on every path, including after successful commit. */
int disk_snapshot_prepare( libspectrum_snap *snap, disk_snapshot **prepared );
void disk_snapshot_free( disk_snapshot *prepared );
const disk_drive_info_t *disk_snapshot_next( disk_snapshot *prepared, size_t *index );
void disk_snapshot_keep( disk_snapshot *prepared, size_t index );
int disk_snapshot_save( disk_snapshot *prepared, size_t index, const char *path );
int disk_snapshot_confirm( disk_snapshot *prepared );
/* Once all choices succeed, preserve retained positions before machine reset;
   commit afterwards installs candidates and restores retained metadata. */
void disk_snapshot_preserve( disk_snapshot *prepared );
int disk_snapshot_commit( disk_snapshot *prepared );

#endif
