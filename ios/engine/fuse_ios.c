/* fuse_ios.c: The engine thread of the iPad application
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

#include "config.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdio.h>

#include "fuse-host.h"
#include "fuse-host-input.h"
#include "fuse-host-media.h"
#include "fuse-host-settings.h"
#include "basic_text.h"
#include "compat.h"
#include "fuse.h"
#include "fuse-engine.h"
#include "peripherals/dck.h"
#include "peripherals/if2.h"
#include "session.h"
#include "tape.h"
#include "fuse_ios.h"
#include "fuse_ios_internal.h"

#define QUEUE_SIZE 512
#define EVENT_COUNT 32
#define KEY_HOLD_FRAMES 3	/* The shortest key press, in frames */
#define KEY_SLOTS 64

typedef enum command_type {
  COMMAND_KEY, COMMAND_SPECTRUM_KEY, COMMAND_JOYSTICK, COMMAND_RELEASE_ALL,
  COMMAND_OPEN, COMMAND_SAVE_SNAPSHOT, COMMAND_LOAD_BASIC, COMMAND_SAVE_BASIC,
  COMMAND_SELECT_MACHINE, COMMAND_RESET,
  COMMAND_PAUSE, COMMAND_SAVE_SESSION, COMMAND_TAPE_TOGGLE, COMMAND_TAPE_REWIND,
  COMMAND_EJECT_CARTRIDGE, COMMAND_JOYSTICK_TYPE, COMMAND_OPTION,
  COMMAND_ANSWER_UNSAVED, COMMAND_STOP
} command_type;

typedef struct command {
  command_type type;
  int value, pressed;
  char *text;
} command;

typedef struct event {
  fuse_ios_event type;
  char *text;
} event;

/* Everything up to the next comment is protected by this lock */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static pthread_cond_t idle = PTHREAD_COND_INITIALIZER;
static command queue[ QUEUE_SIZE ];
static size_t queue_start, queue_length;
static int command_running;
static event events[ EVENT_COUNT ];
static size_t event_start, event_length;
static fuse_host_machine_list *machines;

/* Set before the thread starts */
static pthread_t thread;
static int started;
static char *roms_folder, *start_machine;
static int start_sound, start_resume;

/* Only for the engine thread */
static unsigned int frame;
/* The same for the other threads */
static _Atomic unsigned int frames_run;
static struct { int type, value; unsigned int frame; } held[ KEY_SLOTS ];
static fuse_open_request question;
static char current_machine[ 32 ];
static int cartridge;
static int joystick_type = JOYSTICK_TYPE_KEMPSTON;

#ifdef __APPLE__
/* sound/coreaudiosound.c */
void coreaudio_set_session( double rate, unsigned int buffer_frames );
#endif

static void
post_event( fuse_ios_event type, const char *text )
{
  size_t index;

  pthread_mutex_lock( &lock );
  if( event_length == EVENT_COUNT ) {	/* The oldest one is lost */
    free( events[ event_start ].text );
    event_start = ( event_start + 1 ) % EVENT_COUNT;
    event_length--;
  }
  index = ( event_start + event_length++ ) % EVENT_COUNT;
  events[ index ].type = type;
  events[ index ].text = strdup( text ? text : "" );
  pthread_mutex_unlock( &lock );
}

fuse_ios_event
fuse_ios_poll_event( char *text, size_t size )
{
  fuse_ios_event type = FUSE_IOS_EVENT_NONE;

  if( size ) text[0] = '\0';
  pthread_mutex_lock( &lock );
  if( event_length ) {
    event *next = &events[ event_start ];
    type = next->type;
    if( size && next->text ) snprintf( text, size, "%s", next->text );
    free( next->text );
    next->text = NULL;
    event_start = ( event_start + 1 ) % EVENT_COUNT;
    event_length--;
  }
  pthread_mutex_unlock( &lock );

  return type;
}

static void
post( command_type type, int value, int pressed, const char *text )
{
  pthread_mutex_lock( &lock );
  if( started && queue_length < QUEUE_SIZE ) {
    command *next = &queue[ ( queue_start + queue_length++ ) % QUEUE_SIZE ];
    next->type = type;
    next->value = value;
    next->pressed = pressed;
    next->text = text ? strdup( text ) : NULL;
    pthread_cond_signal( &wake );
  }
  pthread_mutex_unlock( &lock );
}

void fuse_ios_key( int key, int pressed )
  { post( COMMAND_KEY, key, pressed, NULL ); }
void fuse_ios_spectrum_key( int key, int pressed )
  { post( COMMAND_SPECTRUM_KEY, key, pressed, NULL ); }
void fuse_ios_joystick( int button, int pressed )
  { post( COMMAND_JOYSTICK, button, pressed, NULL ); }
void fuse_ios_release_all( void ) { post( COMMAND_RELEASE_ALL, 0, 0, NULL ); }
void fuse_ios_open( const char *path ) { post( COMMAND_OPEN, 0, 0, path ); }
void fuse_ios_save_snapshot( const char *path )
  { post( COMMAND_SAVE_SNAPSHOT, 0, 0, path ); }
void fuse_ios_load_basic( const char *path, int reset )
  { post( COMMAND_LOAD_BASIC, !!reset, 0, path ); }
void fuse_ios_save_basic( const char *path )
  { post( COMMAND_SAVE_BASIC, 0, 0, path ); }
void fuse_ios_save_session( void )
  { post( COMMAND_SAVE_SESSION, 0, 0, NULL ); }
void fuse_ios_select_machine( const char *id )
  { post( COMMAND_SELECT_MACHINE, 0, 0, id ); }
void fuse_ios_reset( int hard ) { post( COMMAND_RESET, hard, 0, NULL ); }
void fuse_ios_set_paused( int paused )
  { post( COMMAND_PAUSE, !!paused, 0, NULL ); }
void fuse_ios_tape_toggle( void ) { post( COMMAND_TAPE_TOGGLE, 0, 0, NULL ); }
void fuse_ios_tape_rewind( void ) { post( COMMAND_TAPE_REWIND, 0, 0, NULL ); }
void fuse_ios_eject_cartridge( void )
  { post( COMMAND_EJECT_CARTRIDGE, 0, 0, NULL ); }
void fuse_ios_set_joystick_type( int type )
  { post( COMMAND_JOYSTICK_TYPE, type, 0, NULL ); }
void fuse_ios_set_option( int option, int value )
  { post( COMMAND_OPTION, option, value, NULL ); }
void fuse_ios_answer_unsaved( int discard )
  { post( COMMAND_ANSWER_UNSAVED, discard, 0, NULL ); }

unsigned int
fuse_ios_frames( void )
{
  return atomic_load( &frames_run );
}

int
fuse_ios_wait( int milliseconds )
{
  struct timespec end;
  int error = 0;

  clock_gettime( CLOCK_REALTIME, &end );
  end.tv_sec += milliseconds / 1000;
  end.tv_nsec += ( milliseconds % 1000 ) * 1000000L;
  if( end.tv_nsec >= 1000000000L ) {
    end.tv_sec++;
    end.tv_nsec -= 1000000000L;
  }

  pthread_mutex_lock( &lock );
  while( ( queue_length || command_running ) && !error )
    error = pthread_cond_timedwait( &idle, &lock, &end );
  pthread_mutex_unlock( &lock );

  return !!error;
}

int
fuse_ios_machine( size_t index, const char **id, const char **name )
{
  int found = 0;

  pthread_mutex_lock( &lock );
  if( machines && index < machines->count ) {
    *id = machines->machines[ index ].id;
    *name = machines->machines[ index ].name;
    found = 1;
  }
  pthread_mutex_unlock( &lock );

  return found;
}

static void
diagnostic( void *context, fuse_diagnostic_level level, const char *message )
{
  (void)context;
  post_event( level == FUSE_DIAGNOSTIC_ERROR ? FUSE_IOS_EVENT_ERROR :
              level == FUSE_DIAGNOSTIC_WARNING ? FUSE_IOS_EVENT_WARNING :
                                                 FUSE_IOS_EVENT_INFO,
              message );
}

/* The ROM images are files of the application */
static void
release_rom( void *context )
{
  free( context );
}

static int
acquire_rom( void *context, const char *name, fuse_host_rom *rom )
{
  char path[ 4096 ];
  FILE *file;
  long length;
  unsigned char *data;

  (void)context;
  /* A bare file name only */
  if( strchr( name, '/' ) ) return 1;
  if( snprintf( path, sizeof( path ), "%s/%s", roms_folder, name ) >=
      (int)sizeof( path ) ) return 1;

  file = fopen( path, "rb" );
  if( !file ) return 1;
  if( fseek( file, 0, SEEK_END ) || ( length = ftell( file ) ) <= 0 ||
      length > 0x100000 || fseek( file, 0, SEEK_SET ) ) {
    fclose( file );
    return 1;
  }
  data = malloc( length );
  if( !data || fread( data, 1, length, file ) != (size_t)length ) {
    free( data );
    fclose( file );
    return 1;
  }
  fclose( file );

  rom->data = data;
  rom->length = length;
  rom->custom = 0;
  rom->context = data;
  rom->release = release_rom;
  return 0;
}

/* Tell the application if the machine is not the one it knows about, e.g.
   after a snapshot */
static void
check_machine( void )
{
  fuse_host_machine_info *info;

  if( fuse_host_copy_machine_info( &info ) != FUSE_HOST_OPERATION_OK ) return;
  if( strcmp( info->id, current_machine ) ) {
    snprintf( current_machine, sizeof( current_machine ), "%s", info->id );
    post_event( FUSE_IOS_EVENT_MACHINE, current_machine );
  }
  fuse_host_machine_info_free( info );
}

/* A cartridge can come with a file, a snapshot or the saved session, and go
   with the machine */
static void
check_cartridge( void )
{
  int now = if2_active || dck_active;

  if( now == cartridge ) return;
  cartridge = now;
  post_event( FUSE_IOS_EVENT_CARTRIDGE, now ? "1" : "0" );
}

static void
eject_cartridge( void )
{
  if( if2_active ) fuse_host_eject_cartridge( FUSE_CARTRIDGE_INTERFACE2 );
  if( dck_active ) fuse_host_eject_cartridge( FUSE_CARTRIDGE_TIMEX_DOCK );
}

/* Opening a file can end with a question; the ones with an obvious answer
   are answered here, the others go to the application */
static void
handle_open_result( fuse_host_operation_result result )
{
  while( result == FUSE_HOST_OPERATION_NEEDS_DECISION ) {
    fuse_open_request next = question;
    fuse_host_joystick slot = FUSE_HOST_JOYSTICK_1;

    switch( question.question ) {
    case FUSE_OPEN_MAP_JOYSTICK:
      /* The joystick of the snapshot is the one on the screen */
      result = fuse_host_answer_snapshot_joystick( question.id, &slot, &next );
      break;
    case FUSE_OPEN_MERGE_FLOPPY:
      result = fuse_host_answer_disk_merge( question.id, 1 );
      next.question = FUSE_OPEN_NO_QUESTION;
      break;
    case FUSE_OPEN_RZX_EXTERNAL_SNAPSHOT:
      result =
        fuse_host_answer_rzx_external_snapshot( question.id, NULL, &next );
      break;
    default:
      post_event( FUSE_IOS_EVENT_UNSAVED, NULL );
      return;
    }
    question = next;
  }

  memset( &question, 0, sizeof( question ) );
  check_machine();
}

static void
answer_unsaved( int discard )
{
  fuse_media_decision_choice choice = discard ? FUSE_MEDIA_DECISION_DISCARD :
                                                FUSE_MEDIA_DECISION_CANCEL;
  fuse_open_request next;
  fuse_host_operation_result result;

  memset( &next, 0, sizeof( next ) );
  switch( question.question ) {
  case FUSE_OPEN_SAVE_TAPE:
    result = fuse_host_answer_tape_eject( question.id, choice, NULL );
    break;
  case FUSE_OPEN_SAVE_FLOPPY:
    result = fuse_host_answer_disk_eject( question.id, choice, NULL, &next );
    break;
  case FUSE_OPEN_SAVE_MASS_STORAGE:
    result = fuse_host_answer_mass_storage_eject( question.id, choice );
    break;
  /* The snapshot brings its own tape or disk instead of the changed one */
  case FUSE_OPEN_REPLACE_SNAPSHOT_TAPE:
    result = fuse_host_answer_snapshot_tape( question.id, choice, NULL, &next );
    break;
  case FUSE_OPEN_REPLACE_SNAPSHOT_DISK:
    result = fuse_host_answer_snapshot_disk( question.id, choice, NULL, &next );
    break;
  default:
    return;
  }
  question = next;
  handle_open_result( result );
}

/* A disk which can't go into the snapshot is left out of it */
static void
save_snapshot( const char *path )
{
  fuse_open_request request;

  if( fuse_host_request_snapshot_save( path, &request ) ==
      FUSE_HOST_OPERATION_NEEDS_DECISION )
    fuse_host_answer_snapshot_save( request.id, 1 );
}

static void
set_joystick_type( int type )
{
  settings_info *settings;

  if( type < 0 || type >= JOYSTICK_TYPE_COUNT ) return;
  if( fuse_host_copy_settings( &settings ) != FUSE_HOST_OPERATION_OK ) return;
  settings->joystick_1_output = type;
  /* The interface has to be there too; it can come and go without a reset */
  settings->joy_kempston = type == JOYSTICK_TYPE_KEMPSTON;
  if( fuse_host_apply_settings( settings, 0 ) == FUSE_HOST_OPERATION_OK )
    joystick_type = type;
  fuse_host_free_settings( settings );
}

static void
set_option( int option, int value )
{
  static const char *const stereo[] = { "Mono", "ABC", "ACB" };
  settings_info *settings;

  if( fuse_host_copy_settings( &settings ) != FUSE_HOST_OPERATION_OK ) return;

  switch( (fuse_ios_option)option ) {
  case FUSE_IOS_OPTION_SPEAKER_VOLUME: settings->volume_beeper = value; break;
  case FUSE_IOS_OPTION_AY_VOLUME: settings->volume_ay = value; break;
  case FUSE_IOS_OPTION_AY_STEREO:
    if( value < 0 || value > 2 ) break;
    libspectrum_free( settings->stereo_ay );
    settings->stereo_ay =
      libspectrum_new( char, strlen( stereo[ value ] ) + 1 );
    strcpy( settings->stereo_ay, stereo[ value ] );
    break;
  case FUSE_IOS_OPTION_SPEED: settings->emulation_speed = value; break;
  case FUSE_IOS_OPTION_AUTO_LOAD: settings->auto_load = !!value; break;
  case FUSE_IOS_OPTION_FAST_LOAD:
    settings->fastload = settings->tape_traps =
      settings->accelerate_loader = !!value;
    break;
  case FUSE_IOS_OPTION_LOADING_SOUND: settings->sound_load = !!value; break;
  }

  if( fuse_host_apply_settings( settings, 0 ) != FUSE_HOST_OPERATION_OK )
    fprintf( stderr, "Fuse: option %d = %d refused\n", option, value );
  fuse_host_free_settings( settings );
}

/* session.c can't tell a missing session from a restored one */
static int
session_exists( void )
{
  const char *folder = compat_get_config_path();
  char path[ 4096 ];

  if( !folder ) return 0;
  snprintf( path, sizeof( path ), "%s/fuse-last-session.szx", folder );
  return compat_file_exists( path );
}

/* The same session as that of the Windows edition */
static void
save_session( void )
{
  /* Writing the tape there doesn't mean that the user has it saved */
  int modified = tape_modified;

  fuse_emulation_pause();
  if( session_save() )
    fprintf( stderr, "Fuse: the session couldn't be saved\n" );
  tape_modified = modified;
  fuse_emulation_unpause();
}

/* The engine asks one question while it loads BASIC, and waits for the
   answer. Here the answer is no the first time, and the application asks. */
static int basic_ask;

int
fuse_ios_query( const char *message )
{
  if( !basic_ask ) return 1;
  post_event( FUSE_IOS_EVENT_BASIC_QUESTION, message );
  return 0;
}

static void
load_basic( const char *path, int reset )
{
  if( question.question != FUSE_OPEN_NO_QUESTION ) return;

  fuse_engine_begin_operation();
  basic_ask = !reset;
  basic_text_load( path );
  basic_ask = 0;
  fuse_engine_end_operation();
}

static void
save_basic( const char *path )
{
  int error;

  fuse_engine_begin_operation();
  error = basic_text_save( path );
  fuse_engine_end_operation();
  if( !error ) post_event( FUSE_IOS_EVENT_BASIC_SAVED, path );
}

/* A key release waits until the Spectrum had time to see the press */
static int
release_too_early( const command *next )
{
  size_t i;

  if( next->type != COMMAND_KEY && next->type != COMMAND_SPECTRUM_KEY &&
      next->type != COMMAND_JOYSTICK ) return 0;

  for( i = 0; i < KEY_SLOTS; i++ )
    if( held[i].type == (int)next->type + 1 && held[i].value == next->value ) break;

  if( next->pressed ) {
    if( i == KEY_SLOTS )
      for( i = 0; i < KEY_SLOTS && held[i].type; i++ );
    if( i < KEY_SLOTS ) {
      held[i].type = next->type + 1;
      held[i].value = next->value;
      held[i].frame = frame;
    }
    return 0;
  }

  if( i == KEY_SLOTS ) return 0;
  if( frame - held[i].frame < KEY_HOLD_FRAMES ) return 1;
  held[i].type = 0;
  return 0;
}

/* Returns 1 to stop */
static int
run_command( const command *next, int *paused )
{
  switch( next->type ) {
  case COMMAND_KEY:
    fuse_host_keyboard_event( next->value, next->pressed ); break;
  case COMMAND_SPECTRUM_KEY:
    fuse_host_spectrum_key_event( next->value, next->pressed ); break;
  case COMMAND_JOYSTICK:
    fuse_host_joystick_event( FUSE_HOST_JOYSTICK_1, next->value,
                              next->pressed );
    break;
  case COMMAND_RELEASE_ALL:
    memset( held, 0, sizeof( held ) );
    fuse_host_release_all();
    break;
  case COMMAND_OPEN:
    if( question.question != FUSE_OPEN_NO_QUESTION ) break;
    handle_open_result( fuse_host_open_file( next->text, &question ) );
    break;
  case COMMAND_SAVE_SNAPSHOT:
    save_snapshot( next->text ); break;
  case COMMAND_LOAD_BASIC: load_basic( next->text, next->value ); break;
  case COMMAND_SAVE_BASIC: save_basic( next->text ); break;
  case COMMAND_SELECT_MACHINE:
    fuse_host_select_machine( next->text );
    check_machine();
    break;
  case COMMAND_RESET:
    fuse_host_reset( next->value ? FUSE_HOST_RESET_HARD :
                                   FUSE_HOST_RESET_SOFT );
    break;
  case COMMAND_PAUSE:
    if( fuse_host_set_paused( next->value ) != FUSE_HOST_OPERATION_BUSY )
      *paused = next->value;
    break;
  case COMMAND_SAVE_SESSION: save_session(); break;
  case COMMAND_TAPE_TOGGLE: fuse_host_toggle_tape_play(); break;
  case COMMAND_TAPE_REWIND: fuse_host_rewind_tape(); break;
  case COMMAND_EJECT_CARTRIDGE: eject_cartridge(); break;
  case COMMAND_JOYSTICK_TYPE: set_joystick_type( next->value ); break;
  case COMMAND_OPTION: set_option( next->value, next->pressed ); break;
  case COMMAND_ANSWER_UNSAVED: answer_unsaved( next->value ); break;
  case COMMAND_STOP: return 1;
  }
  return 0;
}

/* Runs the requests in the queue; waits for one if nothing else is to be
   done. Returns 1 to stop */
static int
run_commands( int *paused )
{
  while( 1 ) {
    command next;
    int stop;

    pthread_mutex_lock( &lock );
    while( !queue_length &&
           ( *paused || question.question != FUSE_OPEN_NO_QUESTION ) )
      pthread_cond_wait( &wake, &lock );
    if( !queue_length ||
        ( !*paused && release_too_early( &queue[ queue_start ] ) ) ) {
      pthread_mutex_unlock( &lock );
      return 0;
    }
    next = queue[ queue_start ];
    queue_start = ( queue_start + 1 ) % QUEUE_SIZE;
    queue_length--;
    command_running = 1;
    pthread_mutex_unlock( &lock );

    stop = run_command( &next, paused );
    check_cartridge();
    free( next.text );

    pthread_mutex_lock( &lock );
    command_running = 0;
    if( !queue_length ) pthread_cond_broadcast( &idle );
    pthread_mutex_unlock( &lock );
    if( stop ) return 1;
  }
}

static void*
engine_thread( void *unused )
{
  const fuse_host_resources resources = { NULL, acquire_rom };
  const fuse_host_callbacks callbacks = { diagnostic, NULL, NULL, NULL };
  settings_info settings;
  fuse_init_result result;
  fuse_host_machine_list *list;
  int paused = 0, error;
  (void)unused;

#ifdef __APPLE__
  pthread_setname_np( "Fuse" );
  pthread_set_qos_class_self_np( QOS_CLASS_USER_INTERACTIVE, 0 );
#endif

  memset( &settings, 0, sizeof( settings ) );
  settings_defaults( &settings );
  settings.sound = start_sound;
  settings.joystick_1_output = joystick_type;
  settings.joy_kempston = 1;
  settings.resume_last_session = 1;
  if( start_machine ) {
    libspectrum_free( settings.start_machine );
    settings.start_machine = libspectrum_new( char, strlen( start_machine ) + 1 );
    strcpy( settings.start_machine, start_machine );
  }

  result = fuse_host_prepare_settings( &settings, &resources, &callbacks );
  settings_free( &settings );
  if( result != FUSE_INIT_READY ) {
    char text[ 64 ];
    snprintf( text, sizeof( text ), "Fuse: %d", (int)result );
    post_event( FUSE_IOS_EVENT_FAILED, text );
    fuse_shutdown();
    return NULL;
  }

  if( fuse_host_copy_machine_list( &list ) == FUSE_HOST_OPERATION_OK ) {
    pthread_mutex_lock( &lock );
    machines = list;
    pthread_mutex_unlock( &lock );
  }
  if( start_resume && session_exists() ) {
    fuse_engine_begin_operation();
    error = session_restore();
    fuse_engine_end_operation();
    if( !error ) post_event( FUSE_IOS_EVENT_RESUMED, NULL );
  }
  check_machine();
  check_cartridge();
  post_event( FUSE_IOS_EVENT_READY, current_machine );

  while( !run_commands( &paused ) ) {
    fuse_run_result run = fuse_run_frame();
    frame++;
    atomic_store( &frames_run, frame );
    /* Nothing should stop it here; if something does, don't spin */
    if( run != FUSE_RUN_COMPLETED ) usleep( 20000 );
  }

  fuse_shutdown();
  return NULL;
}

int
fuse_ios_start( const char *roms, const char *data, const char *machine,
                double sample_rate, unsigned int buffer_frames,
                int hungarian, int resume )
{
  pthread_attr_t attributes;
  int error;

  if( started || !roms || !data ) return 1;

  /* Where compat_get_config_path() looks */
  setenv( "XDG_CONFIG_HOME", data, 1 );
  start_resume = resume;

  roms_folder = strdup( roms );
  start_machine = machine ? strdup( machine ) : NULL;
  start_sound = sample_rate > 0;
  fuse_ios_hungarian = hungarian;
#ifdef __APPLE__
  if( start_sound ) coreaudio_set_session( sample_rate, buffer_frames );
#else
  (void)buffer_frames;
#endif

  /* The default stack of a secondary thread is only 512 KB on iOS */
  pthread_attr_init( &attributes );
  pthread_attr_setstacksize( &attributes, 4 * 1024 * 1024 );
  started = 1;
  error = pthread_create( &thread, &attributes, engine_thread, NULL );
  pthread_attr_destroy( &attributes );
  if( error ) started = 0;
  return error;
}

void
fuse_ios_stop( void )
{
  if( !started ) return;
  post( COMMAND_STOP, 0, 0, NULL );
  pthread_join( thread, NULL );
  started = 0;
}
