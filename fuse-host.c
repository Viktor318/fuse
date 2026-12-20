/* fuse-host.c: host resource callback storage and routing
   Copyright (c) 1999-2026 Philip Kendall and others
   Copyright (c) 2026 Fredrick Meunier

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

#include <string.h>

#include "fuse-engine.h"

static struct host_preparation_state {
  int active;
  fuse_host_resources resources;
  fuse_host_callbacks callbacks;
} host_preparation;

void
fuse_host_begin_resources( const fuse_host_resources *resources,
                           const fuse_host_callbacks *callbacks )
{
  host_preparation.active = 1;
  host_preparation.resources = *resources;
  if( callbacks ) host_preparation.callbacks = *callbacks;
}

void
fuse_host_end_resources( void )
{
  host_preparation = (struct host_preparation_state){ 0 };
}

void
fuse_engine_notify_diagnostic( fuse_diagnostic_level level,
                               const char *message )
{
  const fuse_host_callbacks *cb = &host_preparation.callbacks;
  if( cb->diagnostic ) cb->diagnostic( cb->diagnostic_context, level, message );
}

void
fuse_engine_notify_machine_reset( libspectrum_dword processor_speed,
                                  libspectrum_dword tstates_per_frame )
{
  const fuse_host_callbacks *cb = &host_preparation.callbacks;
  if( cb->machine_reset )
    cb->machine_reset( cb->machine_reset_context, processor_speed,
                       tstates_per_frame );
}

int
fuse_host_resources_active( void )
{
  return host_preparation.active;
}

int
fuse_host_acquire_rom( const char *name, fuse_host_rom *rom )
{
  memset( rom, 0, sizeof( *rom ) );
  return host_preparation.resources.acquire_rom(
    host_preparation.resources.context, name, rom );
}
