/* ula_snow.c: deterministic refresh/video collision model
   Copyright (c) 2026 Fredrick Meunier

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version. */

#include "config.h"

#include "ula_snow.h"

ula_snow_fetch
ula_snow_classify( const ula_snow_context *context, libspectrum_dword time,
                   libspectrum_byte i, libspectrum_byte r )
{
  ula_snow_fetch fetch = { ULA_SNOW_NONE, 0, 0, 0, 0, 0 };
  libspectrum_dword elapsed, line, phase;
  unsigned int column;
  int banked;

  switch( context->machine ) {
  case LIBSPECTRUM_MACHINE_16:
  case LIBSPECTRUM_MACHINE_48:
    banked = 0;
    break;
  case LIBSPECTRUM_MACHINE_128:
  case LIBSPECTRUM_MACHINE_PLUS2:
    banked = 1;
    break;
  default:
    return fetch;
  }

  if( !context->refresh_contended || context->refresh_page < 0 ||
      context->refresh_page > 7 || !( context->refresh_page & 1 ) ||
      ( context->screen_page != 5 && context->screen_page != 7 ) )
    return fetch;
  if( !banked && ( context->refresh_page != 5 || context->screen_page != 5 ) )
    return fetch;
  if( !( i >= 0x40 && i < 0x80 ) && !( banked && i >= 0xc0 ) )
    return fetch;
  if( !context->line_length || time >= context->frame_length ||
      time < context->screen_start ) return fetch;

  elapsed = time - context->screen_start;
  line = elapsed / context->line_length;
  phase = elapsed % context->line_length;
  if( line >= 192 || phase >= 128 ) return fetch;

  /* Third/fifth T-states of the ULA's eight-T-state group, numbered from
     one in the hardware account. Do not use the contention table's origin.
     See hacking/ula-snow.md for the absolute timestamp convention. */
  switch( phase & 7 ) {
  case 2: fetch.effect = ULA_SNOW_REPLACE; break;
  case 4: fetch.effect = ULA_SNOW_DUPLICATE; break;
  default: return fetch;
  }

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
