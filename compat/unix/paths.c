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
#endif                          /* #ifdef HAVE_LIBGEN_H */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "compat.h"
#include "fuse.h"
#include "ui/ui.h"
#include "utils.h"

void get_relative_directory( char *buffer, size_t bufsize );

/* Search state values private to the Unix path search state machine:
   states 0..2 are the fixed search locations handled first, state
   PATH_STATE_FIRST_DATA_DIR + N selects the Nth $XDG_DATA_DIRS entry,
   and PATH_STATE_DONE terminates the search. */
#define PATH_STATE_FIRST_DATA_DIR 3
#define PATH_STATE_DONE ( -1 )

const char *
compat_get_temp_path( void )
{
  const char *dir;

  /* Use TMPDIR if specified, if not /tmp */
  dir = getenv( "TMPDIR" ); if( dir ) return dir;
  return "/tmp";
}

const char *
compat_get_fallback_config_path( void )
{
  const char *dir;
  dir = getenv( "HOME" ); if( dir ) return dir;
  return ".";
}

/* Fill buffer with `${!xdg_var}/name`, falling back to
   `$HOME/slug/name` if `${!xdg_var}` is not defined, empty, or not an
   absolute path, per the XDG Base Directory Specification. Returns 0 on
   success, -1 if neither environment variable provides usable data or
   the result would be truncated. Does not create directories or cache
   the result. */
static int
compat_get_xdg_path( char *buffer, size_t bufsize, const char *xdg_var,
                     const char *slug, const char *name )
{
  const char *base;
  int written;

  base = getenv( xdg_var );
  /* XDG variables must hold absolute paths; relative values are
     invalid and must be ignored */
  if( base && base[0] == '/' ) {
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

const char *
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

/* Extract entry `index` from a colon-separated `dirs` string into
   `buffer`. Empty and relative entries are invalid per the XDG
   specification and are ignored (they do not consume an index).
   Returns 0 on success, -1 if the entry does not exist or would be
   truncated. */
static int
compat_get_data_dirs_entry( const char *dirs, int index, char *buffer,
                            size_t bufsize )
{
  const char *p = dirs;
  int i = 0;

  while( p && *p ) {
    const char *end = strchr( p, ':' );
    size_t length = end ? (size_t)( end - p ) : strlen( p );

    if( length && p[0] == '/' ) {
      if( i == index ) {
        if( length + 1 > bufsize ) return -1;
        memcpy( buffer, p, length );
        buffer[ length ] = '\0';
        return 0;
      }
      i++;
    }

    p = end ? end + 1 : NULL;
  }

  return -1;
}

int
compat_get_next_path( path_context *ctx )
{
  char buffer[ PATH_MAX ];
  const char *path_segment, *path2;

  /* The Unix search state machine: states 0..2 are the fixed locations
     below; state 3 + N selects the Nth preference-ordered
     $XDG_DATA_DIRS entry; PATH_STATE_DONE terminates the search. These
     state values are private to this backend. */

  if( ctx->state == PATH_STATE_DONE ) return 0;

  switch( ctx->state ) {

  /* First look relative to the current directory */
  case 0:
    ctx->state = 1;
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
    ctx->state = 2;
    return 1;

  /* User-specific data files directory */
  case 2:
    ctx->state = PATH_STATE_FIRST_DATA_DIR;
    if( compat_get_xdg_path( ctx->path, PATH_MAX, "XDG_DATA_HOME",
                             ".local/share", "fuse" ) ) {
      strncpy( ctx->path, ".", PATH_MAX );
    }
    return 1;

  /* Then each of the preference-ordered data directories from
     $XDG_DATA_DIRS (defaulting to /usr/local/share:/usr/share per
     the XDG specification), then where we may have installed the
     data files. */
  default:

    if( ctx->state < PATH_STATE_FIRST_DATA_DIR ) goto unknown_state;

    {
      static const char default_data_dirs[] = "/usr/local/share:" "/usr/share";
      const char *dirs = getenv( "XDG_DATA_DIRS" );
      char entry[ PATH_MAX ];

      if( !dirs || !dirs[0] ) dirs = default_data_dirs;

      if( !compat_get_data_dirs_entry( dirs,
                                       ctx->state - PATH_STATE_FIRST_DATA_DIR,
                                       entry, sizeof entry ) ) {
        ctx->state++;
        snprintf( ctx->path, PATH_MAX, "%s" FUSE_DIR_SEP_STR "fuse", entry );
        return 1;
      }

      /* Entries exhausted: finally, where we may have installed the
         data files. */
      ctx->state = PATH_STATE_DONE;

#ifndef ROMSDIR
      path2 = FUSEDATADIR;
#else                           /* #ifndef ROMSDIR */
      path2 = ctx->type == UTILS_AUXILIARY_ROM ? ROMSDIR : FUSEDATADIR;
#endif                          /* #ifndef ROMSDIR */
      snprintf( ctx->path, PATH_MAX, "%s", path2 );
      return 1;
    }
  }

unknown_state:
  ui_error( UI_ERROR_ERROR, "unknown path_context state %d", ctx->state );
  fuse_abort();
}
