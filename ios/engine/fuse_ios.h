/* fuse_ios.h: The engine as the iPad application sees it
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

#ifndef FUSE_IOS_H
#define FUSE_IOS_H

#include <stddef.h>
#include <stdint.h>

/* The engine runs on a thread of its own. Every function here may be called
   from any thread: requests go into a queue, which the engine thread empties
   between two frames, and the picture and the events are copied out. */

/* The largest picture: the Timex machines, twice the normal size */
#define FUSE_IOS_MAX_WIDTH 640
#define FUSE_IOS_MAX_HEIGHT 480

/* roms: the folder of the ROM images; machine: e.g. "48" (NULL: 48K);
   sample_rate and buffer_frames: those of the audio session (rate 0: no
   sound); hungarian: the language of the messages; data: an existing folder
   for the saved session; resume: go on with that session if there is one.
   Can be started once. */
int fuse_ios_start( const char *roms, const char *data, const char *machine,
                    double sample_rate, unsigned int buffer_frames,
                    int hungarian, int resume );
/* Stops the engine and waits for its thread */
void fuse_ios_stop( void );

/* The PC style keys (input_key in input.h), those of the Spectrum
   (fuse_host_key in fuse-host.h) and the joystick
   (fuse_host_joystick_button). A key pressed and released quickly is held
   for some frames, so that the Spectrum sees it. */
void fuse_ios_key( int key, int pressed );
void fuse_ios_spectrum_key( int key, int pressed );
void fuse_ios_joystick( int button, int pressed );
void fuse_ios_release_all( void );

void fuse_ios_open( const char *path );
void fuse_ios_save_snapshot( const char *path );
/* A BASIC program from text, see basic_text.h. If the machine has to be
   reset first, the program isn't loaded and FUSE_IOS_EVENT_BASIC_QUESTION
   comes; to go on, call it again with reset set. */
void fuse_ios_load_basic( const char *path, int reset );
/* FUSE_IOS_EVENT_BASIC_SAVED comes when the file is there */
void fuse_ios_save_basic( const char *path );
/* Saves the machine, the tape and its position, to go on with them at the
   next start */
void fuse_ios_save_session( void );
/* Waits until every request so far was carried out; returns 1 if that took
   longer than the time given */
int fuse_ios_wait( int milliseconds );
void fuse_ios_select_machine( const char *id );
void fuse_ios_reset( int hard );
void fuse_ios_set_paused( int paused );
void fuse_ios_tape_toggle( void );
void fuse_ios_tape_rewind( void );
/* Takes the ROM cartridge out, which resets the machine */
void fuse_ios_eject_cartridge( void );

/* Settings of the engine; none of them resets the machine */
typedef enum fuse_ios_option {
  FUSE_IOS_OPTION_SPEAKER_VOLUME,	/* 0 to 100 */
  FUSE_IOS_OPTION_AY_VOLUME,	/* 0 to 100 */
  FUSE_IOS_OPTION_AY_STEREO,	/* 0: mono, 1: ABC, 2: ACB */
  FUSE_IOS_OPTION_SPEED,	/* per cent */
  FUSE_IOS_OPTION_AUTO_LOAD,	/* 0 or 1, like the next two */
  FUSE_IOS_OPTION_FAST_LOAD,
  FUSE_IOS_OPTION_LOADING_SOUND
} fuse_ios_option;
void fuse_ios_set_option( int option, int value );

/* joystick_type_t in fuse-joystick.h */
void fuse_ios_set_joystick_type( int type );

/* How many frames were run so far; doesn't change while it is paused */
unsigned int fuse_ios_frames( void );

/* Copies the picture (0xffRRGGBB pixels, width * height of them without
   gaps) if it isn't the one of *serial; returns whether it did. The buffer
   holds FUSE_IOS_MAX_WIDTH * FUSE_IOS_MAX_HEIGHT pixels. */
int fuse_ios_copy_frame( uint32_t *pixels, int *width, int *height,
                         unsigned int *serial );

typedef enum fuse_ios_event {
  FUSE_IOS_EVENT_NONE,
  FUSE_IOS_EVENT_READY,		/* text: the machine */
  FUSE_IOS_EVENT_FAILED,	/* couldn't start; text: why */
  FUSE_IOS_EVENT_INFO,
  FUSE_IOS_EVENT_WARNING,
  FUSE_IOS_EVENT_ERROR,
  FUSE_IOS_EVENT_MACHINE,	/* the machine changed; text: its id */
  FUSE_IOS_EVENT_RESUMED,	/* the saved session is running */
  FUSE_IOS_EVENT_BASIC_QUESTION,	/* text: the question */
  FUSE_IOS_EVENT_BASIC_SAVED,	/* text: the file */
  FUSE_IOS_EVENT_UNSAVED,	/* opening a file would drop a changed tape or
				   disk; answer with fuse_ios_answer_unsaved */
  FUSE_IOS_EVENT_CARTRIDGE	/* text: "1" if there is a ROM cartridge in the
				   machine now, "0" if there isn't */
} fuse_ios_event;

/* The next event, or FUSE_IOS_EVENT_NONE; the text is UTF-8 */
fuse_ios_event fuse_ios_poll_event( char *text, size_t size );
void fuse_ios_answer_unsaved( int discard );

/* The machines, after FUSE_IOS_EVENT_READY; 0 past the last one */
int fuse_ios_machine( size_t index, const char **id, const char **name );

#endif			/* #ifndef FUSE_IOS_H */
