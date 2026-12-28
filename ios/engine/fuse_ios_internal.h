/* fuse_ios_internal.h: Shared by the files of the iPad engine layer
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

#ifndef FUSE_IOS_INTERNAL_H
#define FUSE_IOS_INTERNAL_H

/* i18n.c: the language when it isn't set in the settings */
extern int fuse_ios_hungarian;

/* A question of the engine; returns whether the answer is yes */
int fuse_ios_query( const char *message );

#endif			/* #ifndef FUSE_IOS_INTERNAL_H */
