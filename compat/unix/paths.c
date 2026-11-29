/* paths.c: Path-related compatibility routines
   Copyright (c) 1999-2012 Philip Kendall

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

#ifdef HAVE_LIBGEN_H
#include <libgen.h>
#endif				/* #ifdef HAVE_LIBGEN_H */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "compat.h"
#include "fuse.h"
#include "ui/ui.h"
#include "utils.h"

void get_relative_directory( char *buffer, size_t bufsize );

const char*
compat_get_temp_path( void )
{
  const char *dir;

  /* Use TMPDIR if specified, if not /tmp */
  dir = getenv( "TMPDIR" ); if( dir ) return dir;
  return "/tmp";
}

const char*
compat_get_fallback_config_path( void )
{
  const char *dir;
  dir = getenv( "HOME" ); if( dir ) return dir;
  return ".";
}

/* Fill buffer with `${!xdg_var}/name`, falling back to
   `$HOME/slug/name` if `${!xdg_var}` is not defined or empty, per XDG
   guidelines. Returns 0 on success, -1 if neither environment
   variable provides usable data or the result would be
   truncated. Does not create directories or cache the result. */
static int
compat_get_xdg_path( char *buffer, size_t bufsize, const char *xdg_var,
                     const char *slug, const char *name )
{
  const char *base;
  int written;

  base = getenv( xdg_var );
  if( base && base[0] ) {
    written = snprintf( buffer, bufsize, "%s/%s", base, name );
  } else {
    const char *home = getenv( "HOME" );
    if( !home || !home[0] ) return -1;
    written = snprintf( buffer, bufsize, "%s/%s/%s", home, slug,
                        name );
  }

  if( written < 0 || (size_t)written >= bufsize ) return -1;
  return 0;
}

const char*
compat_get_config_path( void )
{
  static char *config_path = NULL;
  char path[ PATH_MAX ];
  char *last_sep;

  if( config_path ) return config_path;

  /* First get $XDG_CONFIG_HOME, falling back to $HOME/.config */
  if( compat_get_xdg_path( path, sizeof( path ), "XDG_CONFIG_HOME", ".config",
                           "fuse-emulator" ) )
    return ".";

  /* Create the base directory if it doesn't exist */
  last_sep = strrchr( path, '/' );
  if( last_sep && last_sep != path ) {
    *last_sep = '\0';
    if( mkdir( path, 0700 ) && errno != EEXIST )
      goto mkdir_err;
    *last_sep = '/';
  }

  /* Our config is stored inside $XDG_CONFIG_HOME/fuse-emulator */
  if( mkdir( path, 0700 ) && errno != EEXIST )
    goto mkdir_err;

  config_path = utils_safe_strdup( path );

  return config_path;

mkdir_err:
  ui_error( UI_ERROR_ERROR, "couldn't create directory '%s': %s",
            path, strerror( errno ) );
  return NULL;
}

int
compat_is_absolute_path( const char *path )
{
  return path[0] == '/';
}

int
compat_get_next_path( path_context *ctx )
{
  char buffer[ PATH_MAX ];
  const char *path_segment, *path2;

  switch( (ctx->state)++ ) {

    /* First look relative to the current directory */
  case 0:
    strncpy( ctx->path, ".", PATH_MAX );
    return 1;

    /* Then relative to the Fuse executable */
  case 1:

    switch( ctx->type ) {
    case UTILS_AUXILIARY_LIB: path_segment = "lib"; break;
    case UTILS_AUXILIARY_ROM: path_segment = "roms"; break;
    case UTILS_AUXILIARY_WIDGET: path_segment = "ui/widget"; break;
    default:
      ui_error( UI_ERROR_ERROR, "unknown auxiliary file type %d", ctx->type );
      return 0;
    }

    if( compat_is_absolute_path( fuse_progname ) ) {
      strncpy( buffer, fuse_progname, PATH_MAX );
      buffer[ PATH_MAX - 1 ] = '\0';
    } else {
      get_relative_directory( buffer, PATH_MAX );
    }

    path2 = dirname( buffer );
    snprintf( ctx->path, PATH_MAX, "%s" FUSE_DIR_SEP_STR "%s", path2,
              path_segment );
    return 1;

    /* User-specific data files directory */
  case 2:
    if( compat_get_xdg_path( ctx->path, PATH_MAX, "XDG_DATA_HOME",
                             ".local/share", "fuse" ) ) {
      strncpy( ctx->path, ".", PATH_MAX );
    }
    return 1;

    /* Then where we may have installed the data files */
  case 3:

#ifndef ROMSDIR
    path2 = FUSEDATADIR;
#else				/* #ifndef ROMSDIR */
    path2 = ctx->type == UTILS_AUXILIARY_ROM ? ROMSDIR : FUSEDATADIR;
#endif				/* #ifndef ROMSDIR */
    snprintf( ctx->path, PATH_MAX, "%s", path2 );
    return 1;

  case 4: return 0;
  }
  ui_error( UI_ERROR_ERROR, "unknown path_context state %d", ctx->state );
  fuse_abort();
}
