/* ula_snow.c: deterministic refresh/video collision model
   Copyright (c) 2026 Fredrick Meunier

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version. */

#include "config.h"

#include "ula_snow.h"
#include "display.h"
#include "machine.h"
#include "memory_pages.h"

int ula_snow_active;
static int render_active;
static ula_snow_observer refresh_observer;
static void *refresh_user;
libspectrum_dword ula_snow_window_start, ula_snow_window_span;
unsigned int ula_snow_phase_mask;
/* Machine-constant part of the classifier context, rebuilt by
   ula_snow_reset() once timings and mappings are settled. */
static ula_snow_context base_context;

void
ula_snow_context_set_line_length( ula_snow_context *context,
                                  libspectrum_dword line_length )
{
  context->line_length = line_length;
  /* Round-up fixed-point reciprocal (Granlund-Montgomery family): the
     overshoot is bounded by elapsed/2^40, so the quotient is exact while
     elapsed * line_length stays below 2^40; the guard and the 2^20 frame
     bound give that with three spare bits. */
  context->line_magic = line_length && line_length <= 0xfffff ?
    (libspectrum_qword)( ( 0x10000000000ULL / line_length ) + 1 ) : 0;
}

static void
update_window( void )
{
  if( !ula_snow_active ) {
    ula_snow_window_start = ula_snow_window_span = 0;
  } else if( refresh_observer ) {
    /* Diagnostics record every refresh, including blanking rows. */
    ula_snow_window_start = 0; ula_snow_window_span = 0xffffffffu;
    ula_snow_phase_mask = 0xff;
  } else {
    ula_snow_window_start = base_context.screen_start;
    ula_snow_window_span = 192 * base_context.line_length + 128;
    /* REPLACE triggers on phase 2 and DUPLICATE on phase 4 of the eight-T
       fetch group; nothing else can affect the display. */
    ula_snow_phase_mask = base_context.line_length % 8 == 0 ? 0x14 : 0xff;
  }
}

void
ula_snow_set_observer( ula_snow_observer observer, void *user )
{
  refresh_observer = observer;
  refresh_user = user;
  ula_snow_active = render_active || observer != NULL;
  update_window();
}

void
ula_snow_reset( void )
{
  display_snow_reset();
  switch( machine_current->machine ) {
  case LIBSPECTRUM_MACHINE_16: case LIBSPECTRUM_MACHINE_48:
  case LIBSPECTRUM_MACHINE_128: case LIBSPECTRUM_MACHINE_PLUS2:
    render_active = 1;
    break;
  default: render_active = 0; break;
  }
  ula_snow_active = render_active || refresh_observer != NULL;

  base_context.machine = machine_current->machine;
  ula_snow_context_set_line_length( &base_context,
                                    machine_current->timings.tstates_per_line );
  base_context.frame_length = machine_current->timings.tstates_per_frame;
  base_context.screen_start =
    machine_current->line_times[DISPLAY_BORDER_HEIGHT] +
    4 * DISPLAY_BORDER_WIDTH_COLS - 1;
  update_window();
}

/* Returns 0 for flat memory, 1 for banked, -1 for unsupported models. */
static int
snow_machine_banked( libspectrum_machine machine )
{
  switch( machine ) {
  case LIBSPECTRUM_MACHINE_16: case LIBSPECTRUM_MACHINE_48:
    return 0;
  case LIBSPECTRUM_MACHINE_128: case LIBSPECTRUM_MACHINE_PLUS2:
    return 1;
  default:
    return -1;
  }
}

void
ula_snow_observe( libspectrum_dword time, libspectrum_byte i,
                  libspectrum_byte r, libspectrum_word pc, ula_snow_cycle cycle )
{
  ula_snow_refresh refresh;
  const memory_page *mapping;
  libspectrum_byte data, attr;

  if( !render_active && !refresh_observer ) return;
  if( snow_machine_banked( base_context.machine ) < 0 ) return;
  mapping = &memory_map_read[( (unsigned int)i << 8 ) >>
                             MEMORY_PAGE_SIZE_LOGARITHM];
  refresh.context = base_context;
  refresh.time = time; refresh.pc = pc; refresh.i = i; refresh.r = r;
  refresh.cycle = cycle;
  refresh.context.refresh_page = mapping->source == memory_source_ram ?
                                 mapping->page_num : -1;
  refresh.context.refresh_contended = mapping->contended;
  refresh.context.screen_page = memory_current_screen;
  refresh.fetch = ula_snow_classify( &refresh.context, time, i, r );
  if( render_active && refresh.fetch.effect != ULA_SNOW_NONE ) {
    if( refresh.fetch.effect == ULA_SNOW_DUPLICATE )
      display_snow_commit_first( refresh.fetch.column - 1, refresh.fetch.line );
    /* A duplicate retains the first burst's video address, not its data.
       The classifier supplies that even-column address and CURRENT video
       page. Never replay the renderer's previous bitmap/attribute bytes. */
    data = RAM[refresh.fetch.page][refresh.fetch.pixel_offset];
    attr = RAM[refresh.fetch.page][refresh.fetch.attr_offset];
    display_snow_set_chunk( refresh.fetch.column, refresh.fetch.line, data, attr );
  }
  if( refresh_observer ) refresh_observer( &refresh, refresh_user );
}

/* A collision needs the refresh to read an odd RAM page (1, 3, 5 or 7;
   the -1 sentinel fails the range test) while the ULA displays page 5 or
   7, which differ only in bit 1. The flat machines additionally require
   the displayed page to be page 5 itself. */
static int
snow_pages_collide( int banked, int refresh_page, int screen_page,
                    int contended )
{
  return contended && ( refresh_page & ~6 ) == 1 &&
         ( screen_page & ~2 ) == 5 &&
         ( banked || refresh_page == 5 );
}

/* I in [$40,$80) always collides; banked machines also collide for
   I in [$c0,$100). */
static int
snow_i_eligible( int banked, libspectrum_byte i )
{
  return ( i >= 0x40 && i < 0x80 ) || ( banked && i >= 0xc0 );
}

/* Split frame-relative time into display line and in-line phase. The
   round-up reciprocal is exact for elapsed below 2^20 and no supported
   frame reaches that; the divide is the fallback. */
static void
snow_line_phase( const ula_snow_context *context, libspectrum_dword elapsed,
                 libspectrum_dword *line, libspectrum_dword *phase )
{
  if( context->line_magic ) {
    *line = (libspectrum_dword)(
      ( (libspectrum_qword)elapsed * context->line_magic ) >> 40 );
    *phase = elapsed - *line * context->line_length;
  } else {
    *line = elapsed / context->line_length;
    *phase = elapsed % context->line_length;
  }
}

/* The classifier is a pure function of the context and fetch time. The
   positioning tail is deliberately kept inline here: it runs for every
   collision and an out-of-line call measurably costs the frame. */

ula_snow_fetch
ula_snow_classify( const ula_snow_context *context, libspectrum_dword time,
                   libspectrum_byte i, libspectrum_byte r )
{
  ula_snow_fetch fetch = { ULA_SNOW_NONE, 0, 0, 0, 0, 0 };
  libspectrum_dword elapsed, line, phase;
  unsigned int column;
  int banked = snow_machine_banked( context->machine );

  if( banked < 0 ) return fetch;
  if( !snow_pages_collide( banked, context->refresh_page,
                           context->screen_page,
                           context->refresh_contended ) ) return fetch;
  if( !snow_i_eligible( banked, i ) ) return fetch;
  if( !context->line_length || time >= context->frame_length ||
      time < context->screen_start ) return fetch;

  elapsed = time - context->screen_start;
  snow_line_phase( context, elapsed, &line, &phase );
  if( line >= 192 || phase >= 128 ) return fetch;

  /* Third/fifth T-states of the ULA's eight-T-state group, numbered from
     one in the hardware account. The group is anchored to the first six-T
     contention slot, not the renderer's first-pixel coordinate one T later.
     This is a phase reference only: never contend the refresh itself.
     See hacking/ula-snow.md for the absolute timestamp convention. */
  switch( phase & 7 ) {
  case 2: fetch.effect = ULA_SNOW_REPLACE; break;
  case 4: fetch.effect = ULA_SNOW_DUPLICATE; break;
  default: return fetch;
  }

  /* On banked machines a replace reads from the page the port last
     selected into $4000, refreshed by the screen-page rule. */
  column = ( phase / 8 ) * 2;
  fetch.line = line;
  fetch.column = column + ( fetch.effect == ULA_SNOW_DUPLICATE );
  fetch.pixel_offset = ( ( line & 0xc0 ) << 5 ) |
                       ( ( line & 7 ) << 8 ) |
                       ( ( line & 0x38 ) << 2 ) | column;
  fetch.attr_offset = 0x1800 | ( ( line >> 3 ) << 5 ) | column;
  fetch.page = context->screen_page;
  if( fetch.effect == ULA_SNOW_REPLACE ) {
    fetch.pixel_offset = ( fetch.pixel_offset & 0x3f80 ) | ( r & 0x7f );
    fetch.attr_offset = ( fetch.attr_offset & 0x3f80 ) | ( r & 0x7f );
    if( banked )
      fetch.page = ( context->refresh_page & 4 ) | ( context->screen_page & 3 );
  }
  return fetch;
}
