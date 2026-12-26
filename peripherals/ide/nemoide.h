/* nemoide.h: Nemo IDE interface routines
   Copyright (c) 2003-2016 Garry Lancaster, Philip Kendall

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

*/

#ifndef FUSE_NEMOIDE_H
#define FUSE_NEMOIDE_H

#include "libspectrum.h"

void nemoide_register_startup( void );
void nemoide_reset( int hard_reset );
int nemoide_insert( const char *filename, libspectrum_ide_unit unit );
int nemoide_commit( libspectrum_ide_unit unit );
int nemoide_eject( libspectrum_ide_unit unit );
int nemoide_backing_attached( libspectrum_ide_unit unit );
int nemoide_dirty( libspectrum_ide_unit unit );
int nemoide_eject_authorized( libspectrum_ide_unit unit, int save );

#endif                 /* #ifndef FUSE_NEMOIDE_H */
