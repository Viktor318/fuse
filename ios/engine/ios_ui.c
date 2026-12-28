/* ios_ui.c: The user interface functions of the engine for the iPad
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

/* The engine runs on its own thread (fuse_ios.c) and the application is in
   Swift, so most of these have nothing to do: messages go through the
   diagnostic callback, questions are returned by the host API. The picture
   is drawn into a buffer and published at the end of each frame. */

#include "config.h"

#include <pthread.h>
#include <string.h>

#include "display.h"
#include "keyboard.h"
#include "machine.h"
#include "settings.h"
#include "ui/scaler/scaler.h"
#include "ui/ui.h"
#include "ui/ui_internals.h"

#include "ui/uijoystick.c"

#include "fuse_ios.h"
#include "fuse_ios_internal.h"

static const uint32_t colours[16] = {
  0xff000000, 0xff0000c0, 0xffc00000, 0xffc000c0,
  0xff00c000, 0xff00c0c0, 0xffc0c000, 0xffc0c0c0,
  0xff000000, 0xff0000ff, 0xffff0000, 0xffff00ff,
  0xff00ff00, 0xff00ffff, 0xffffff00, 0xffffffff,
};

/* Drawn by the engine thread */
static uint32_t image[ FUSE_IOS_MAX_WIDTH * FUSE_IOS_MAX_HEIGHT ];
static int image_width, image_height, image_changed;

/* The last whole picture, protected by the lock */
static pthread_mutex_t frame_lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t frame_image[ FUSE_IOS_MAX_WIDTH * FUSE_IOS_MAX_HEIGHT ];
static int frame_width, frame_height;
static unsigned int frame_serial;

int
fuse_ios_copy_frame( uint32_t *pixels, int *width, int *height,
                     unsigned int *serial )
{
  int copied = 0;

  pthread_mutex_lock( &frame_lock );
  if( frame_serial != *serial ) {
    memcpy( pixels, frame_image,
            (size_t)frame_width * frame_height * sizeof( *pixels ) );
    *width = frame_width;
    *height = frame_height;
    *serial = frame_serial;
    copied = 1;
  }
  pthread_mutex_unlock( &frame_lock );

  return copied;
}

int
uidisplay_init( int width, int height )
{
  if( width > FUSE_IOS_MAX_WIDTH || height > FUSE_IOS_MAX_HEIGHT ) return 1;

  image_width = width;
  image_height = height;
  memset( image, 0, sizeof( image ) );
  image_changed = 1;
  display_refresh_all();
  return 0;
}

int
uidisplay_end( void )
{
  return 0;
}

int
uidisplay_hotswap_gfx_mode( void )
{
  return 0;
}

void
uidisplay_area( int x, int y, int w, int h )
{
  image_changed = 1;
}

void
uidisplay_frame_end( void )
{
  if( !image_changed || !image_width ) return;
  image_changed = 0;

  pthread_mutex_lock( &frame_lock );
  memcpy( frame_image, image,
          (size_t)image_width * image_height * sizeof( *image ) );
  frame_width = image_width;
  frame_height = image_height;
  /* 0 is what a reader starts with */
  if( !++frame_serial ) frame_serial = 1;
  pthread_mutex_unlock( &frame_lock );
}

/* Draw `bits` pixels of `data`, the top one first; each `scale` wide and
   high. `x' and `y' are in the pixels of the picture. */
static void
draw( int x, int y, unsigned int data, int bits, int scale_x, int scale_y,
      uint32_t ink, uint32_t paper )
{
  uint32_t *first, *pixel;
  int i, j;

  if( x < 0 || y < 0 || x + bits * scale_x > image_width ||
      y + scale_y > image_height ) return;

  first = pixel = &image[ (size_t)y * image_width + x ];
  for( i = bits - 1; i >= 0; i-- ) {
    uint32_t colour = ( data >> i ) & 1 ? ink : paper;
    for( j = 0; j < scale_x; j++ ) *pixel++ = colour;
  }
  for( j = 1; j < scale_y; j++ )
    memcpy( first + (size_t)j * image_width, first,
            bits * scale_x * sizeof( *first ) );
  image_changed = 1;
}

void
uidisplay_putpixel( int x, int y, int colour )
{
  int scale = machine_current->timex ? 2 : 1;
  draw( x * scale, y * scale, 1, 1, scale, scale, colours[ colour & 15 ], 0 );
}

void
uidisplay_plot8( int x, int y, libspectrum_byte data,
                 libspectrum_byte ink, libspectrum_byte paper )
{
  int scale = machine_current->timex ? 2 : 1;
  draw( x * 8 * scale, y * scale, data, 8, scale, scale, colours[ ink & 15 ],
        colours[ paper & 15 ] );
}

/* The high resolution of the Timex machines */
void
uidisplay_plot16( int x, int y, libspectrum_word data,
                  libspectrum_byte ink, libspectrum_byte paper )
{
  draw( x * 16, y * 2, data, 16, 1, 2, colours[ ink & 15 ],
        colours[ paper & 15 ] );
}

keysyms_map_t keysyms_map[] = {
  { 0, 0 } /* End marker */
};

int ui_init( int *argc, char ***argv ) { return 0; }
int ui_end( void ) { return 0; }
int ui_event( void ) { return 0; }

/* Shown through the diagnostic callback */
int
ui_error_specific( ui_error_level severity, const char *message )
{
  return 0;
}

/* The host API returns its questions; should one still get here, nothing is
   to be lost */
ui_confirm_save_t
ui_confirm_save_specific( const char *message )
{
  return UI_CONFIRM_SAVE_CANCEL;
}

ui_confirm_joystick_t
ui_confirm_joystick( libspectrum_joystick libspectrum_type, int inputs )
{
  return UI_CONFIRM_JOYSTICK_JOYSTICK_1;
}

int ui_query_message( const char *message ) { return fuse_ios_query( message ); }
char *ui_get_open_filename( const char *title ) { return NULL; }
char *ui_get_save_filename( const char *title ) { return NULL; }
int ui_get_rollback_point( GSList *points ) { return -1; }

scaler_type
menu_get_scaler( scaler_available_fn selector )
{
  return SCALER_NUM;
}

int
menu_select_roms_with_title( const char *title, size_t start, size_t count,
                             int is_peripheral )
{
  return 0;
}

void ui_breakpoints_updated( void ) {}
int ui_debugger_activate( void ) { return 0; }
int ui_debugger_deactivate( int interruptable ) { return 0; }
int ui_debugger_disassemble( libspectrum_word address ) { return 0; }
int ui_debugger_update( void ) { return 0; }

int ui_menu_item_set_active( const char *path, int active ) { return 0; }
int ui_mouse_grab( int startup ) { return 0; }
int ui_mouse_release( int suspend ) { return 0; }
void ui_pokemem_selector( const char *filename ) {}
int
ui_statusbar_update( ui_statusbar_item item, ui_statusbar_state state )
{
  return 0;
}
int ui_statusbar_update_speed( float speed ) { return 0; }
int
ui_tape_browser_update( ui_tape_browser_update_type change,
                        libspectrum_tape_block *block )
{
  return 0;
}
int ui_widgets_reset( void ) { return 0; }

/* The application keeps its own settings and list of recent files; there is
   no settings file for the engine to read or write */
int
settings_read_config( settings_info *settings )
{
  return 1;
}

int
settings_write_config( settings_info *settings )
{
  return 0;
}
