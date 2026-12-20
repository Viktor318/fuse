/* nemoide.c: Nemo IDE interface routines
   Copyright (c) 2026 Vic Chwe
   based on simpleide.c
   Copyright (c) 2003-2021 Garry Lancaster, Philip Kendall, Fredrick Meunier
   Copyright (c) 2016 Sergio Baldoví
   Copyright (c) 2015 Stuart Brady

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

   E-mail: Philip Kendall <philip-fuse@shadowmagic.org.uk>

*/

#include "config.h"

#include "libspectrum.h"

#include "ide.h"
#include "infrastructure/startup_manager.h"
#include "module.h"
#include "periph.h"
#include "settings.h"
#include "nemoide.h"
#include "ui/ui.h"

/* Private function prototypes */

static libspectrum_byte nemoide_status( libspectrum_word port, libspectrum_byte *attached );
static void nemoide_ctrl( libspectrum_word port, libspectrum_byte data );
static libspectrum_byte nemoide_read( libspectrum_word port, libspectrum_byte *attached );
static void nemoide_write( libspectrum_word port, libspectrum_byte data );

/* Data */

static const periph_port_t nemoide_ports[] = {
  /* RRR1000D */
  { 0x001e, 0x0010, nemoide_read, nemoide_write },
  { 0x00ff, 0x00c8, nemoide_status, nemoide_ctrl },
  { 0, 0, NULL, NULL }
};

static const periph_t nemoide_periph = {
  /* .option = */ &settings_current.nemoide_active,
  /* .ports = */ nemoide_ports,
  /* .hard_reset = */ 1,
  /* .activate = */ NULL,
  /* .bus = */ PERIPH_BUS_ZXBUS,
};

static libspectrum_ide_channel *nemoide_idechn;

static void nemoide_snapshot_enabled( libspectrum_snap *snap );
static void nemoide_to_snapshot( libspectrum_snap *snap );

static module_info_t nemoide_module_info = {

  /* .reset = */ nemoide_reset,
  /* .romcs = */ NULL,
  /* .snapshot_enabled = */ nemoide_snapshot_enabled,
  /* .snapshot_from = */ NULL,
  /* .snapshot_to = */ nemoide_to_snapshot,

};

static void
nemoide_snapshot_enabled( libspectrum_snap *snap )
{
  if( libspectrum_snap_nemoide_active( snap ) )
    settings_current.nemoide_active = 1;
}

static void
nemoide_to_snapshot( libspectrum_snap *snap )
{
  if( periph_is_active( PERIPH_TYPE_NEMOIDE ) )
    libspectrum_snap_set_nemoide_active( snap, 1 );
}

/* Software Reset state is persistent until 0 is written to SRST bit.
   Media change re-sets it (although it's not actually possible to hot
   swap IDE drives). Hard reset (powercycle) re-sets it. */
static int srst;

/* Housekeeping functions */

static int attached[2];

int
nemoide_backing_attached( libspectrum_ide_unit unit )
{
  return ( unit == LIBSPECTRUM_IDE_MASTER || unit == LIBSPECTRUM_IDE_SLAVE ) && attached[unit];
}

int
nemoide_dirty( libspectrum_ide_unit unit )
{
  return attached[unit] && libspectrum_ide_dirty( nemoide_idechn, unit );
}

static int
nemoide_init( void *context )
{
  int error;

  nemoide_idechn = libspectrum_ide_alloc( LIBSPECTRUM_IDE_DATA16_DATA2 );

  error = ide_init( nemoide_idechn,
		    settings_current.nemoide_master_file,
		    UI_MENU_ITEM_MEDIA_IDE_NEMO_MASTER_EJECT,
		    settings_current.nemoide_slave_file,
		    UI_MENU_ITEM_MEDIA_IDE_NEMO_SLAVE_EJECT, attached );
  if( error ) {
    libspectrum_ide_free( nemoide_idechn );
    nemoide_idechn = NULL;
    attached[0] = attached[1] = 0;
    return error;
  }

  module_register( &nemoide_module_info );
  periph_register( PERIPH_TYPE_NEMOIDE, &nemoide_periph );

  return 0;
}

static void
nemoide_end( void )
{
  libspectrum_ide_free( nemoide_idechn );
  attached[0] = attached[1] = 0;
}

void
nemoide_register_startup( void )
{
  startup_manager_module dependencies[] = {
    STARTUP_MANAGER_MODULE_DISPLAY,
    STARTUP_MANAGER_MODULE_SETUID
  };
  startup_manager_register( STARTUP_MANAGER_MODULE_NEMOIDE, dependencies,
                            ARRAY_SIZE( dependencies ), nemoide_init, NULL,
                            nemoide_end );
}

void
nemoide_reset( int hard_reset )
{
  if( hard_reset )
    srst = 0;

  libspectrum_ide_reset( nemoide_idechn );
}

static void
nemoide_media_changed( void )
{
  srst = 0; /* clear any ongoing soft reset state */
  nemoide_reset( 0 );
}

int
nemoide_insert( const char *filename, libspectrum_ide_unit unit )
{
  int error;

  error = ide_master_slave_insert(
    nemoide_idechn, unit, filename,
    &settings_current.nemoide_master_file,
    UI_MENU_ITEM_MEDIA_IDE_NEMO_MASTER_EJECT,
    &settings_current.nemoide_slave_file,
    UI_MENU_ITEM_MEDIA_IDE_NEMO_SLAVE_EJECT, attached );
  if( error ) return error;

  nemoide_media_changed();

  return 0;
}

int
nemoide_commit( libspectrum_ide_unit unit )
{
  int error;

  error = libspectrum_ide_commit( nemoide_idechn, unit );

  return error;
}

static int
nemoide_eject_choice( libspectrum_ide_unit unit,
                        const ui_confirm_save_t *choice )
{
  int error;

  error = ide_master_slave_eject(
    nemoide_idechn, unit,
    &settings_current.nemoide_master_file,
    UI_MENU_ITEM_MEDIA_IDE_NEMO_MASTER_EJECT,
    &settings_current.nemoide_slave_file,
    UI_MENU_ITEM_MEDIA_IDE_NEMO_SLAVE_EJECT, attached, choice );
  if( error ) return error;

  nemoide_media_changed();

  return 0;
}

int
nemoide_eject( libspectrum_ide_unit unit )
{
  return nemoide_eject_choice( unit, NULL );
}

int
nemoide_eject_authorized( libspectrum_ide_unit unit, int save )
{
  ui_confirm_save_t choice =
    save ? UI_CONFIRM_SAVE_SAVE : UI_CONFIRM_SAVE_DONTSAVE;
  return nemoide_eject_choice( unit, &choice );
}

/* Port read/writes */

#ifdef DEBUG
static const char *
ide_reg_as_string( libspectrum_ide_register idereg )
{
  switch( idereg ) {
    case LIBSPECTRUM_IDE_REGISTER_DATA:
      return "DATA";
    case LIBSPECTRUM_IDE_REGISTER_ERROR_FEATURE:
      return "ERROR_FEATURE";
    case LIBSPECTRUM_IDE_REGISTER_SECTOR_COUNT:
      return "SECTOR_COUNT";
    case LIBSPECTRUM_IDE_REGISTER_SECTOR:
      return "SECTOR";
    case LIBSPECTRUM_IDE_REGISTER_CYLINDER_LOW:
      return "CYLINDER_LOW";
    case LIBSPECTRUM_IDE_REGISTER_CYLINDER_HIGH:
      return "CYLINDER_HIGH";
    case LIBSPECTRUM_IDE_REGISTER_HEAD_DRIVE:
      return "HEAD_DRIVE";
    case LIBSPECTRUM_IDE_REGISTER_COMMAND_STATUS:
      return "COMMAND_STATUS";
    case LIBSPECTRUM_IDE_REGISTER_DATA2:
      return "DATA2";
    default:
      return "unknown";
  }
}
#endif /* DEBUG */

static libspectrum_byte
nemoide_status( libspectrum_word port GCC_UNUSED, libspectrum_byte *attached )
{
  *attached = 0xff;

  if( srst )
    return 0xff;
  return libspectrum_ide_read( nemoide_idechn, LIBSPECTRUM_IDE_REGISTER_COMMAND_STATUS );
}

static void
nemoide_ctrl( libspectrum_word port GCC_UNUSED, libspectrum_byte data GCC_UNUSED)
{
  /* port 0x3F6: H0000Ri0  write: Device Control Register
   * H - HOB - High Order Byte (ATA-6+)
   * R - SRST - Software Reset (persists, write 0 to clear that state)
   * i - nIEN - Interrupt Enable (1 - disables IRQ asserts, 0 - enables interrupts)
   */
  srst = data & 0x04;
  if( srst )
    nemoide_reset( 0 );
}

static libspectrum_ide_register
port_to_ide_register( libspectrum_byte port )
{
  if( port & 0x01 )
    return LIBSPECTRUM_IDE_REGISTER_DATA2;
  return (port & 0xe0) >> 5;
}

static libspectrum_byte
nemoide_read( libspectrum_word port, libspectrum_byte *attached )
{
  libspectrum_ide_register idereg;

  *attached = 0xff;

  if( srst )
    return 0xff;

  idereg = port_to_ide_register( port );

  return libspectrum_ide_read( nemoide_idechn, idereg );
}

static void
nemoide_write( libspectrum_word port, libspectrum_byte data )
{
  libspectrum_ide_register idereg;

  if( srst )
    return;
  idereg = port_to_ide_register( port );

  libspectrum_ide_write( nemoide_idechn, idereg, data );
}
