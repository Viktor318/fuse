/* sound.c: Sound support
   Copyright (c) 2000-2026 Russell Marks, Matan Ziv-Av, Philip Kendall,
                           Fredrick Meunier, Patrik Rak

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

/* The AY white noise RNG algorithm is based on info from MAME's ay8910.c -
 * MAME's licence explicitly permits free use of info (even encourages it).
 */

#include "config.h"

#include <limits.h>
#include <string.h>

#include "ayplay.h"
#include "fuse.h"
#include "event.h"
#include "debugger/debugger.h"
#include "rzx.h"
#include "infrastructure/startup_manager.h"
#include "machine.h"
#include "movie.h"
#include "options.h"
#include "settings.h"
#include "sound.h"
#include "tape.h"
#include "timer/timer.h"
#include "ui/ui.h"
#include "peripherals/sound/sp0256.h"
#include "sound/ay_engine.h"
#include "sound/audio_timeline.h"
#include "sound/blipbuffer.h"
#include "infrastructure/startup_test.h"
#include "sound/output_mixer.h"
#include "sound/source_synths.h"
#include "sound/silence_noise.h"

/* Do we have any of our sound devices available? */

/* configuration */
int sound_enabled = 0;		/* Are we currently using the sound card */
static int lowlevel_owned;       /* Acquired before synthesis is ready. */

static int sound_enabled_ever = 0; /* whether sound has *ever* been in use; see
				      sound_ay_write() and sound_ay_reset() */
int sound_long_buffer = 0;
static int sound_restart_pending = 0;
int sound_stereo_ay = SOUND_STEREO_AY_NONE; /* local copy of settings_current.stereo_ay */

int sound_framesiz;

static int sound_channels;
static sound_silence_noise silence_noise;
/* The master volume: the gain of the last batch (-1: none yet), and the
   silence filler of the output after it (the master volume may turn the
   filler of the recorded PCM into zeros) */
static int master_gain = -1;
static sound_silence_noise output_silence_noise;
/* The level meters, see sound_meter_level() (the AY player may report from
   its own thread: a lost peak only shows a little less on a meter) */
static volatile int source_meter_peak[ SOUND_SOURCES ];
/* The lowest and highest sample of each side heard in this frame: the
   master level meter (the output may have a level which is not heard) */
static int output_low[ 2 ], output_high[ 2 ];

/* The main buffers contain sources which bypass speaker processing. */
Blip_Buffer *left_buf = NULL;
Blip_Buffer *right_buf = NULL;
blip_sample_t *samples = NULL;
static int sound_tv_route = -1;
/* The AY stereo mode changed while playing */
static int sound_ay_route_pending = 0;
static libspectrum_dword audio_position;
/* Subframe delivery is opt-in: legacy backends retain frame-sized batches.
   Test builds may override the interval in CPU T-states. */
#ifdef FUSE_SOUND_TEST_INTERVAL
static libspectrum_dword audio_cut_interval = FUSE_SOUND_TEST_INTERVAL;
#else
static libspectrum_dword audio_cut_interval;
#endif
static int audio_event = -1;
static int audio_frame_suspended;
static void sound_schedule_audio( void );
static void sound_audio_event( libspectrum_dword last_tstates, int type,
                               void *user_data );
static blip_sample_t *frame_samples;
static long frame_sample_count;

static void sound_update_source_routes( void );
static void sound_output_level_reset( void );
static void sound_output_level_report( void );

/* Returns the emulation speed adjusted processor speed */
libspectrum_dword
sound_get_effective_processor_speed( void )
{
  return machine_current->timings.processor_speed / 100 * 
           settings_current.emulation_speed;
}

static int
sound_init_buffer( Blip_Buffer **buf )
{
  *buf = new_Blip_Buffer();
  blip_buffer_set_clock_rate( *buf, sound_get_effective_processor_speed() );
  /* Allow up to 1s of playback buffer - this allows us to cope with slowing
     down to 2% of speed where a single Speccy frame generates just under 1s
     of sound */
  if( FUSE_STARTUP_FAIL( buf == &left_buf ? "sound.left" : "sound.right" ) ||
      blip_buffer_set_sample_rate( *buf, settings_current.sound_freq, 1000 ) ) {
    sound_end();
    ui_error( UI_ERROR_ERROR, "out of memory at %s:%d", __FILE__, __LINE__ );
    return 0;
  }

  blip_buffer_set_bass_freq( *buf, 0 );
  return 1;
}

#ifndef SOUND_DIRECTSOUND
#define MIN_SPEED_PERCENTAGE 2
#define MAX_SPEED_PERCENTAGE 500
#else                        /* #ifndef SOUND_DIRECTSOUND */
/* We are limiting speed until bugs in the DirectSound driver are resolved, see
   [bugs:#364] for more details */
#define MIN_SPEED_PERCENTAGE 50
#define MAX_SPEED_PERCENTAGE 300
#endif                       /* #ifndef SOUND_DIRECTSOUND */

static int
is_in_sound_enabled_range( void )
{
  return settings_current.emulation_speed >= MIN_SPEED_PERCENTAGE &&
    settings_current.emulation_speed <= MAX_SPEED_PERCENTAGE;
}

void
sound_init( const char *device )
{
  float hz;

  /* Allow sound as long as emulation speed is greater than 2%
     (less than that and a single Speccy frame generates more
     than a seconds worth of sound which is bigger than the
     maximum Blip_Buffer of 1 second) */
  if( !( !sound_enabled && settings_current.sound &&
         is_in_sound_enabled_range() ) )
    return;

  /* No sound while running flat out (turbo; fastloading), also if the
     machine is changed meanwhile */
  if( timer_fastloading_active() ) return;

  /* only try for stereo if we need it */
  sound_stereo_ay = sound_ay_stereo_setting();
  if( settings_current.sound &&
      sound_lowlevel_init( device, &settings_current.sound_freq,
                           &sound_stereo_ay ) )
    return;
  lowlevel_owned = 1;
  if( FUSE_STARTUP_FAIL( "sound.backend" ) ) {
    sound_end();
    return;
  }
  if( sound_stereo_ay != SOUND_STEREO_AY_NONE &&
      sound_stereo_ay != SOUND_STEREO_AY_ACB &&
      sound_stereo_ay != SOUND_STEREO_AY_ABC &&
      sound_stereo_ay != SOUND_STEREO_AY_BAC &&
      sound_stereo_ay != SOUND_STEREO_AY_CBA &&
      sound_stereo_ay != SOUND_STEREO_AY_BCA &&
      sound_stereo_ay != SOUND_STEREO_AY_CAB &&
      sound_stereo_ay != SOUND_STEREO_AY_CUSTOM ) {
    ui_error( UI_ERROR_ERROR, "unknown AY stereo separation type: %d",
              sound_stereo_ay );
    fuse_abort();
  }

  sound_channels = sound_stereo_ay != SOUND_STEREO_AY_NONE ? 2 : 1;
  sound_silence_noise_reset( &silence_noise );
  sound_silence_noise_reset( &output_silence_noise );
  master_gain = -1;
  sound_output_level_reset();
  hz = ( float )sound_get_effective_processor_speed() /
                machine_current->timings.tstates_per_frame;
  sound_framesiz = ( float )settings_current.sound_freq / hz + 1;

  if( !sound_init_buffer( &left_buf ) ) return;
  if( sound_channels == 2 && !sound_init_buffer( &right_buf ) ) return;
  if( output_mixer_init( sound_get_effective_processor_speed(),
                         settings_current.sound_freq, sound_framesiz,
                         sound_channels,
                         sound_source_volume( SOUND_SOURCE_BEEPER ) ) ) {
    ui_error( UI_ERROR_ERROR, "could not configure Spectrum output mixer" );
    sound_end();
    return;
  }

  audio_position = 0;
  frame_sample_count = 0;
  audio_frame_suspended = 1;
#ifndef FUSE_SOUND_TEST_INTERVAL
#ifdef SOUND_SUBFRAME_OUTPUT
  audio_cut_interval = sound_audio_interval_tstates(
                         sound_get_effective_processor_speed() );
#else
  audio_cut_interval = 0;
#endif
#endif
  if( audio_cut_interval && audio_event < 0 )
    audio_event = event_register( sound_audio_event, "Audio cut" );
  ay_engine_init( sound_source_volume( SOUND_SOURCE_AY ), sound_stereo_ay );
  sound_ay_volume_changed();
  /* The sound generator starts from the registers the AY has now (they
     may have changed while the sound was off, e.g. in the AY player) */
  {
    int reg;
    for( reg = 0; reg < 14; reg++ )
      ay_engine_write( reg, machine_current->ay.registers[ reg ], 0 );
  }
  source_synths_init( left_buf, right_buf, sound_channels == 2,
                      sound_source_volume( SOUND_SOURCE_SPECDRUM ),
                      sound_source_volume( SOUND_SOURCE_COVOX ),
                      sound_source_volume( SOUND_SOURCE_USPEECH ) );
  samples = libspectrum_new0( blip_sample_t, sound_framesiz * sound_channels );
  frame_samples = libspectrum_new0( blip_sample_t,
                                    sound_framesiz * sound_channels );
  if( FUSE_STARTUP_FAIL( "sound.samples" ) ) {
    sound_end();
    return;
  }

  sound_enabled = sound_enabled_ever = 1;
  sound_tv_route = -1;
  sound_update_source_routes();
  movie_init_sound( settings_current.sound_freq, sound_stereo_ay );
}

void
sound_pause( void )
{
  if( sound_enabled )
    sound_end();
}

void
sound_unpause( void )
{
  /* No sound if fastloading (or turbo) in progress */
  if( timer_fastloading_active() )
    return;

  sound_init( settings_current.sound_device );
}

void
sound_end( void )
{
  if( audio_event >= 0 ) event_remove_type( audio_event );
  /* Each synthesis helper tolerates absent resources. sound_enabled describes
     usable output, not ownership of a partially constructed pipeline. */
  ay_engine_end();
  source_synths_end();
  output_mixer_end();
  delete_Blip_Buffer( &left_buf );
  delete_Blip_Buffer( &right_buf );

  if( lowlevel_owned ) {
    lowlevel_owned = 0;
    sound_lowlevel_end();
  }
  libspectrum_free( samples );
  libspectrum_free( frame_samples );
  samples = frame_samples = NULL;
  audio_position = 0;
  frame_sample_count = 0;
  sound_enabled = 0;
}

void
sound_register_startup( void )
{
  startup_manager_module dependencies[] = {
    STARTUP_MANAGER_MODULE_EVENT, STARTUP_MANAGER_MODULE_SETUID
  };
  startup_manager_register( STARTUP_MANAGER_MODULE_SOUND, dependencies,
                            ARRAY_SIZE( dependencies ), NULL, NULL, sound_end );
}

void
sound_ay_stereo_changed( void )
{
  int stereo = sound_ay_stereo_setting();

  /* The panoramas depend on the mode */
  sound_ay_volume_changed();
  if( !sound_enabled ) return;	/* sound_init() reads it */
  /* Custom: the places of the channels may have changed */
  if( stereo == sound_stereo_ay && stereo != SOUND_STEREO_AY_CUSTOM ) return;

  if( ( stereo == SOUND_STEREO_AY_NONE ) !=
      ( sound_stereo_ay == SOUND_STEREO_AY_NONE ) ) {
    /* Mono <-> stereo: the output has to be opened again */
    sound_end();
    sound_unpause();
    return;
  }

  /* Between stereo modes: the channels are routed again at the start of
     the next interval */
  sound_stereo_ay = stereo;
  sound_ay_route_pending = 1;
}

int
sound_ay_stereo_setting( void )
{
  return sound_ay_stereo_from_name( settings_current.stereo_ay );
}

int
sound_ay_stereo_from_name( const char *value )
{
  static const struct { const char *name; int mode; } modes[] = {
    { "Mono", SOUND_STEREO_AY_NONE }, { "None", SOUND_STEREO_AY_NONE },
    { "ABC", SOUND_STEREO_AY_ABC }, { "ACB", SOUND_STEREO_AY_ACB },
    { "BAC", SOUND_STEREO_AY_BAC }, { "BCA", SOUND_STEREO_AY_BCA },
    { "CBA", SOUND_STEREO_AY_CBA }, { "CAB", SOUND_STEREO_AY_CAB },
    { "Custom", SOUND_STEREO_AY_CUSTOM },
  };
  size_t i, j;

  if( !value ) return SOUND_STEREO_AY_NONE;
  for( i = 0; i < ARRAY_SIZE( modes ); i++ ) {
    const char *name = modes[i].name;
    for( j = 0; name[j] && value[j]; j++ ) {
      char c = value[j];
      if( c >= 'a' && c <= 'z' ) c -= 'a' - 'A';
      if( c != ( name[j] >= 'a' && name[j] <= 'z' ?
                 name[j] - ( 'a' - 'A' ) : name[j] ) ) break;
    }
    if( !name[j] && !value[j] ) return modes[i].mode;
  }
  return SOUND_STEREO_AY_NONE;
}

int
sound_ay_place_setting( const char *value, int def )
{
  if( !value ) return def;
  if( !strcmp( value, "Left" ) ) return SOUND_AY_LEFT;
  if( !strcmp( value, "Centre" ) ) return SOUND_AY_CENTRE;
  if( !strcmp( value, "Right" ) ) return SOUND_AY_RIGHT;
  return def;
}

static int *
pan_setting( int channel )
{
  switch( channel ) {
  case 0: return &settings_current.pan_ay_a;
  case 1: return &settings_current.pan_ay_b;
  default: return &settings_current.pan_ay_c;
  }
}

int
sound_ay_channel_pan( int stereo, int channel )
{
  int position[3], pan;

  if( channel < 0 || channel > 2 || stereo == SOUND_STEREO_AY_NONE ) return 0;
  pan = *pan_setting( channel );
  if( pan >= -100 && pan <= 100 ) return pan;
  /* Not set: where the stereo mode puts the channel */
  sound_ay_channel_positions( stereo, position );
  return position[ channel ] == SOUND_AY_LEFT ? -100 :
         position[ channel ] == SOUND_AY_RIGHT ? 100 : 0;
}

void
sound_ay_pan_set( int channel, int pan )
{
  if( channel < 0 || channel > 2 ) return;
  *pan_setting( channel ) = pan;
}

void
sound_ay_pans_reset( void )
{
  int channel;

  for( channel = 0; channel < 3; channel++ )
    *pan_setting( channel ) = SOUND_AY_PAN_MODE;
}

/* Where each channel is heard (left, centre, right) */
void
sound_ay_channel_positions( int stereo, int position[3] )
{
  int i;

  switch( stereo ) {
  case SOUND_STEREO_AY_ACB:
    position[0] = SOUND_AY_LEFT; position[1] = SOUND_AY_RIGHT;
    position[2] = SOUND_AY_CENTRE;
    break;
  case SOUND_STEREO_AY_ABC:
    position[0] = SOUND_AY_LEFT; position[1] = SOUND_AY_CENTRE;
    position[2] = SOUND_AY_RIGHT;
    break;
  case SOUND_STEREO_AY_BAC:
    position[0] = SOUND_AY_CENTRE; position[1] = SOUND_AY_LEFT;
    position[2] = SOUND_AY_RIGHT;
    break;
  case SOUND_STEREO_AY_CBA:
    position[0] = SOUND_AY_RIGHT; position[1] = SOUND_AY_CENTRE;
    position[2] = SOUND_AY_LEFT;
    break;
  case SOUND_STEREO_AY_BCA:
    position[0] = SOUND_AY_RIGHT; position[1] = SOUND_AY_LEFT;
    position[2] = SOUND_AY_CENTRE;
    break;
  case SOUND_STEREO_AY_CAB:
    position[0] = SOUND_AY_CENTRE; position[1] = SOUND_AY_RIGHT;
    position[2] = SOUND_AY_LEFT;
    break;
  case SOUND_STEREO_AY_CUSTOM:
    position[0] = sound_ay_place_setting( settings_current.stereo_ay_a,
                                          SOUND_AY_LEFT );
    position[1] = sound_ay_place_setting( settings_current.stereo_ay_b,
                                          SOUND_AY_CENTRE );
    position[2] = sound_ay_place_setting( settings_current.stereo_ay_c,
                                          SOUND_AY_RIGHT );
    for( i = 0; i < 3; i++ )
      if( position[i] < SOUND_AY_LEFT || position[i] > SOUND_AY_RIGHT )
        position[i] = SOUND_AY_CENTRE;
    break;
  default:
    for( i = 0; i < 3; i++ ) position[i] = SOUND_AY_CENTRE;
    break;
  }
}

int
sound_source_volume( int source )
{
  int volume, muted;

  switch( source ) {
  case SOUND_SOURCE_MASTER:
    volume = settings_current.volume_master;
    muted = settings_current.mute_master;
    break;
  case SOUND_SOURCE_AY:
    volume = settings_current.volume_ay;
    muted = settings_current.mute_ay;
    break;
  case SOUND_SOURCE_BEEPER:
    volume = settings_current.volume_beeper;
    muted = settings_current.mute_beeper;
    break;
  case SOUND_SOURCE_USPEECH:
    volume = settings_current.volume_uspeech;
    muted = settings_current.mute_uspeech;
    break;
  case SOUND_SOURCE_SPECDRUM:
    volume = settings_current.volume_specdrum;
    muted = settings_current.mute_specdrum;
    break;
  case SOUND_SOURCE_COVOX:
    volume = settings_current.volume_covox;
    muted = settings_current.mute_covox;
    break;
  default:
    return 0;
  }

  if( muted || volume < 0 ) return 0;
  return volume > 100 ? 100 : volume;
}

void
sound_meter_level( int source, int level )
{
  if( source < 0 || source >= SOUND_SOURCES ) return;
  if( level < 0 ) level = -level;
  if( level > source_meter_peak[ source ] )
    source_meter_peak[ source ] = level;
}

int
sound_meter_take( int source )
{
  int peak;

  if( source < 0 || source >= SOUND_SOURCES ) return 0;
  peak = source_meter_peak[ source ];
  source_meter_peak[ source ] = 0;
  return peak;
}

static void
sound_output_level_reset( void )
{
  output_low[0] = output_low[1] = INT_MAX;
  output_high[0] = output_high[1] = INT_MIN;
}

/* End of a frame: how far the output went */
static void
sound_output_level_report( void )
{
  int channel, level = 0;

  for( channel = 0; channel < 2; channel++ )
    if( output_high[ channel ] - output_low[ channel ] > 2 * level )
      level = ( output_high[ channel ] - output_low[ channel ] ) / 2;
  /* The silence filler alone is not a level */
  if( level > 1 ) sound_meter_level( SOUND_SOURCE_MASTER, level );
  sound_output_level_reset();
}

/* The master volume on the samples going to the sound output, gliding from
   the gain of the last batch to the new one, so that moving the fader is
   not heard as steps; then the master level meter */
static void
sound_master_volume_apply( blip_sample_t *output, long count )
{
  int target = sound_source_volume( SOUND_SOURCE_MASTER );
  long frames = count / sound_channels, i;
  int channel;

  if( master_gain < 0 ) master_gain = target;

  if( master_gain != 100 || target != 100 ) {
    for( i = 0; i < frames; i++ ) {
      double gain = ( master_gain +
                      (double)( target - master_gain ) * ( i + 1 ) / frames )
                    / 100.0;
      for( channel = 0; channel < sound_channels; channel++ ) {
        blip_sample_t *sample = &output[ i * sound_channels + channel ];
        *sample = (blip_sample_t)( *sample * gain );
      }
    }
    master_gain = target;
    /* Keep the output from going digitally silent, as before the master
       volume */
    sound_silence_noise_apply( &output_silence_noise, output, count,
                               sound_channels );
  }

  for( i = 0; i < count; i++ ) {
    channel = i % sound_channels;
    if( output[i] < output_low[ channel ] ) output_low[ channel ] = output[i];
    if( output[i] > output_high[ channel ] )
      output_high[ channel ] = output[i];
  }
}

void
sound_ay_volume_changed( void )
{
  ay_engine_set_volume( sound_source_volume( SOUND_SOURCE_AY ) );
  ay_engine_set_channel_volume( 0, settings_current.volume_ay_a );
  ay_engine_set_channel_volume( 1, settings_current.volume_ay_b );
  ay_engine_set_channel_volume( 2, settings_current.volume_ay_c );
  {
    int channel, stereo = sound_ay_stereo_setting();
    for( channel = 0; channel < 3; channel++ )
      ay_engine_set_channel_pan( channel,
                                 sound_ay_channel_pan( stereo, channel ) );
  }
  ayplay_update_mix();
}

void
sound_ay_write( int reg, int val, libspectrum_dword now )
{
  /* Without sound nothing is queued: the queue would fill up, and its old
     writes would be played when the sound starts again */
  if( !sound_enabled ) return;
  sound_interval_time( now );
  ay_engine_write( reg, val, now );
}

void
sound_ay_reset( void )
{
  /* A source reset is not a timestamped write in the current audio timeline. */
  sound_suspend_subframe();
  ay_engine_reset();
  output_mixer_reset( audio_position ? left_buf->offset_ : 0 );
  sound_tv_route = -1;
}

void
sound_sp0256_write( libspectrum_dword at_tstates, libspectrum_signed_word val )
{
  if( !sound_enabled ) return;
  sound_update_source_routes();
  source_synths_sp0256_write( at_tstates, val );
}

int
sound_resolve_speaker_type( int selected_type, int machine_capabilities,
                            int uspeech_enabled )
{
  if( selected_type != SOUND_SPEAKER_TYPE_AUTOMATIC ) return selected_type;

  /* A connected Currah routes its speech and the Spectrum MIC lead through
   * the television, including on machines which normally use a beeper. */
  if( uspeech_enabled ) return SOUND_SPEAKER_TYPE_TV;

  return machine_capabilities & LIBSPECTRUM_MACHINE_CAPABILITY_BEEPER ?
           SOUND_SPEAKER_TYPE_BEEPER : SOUND_SPEAKER_TYPE_TV;
}

unsigned int
sound_tv_source_routes( int speaker_type, int machine_capabilities )
{
  if( speaker_type != SOUND_SPEAKER_TYPE_TV ) return 0;

  return SOUND_ROUTE_ULA_MIC | SOUND_ROUTE_USPEECH |
         ( ( machine_capabilities & LIBSPECTRUM_MACHINE_CAPABILITY_AY ) ?
             SOUND_ROUTE_BUILTIN_AY : 0 );
}

static void
sound_update_source_routes( void )
{
  int speaker_type = output_mixer_speaker_type();
  unsigned int routes = sound_tv_source_routes(
                          speaker_type, machine_current->capabilities );
  int tv_route = speaker_type == SOUND_SPEAKER_TYPE_TV;
  int ay_to_tv = routes & SOUND_ROUTE_BUILTIN_AY;
  Blip_Buffer *ay_left = ay_to_tv ? output_mixer_tv_left() : left_buf;
  Blip_Buffer *ay_right = ay_to_tv ? output_mixer_tv_right() : right_buf;
  Blip_Buffer *speech_left = tv_route ? output_mixer_tv_left() : left_buf;
  Blip_Buffer *speech_right = tv_route ? output_mixer_tv_right() : right_buf;

  if( sound_tv_route == tv_route ) {
    if( sound_ay_route_pending )
      ay_engine_set_outputs( ay_left, ay_right, sound_stereo_ay );
    sound_ay_route_pending = 0;
    return;
  }
  sound_ay_route_pending = 0;

  ay_engine_set_outputs( ay_left, ay_right, sound_stereo_ay );

  source_synths_set_speech_output( speech_left, speech_right );

  output_mixer_route_changed();
  sound_tv_route = tv_route;
}

libspectrum_dword
sound_audio_position( void )
{
  return audio_position;
}

libspectrum_dword
sound_interval_time( libspectrum_dword frame_time )
{
  /* Future events may overshoot the machine frame, but consumed time cannot
     be written again. Never hide a caller error by clamping or wrapping. */
  if( frame_time < audio_position ) {
    ui_error( UI_ERROR_ERROR, "Audio event precedes extracted timeline" );
    fuse_abort();
  }
  return frame_time - audio_position;
}

/* Endpoints are machine tstates in this frame, ordered in [0, F]. Equal
   endpoints are no-ops; backwards or beyond-F endpoints fail before mutation.
   Call only at a safe machine-time boundary: ULA/DAC events must not already
   have been delivered beyond the endpoint. Route/settings changes and source
   resets are discontinuities, not partitions of an otherwise identical frame.
   The subframe scheduler retries at actual CPU progress only after
   strictly older queued source events have drained.
   Blip retains its fractional offset and impulse tail across every interval. */
static int
sound_advance_to( libspectrum_dword endpoint )
{
  if( endpoint < audio_position ||
      endpoint > machine_current->timings.tstates_per_frame ) return -1;
  if( !sound_enabled || endpoint == audio_position ) return 0;

  const libspectrum_dword elapsed = endpoint - audio_position;
  long frames = blip_buffer_samples_after( left_buf, elapsed );
  if( frames < 0 ) return -1;
  /* Preserve the legacy extraction limit for the whole machine frame, not
     separately for each interval. Rounded Blip rates can leave unread samples
     even at F; those samples and fractional residue belong to the next read. */
  const long remaining = sound_framesiz - frame_sample_count / sound_channels;
  if( frames > remaining ) frames = remaining;

#ifdef SOUND_PCM_ADMISSION
  /* Source events alter amplitudes, not sample geometry. Physical admission
     precedes route/source/filter/Blip mutation, including zero-sample cuts. */
  if( settings_current.sound && frames && sound_lowlevel_reserve( frames ) < 0 )
    return -1;
#endif

  sound_update_source_routes();
  sp0256_advance_to( endpoint );
  ay_engine_render( endpoint );
  /* Volumes changed meanwhile: at the end of the interval, after its
     writes */
  source_synths_update_volumes( elapsed );

  blip_buffer_end_frame( left_buf, elapsed );

  long count;
  if( sound_stereo_ay != SOUND_STEREO_AY_NONE ) {
    blip_buffer_end_frame( right_buf, elapsed );

    /* Read left channel into even samples, right channel into odd samples:
       LRLRLRLRLR... */
    count = blip_buffer_read_samples( left_buf, samples, frames, 1 );
    blip_buffer_read_samples( right_buf, samples + 1, count, 1 );
    count <<= 1;
  } else {
    count = blip_buffer_read_samples( left_buf, samples, frames,
                                      BLIP_BUFFER_DEF_STEREO );
  }

  if( count != frames * sound_channels ) fuse_abort();
  output_mixer_advance( elapsed, samples, count );
  /* Keep short digital silences from triggering aggressive DAC auto-muting.
     Apply to the final PCM, including recordings, not the speaker model. */
  sound_silence_noise_apply( &silence_noise, samples, count, sound_channels );
#ifndef HAVE_WASAPI_AUDIO
  /* The music of the AY player (with WASAPI it has a stream of its own) */
  if( count )
    ayplay_render( samples, count / sound_channels, sound_channels,
                   settings_current.sound_freq );
#endif
  memcpy( frame_samples + frame_sample_count, samples,
          count * sizeof( *samples ) );
  frame_sample_count += count;
  audio_position = endpoint;
  /* Recordings above, the master volume only for what is heard */
  if( count ) sound_master_volume_apply( samples, count );

  if( settings_current.sound && count )
    sound_lowlevel_frame( samples, count );
  return 0;
}

static int
sound_can_produce_subframe( void )
{
  return audio_cut_interval && sound_enabled && !audio_frame_suspended &&
         !rzx_playback && !movie_recording &&
         debugger_mode == DEBUGGER_MODE_INACTIVE;
}

int
sound_normal_producer_context( void )
{
  return sound_can_produce_subframe();
}

static void
sound_schedule_audio( void )
{
  libspectrum_dword next;
  libspectrum_dword frame_end = machine_current->timings.tstates_per_frame;

  if( !sound_can_produce_subframe() || audio_cut_interval >= frame_end ||
      tstates >= frame_end ) return;

  /* Skip overtaken lattice cuts rather than producing catch-up batches. */
  next = ( tstates / audio_cut_interval + 1 ) * audio_cut_interval;
  if( next < frame_end ) event_add( next, audio_event );
}

static void
sound_audio_event( libspectrum_dword last_tstates, int type GCC_UNUSED,
                   void *user_data GCC_UNUSED )
{
  libspectrum_dword frame_end = machine_current->timings.tstates_per_frame;

  if( !sound_can_produce_subframe() || tstates >= frame_end ) return;
  if( tstates < audio_position ) {
    /* A discontinuous clock change invalidates the committed audio cursor. */
    sound_suspend_subframe();
    return;
  }
  /* Port writes may already extend past the nominal cut, while older tape
   * callbacks are still queued. Retry at actual instruction progress after
   * strictly older events (including newly scheduled overdue tape edges).
   * Equal-time impulses belong to the following half-open interval; do not
   * depend on event-type tie ordering. Frame crossing belongs to sound_frame.
   */
  if( last_tstates != tstates || event_next_event < tstates ) {
    event_add( tstates, audio_event );
    return;
  }
  if( sound_advance_to( tstates ) ) {
    ui_error( UI_ERROR_ERROR, "Cannot admit audio production batch" );
    fuse_abort();
  }
  sound_schedule_audio();
}

void
sound_suspend_subframe( void )
{
  if( !audio_cut_interval || !sound_enabled ) return;

  if( audio_event >= 0 ) event_remove_type( audio_event );
  audio_frame_suspended = 1;
  /* Clock/source discontinuities cannot retract PCM already published. Drop
   * the partial frame's synthesis history through the existing teardown path;
   * finish this frame without interior cuts, then resume from a frame boundary.
   */
  if( audio_position ) {
    sound_end();
    sound_unpause();
  }
}

void
sound_frame( void )
{
  if( !sound_enabled ) return;
  if( sound_advance_to( machine_current->timings.tstates_per_frame ) ) {
    ui_error( UI_ERROR_ERROR, "Cannot admit audio production batch" );
    fuse_abort();
  }

  output_mixer_end_frame();
  source_synths_end_frame();
  sound_output_level_report();
  if( movie_recording ) movie_add_sound( frame_samples, frame_sample_count );
  ay_engine_end_frame();
  sp0256_end_frame();
  audio_position = 0;
  frame_sample_count = 0;
  audio_frame_suspended = 0;
  sound_schedule_audio();

  if( sound_restart_pending ) {
    sound_restart_pending = 0;
    sound_end();
    sound_init( settings_current.sound_device );
  }
}

/* Reopen the output at the end of the frame (output device changed) */
void
sound_request_restart( void )
{
  if( sound_enabled ) sound_restart_pending = 1;
}

/* The AY player keeps more sound ahead than games do */
void
sound_set_long_buffer( int on )
{
  on = on ? 1 : 0;
  if( sound_long_buffer == on ) return;
  sound_long_buffer = on;
#ifdef HAVE_WASAPI_AUDIO
  /* The WASAPI output sizes its buffer when it starts: restart it with the
     new size at the end of the frame */
  if( sound_enabled ) sound_restart_pending = 1;
#endif
}

