/* host-operations-edsk-export.c: current-track EDSK export tests
   Copyright (c) 2026 Fredrick Meunier

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License along
   with this program; if not, write to the Free Software Foundation, Inc.,
   51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/
#include "host-operations.h"
#include "bitmap.h"
#include "peripherals/disk/upd_fdc.h"

enum edsk_fixture_kind {
  EDSK_CLASSIC, EDSK_POSITIONS, EDSK_WEAK, EDSK_GAP, EDSK_MANY, EDSK_LARGE,
  EDSK_FM, EDSK_HD, EDSK_MISSING, EDSK_BAD_ID, EDSK_WRAP,
  EDSK_ID_WRAP, EDSK_LARGE_6_7, EDSK_FULL_32K, EDSK_FULL_32K_255,
  EDSK_FULL_32K_GAP, EDSK_FULL_32K_FM
};

/* Independent synthetic records, not redistributed third-party disk images.
   Optional downloaded specification examples are tested separately below. */
static libspectrum_byte *
edsk_fixture( enum edsk_fixture_kind kind, size_t *length )
{
  int full = kind >= EDSK_FULL_32K;
  int count = kind == EDSK_MANY ? 32 : kind == EDSK_CLASSIC ? 9 : full ? 1 : 2;
  int nominal = full ? 32768 :
    kind == EDSK_WRAP || kind == EDSK_CLASSIC ? 512 : 128;
  int mode = kind == EDSK_FM || kind == EDSK_FULL_32K_FM ? 1 : 2;
  int positioned = kind != EDSK_CLASSIC && kind != EDSK_MANY && !full;
  int i, j, stored[32], code[32], position[32], track_size, header_size;
  libspectrum_byte *image, *header, *data, *table;

  header_size = ( 24 + 8 * count + 255 ) & ~255;
  track_size = header_size;
  for( i = 0; i < count; i++ ) {
    stored[i] = nominal;
    code[i] = nominal == 512 ? 2 : 0;
    position[i] = 100 + 1700 * i;
    if( kind == EDSK_WEAK && !i ) stored[i] *= 2;
    if( ( kind == EDSK_GAP || kind == EDSK_FULL_32K_GAP ) && !i ) stored[i] += 7;
    if( kind == EDSK_LARGE ) code[i] = i ? 255 : 8;
    if( kind == EDSK_LARGE_6_7 ) code[i] = i ? 7 : 6;
    if( kind == EDSK_ID_WRAP && i ) position[i] = 6248;
    if( kind == EDSK_FM ) position[i] = 100 + 1300 * i;
    if( kind == EDSK_MISSING && !i ) stored[i] = 0;
    if( kind == EDSK_WRAP ) {
      position[i] = i ? 6000 : 400;
      if( i ) stored[i] *= 2;
    }
    if( full ) code[i] = kind == EDSK_FULL_32K_255 ? 255 : 8;
    track_size += stored[i];
  }
  track_size = ( track_size + 255 ) & ~255;
  *length = 256 + track_size + ( positioned ? 17 + 2 * count : 0 );
  image = libspectrum_new0( libspectrum_byte, *length );
  memcpy( image, "EXTENDED CPC DSK File\r\nDisk-Info\r\n", 34 );
  image[0x30] = image[0x31] = 1;
  image[0x34] = track_size / 256;
  header = image + 256;
  memcpy( header, "Track-Info\r\n", 12 );
  header[0x13] = mode;
  header[0x15] = count;
  header[0x17] = 0xe5;
  data = header + header_size;
  for( i = 0; i < count; i++ ) {
    libspectrum_byte *entry = header + 24 + 8 * i;
    entry[2] = i + 1; entry[3] = code[i];
    entry[5] = kind != EDSK_CLASSIC && ( i & 1 ) ? 0x40 : 0;
    entry[6] = stored[i] & 0xff; entry[7] = stored[i] >> 8;
    memset( data, 0x31 + i, stored[i] );
    if( ( kind == EDSK_WEAK && !i ) || ( kind == EDSK_WRAP && i ) ) {
      /* Disjoint evidence, including a wrapped weak byte in the last field. */
      data[nominal + 7] ^= 0xff;
      data[nominal + nominal - 1] ^= 0xff;
      entry[4] = 0x20; entry[5] |= 0x20;
    }
    if( ( kind == EDSK_GAP || kind == EDSK_FULL_32K_GAP ) && !i ) {
      data[nominal] = 0x12; data[nominal + 1] = 0x34;
      memcpy( data + nominal + 2, "HELLO", 5 );
      entry[4] = entry[5] = 0x20;
    }
    if( kind == EDSK_MISSING && !i ) entry[5] = 1;
    if( kind == EDSK_BAD_ID && !i ) entry[4] = 0x20;
    data += stored[i];
  }
  if( positioned ) {
    table = image + 256 + track_size;
    memcpy( table, "Offset-Info\r\n", 14 );
    j = kind == EDSK_HD ? 12500 : mode == 1 ? 3125 : 6250;
    table[15] = j & 0xff; table[16] = j >> 8;
    for( i = 0; i < count; i++ ) {
      table[17 + 2 * i] = position[i] & 0xff;
      table[18 + 2 * i] = position[i] >> 8;
    }
  }
  return image;
}

static void
edsk_same_tracks( const disk_t *source, const disk_t *decoded )
{
  disk_t a = *source, b = *decoded, *x = &a, *y = &b;
  int track;
  assert( a.sides == b.sides && a.cylinders == b.cylinders );
  assert( ( a.density == DISK_HD ) == ( b.density == DISK_HD ) );
  for( track = 0; track < a.sides * a.cylinders; track++ ) {
    DISK_SET_TRACK_IDX( x, track ); DISK_SET_TRACK_IDX( y, track );
    assert( a.c_bpt == b.c_bpt );
    assert( !memcmp( a.track, b.track, a.c_bpt + 3 * DISK_CLEN( a.c_bpt ) ) );
    if( a.sector_data || b.sector_data ) {
      int start, offset;
      for( start = 0; start < a.c_bpt; start++ ) {
        libspectrum_byte av, bv;
        int ah, bh;
        for( offset = 0; offset <= 65535; offset++ ) {
          ah = disk_read_sector_data( &a, start, offset, &av );
          bh = disk_read_sector_data( &b, start, offset, &bv );
          assert( ah == bh );
          if( !ah ) break;
          assert( av == bv );
        }
      }
    }
  }
}

static libspectrum_byte *
edsk_round_trip( disk_t *disk, size_t *length )
{
  disk_t before, decoded = { 0 };
  libspectrum_byte *output = NULL, *original;
  size_t size = disk->sides * disk->cylinders * disk->tlen, end = 256;
  int track;

  memcpy( &before, disk, sizeof( before ) );
  original = libspectrum_new( libspectrum_byte, size );
  memcpy( original, disk->data, size );
  {
    int error = disk_export_buffer( disk, DISK_ECPC, &output, length );
    if( error ) fprintf( stderr, "EDSK export failed: %s: %s\n",
      disk->filename ? disk->filename : "generated fixture", disk_strerror( error ) );
    assert( error == DISK_OK );
  }
  assert( !memcmp( disk, &before, sizeof( before ) ) );
  assert( !memcmp( original, disk->data, size ) );
  libspectrum_free( original );
  assert( !memcmp( output, "EXTENDED", 8 ) );
  for( track = 0; track < disk->sides * disk->cylinders; track++ )
    end += output[0x34 + track] * 256;
  assert( end + 15 <= *length );
  assert( !memcmp( output + end, "Offset-Info\r\n\0", 15 ) );
  decoded.flag = disk->flag;
  assert( disk_read_buffer( &decoded, output, *length,
                            LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
  edsk_same_tracks( disk, &decoded );
  disk_close( &decoded );
  return output;
}

static void
edsk_check_auto_save( disk_t *disk, int classic )
{
  utils_file file;
  disk_t decoded = { 0 };
  libspectrum_id_t format;
  disk->type = DISK_TYPE_NONE; /* Same selection path as Save/Save As. */
  assert( disk_write( disk, "auto-save.dsk" ) == DISK_OK );
  assert( !utils_read_file( "auto-save.dsk", &file ) );
  if( memcmp( file.buffer, classic ? "MV - CPC" : "EXTENDED", 8 ) )
    fprintf( stderr, "save format: wanted classic=%d, got %.8s\n", classic, file.buffer );
  assert( !memcmp( file.buffer, classic ? "MV - CPC" : "EXTENDED", 8 ) );
  format = classic ? LIBSPECTRUM_ID_DISK_CPC : LIBSPECTRUM_ID_DISK_ECPC;
  decoded.flag = disk->flag;
  assert( disk_read_buffer( &decoded, file.buffer, file.length, format ) == DISK_OK );
  edsk_same_tracks( disk, &decoded );
  utils_close_file( &file ); disk_close( &decoded );
  assert( !remove( "auto-save.dsk" ) );
}

static void
edsk_check_large_save_merge( void )
{
  disk_t a = { 0 }, b = { 0 }, merged = { 0 }, decoded = { 0 };
  libspectrum_byte *image, *output;
  size_t length, output_length;
  utils_file file;
  disk_type_t type;
  disk_t blank = { 0 };

  assert( disk_new( &blank, 1, 40, DISK_DD, DISK_UDI ) == DISK_OK );
  edsk_check_auto_save( &blank, 0 ); disk_close( &blank );
  image = edsk_fixture( EDSK_FULL_32K, &length );
  a.flag = b.flag = merged.flag = decoded.flag = DISK_FLAG_PLUS3_CPC;
  assert( disk_read_buffer( &a, image, length, LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
  memset( image + 512, 0x42, 32768 );
  assert( disk_read_buffer( &b, image, length, LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
  libspectrum_free( image );
  assert( disk_write( &a, "large-save.dsk" ) == DISK_OK );
  assert( !utils_read_file( "large-save.dsk", &file ) );
  assert( disk_read_buffer( &decoded, file.buffer, file.length,
                            LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
  utils_close_file( &file );
  edsk_same_tracks( &a, &decoded ); disk_close( &decoded );
  assert( !remove( "large-save.dsk" ) );
  assert( !utils_write_file( "large-preserve.udi", (const unsigned char *)"keep", 4 ) );
  type = a.type; a.type = DISK_UDI;
  assert( disk_write( &a, "large-preserve.udi" ) == DISK_GEOM ); a.type = type;
  assert( !utils_read_file( "large-preserve.udi", &file ) );
  assert( file.length == 4 && !memcmp( file.buffer, "keep", 4 ) );
  utils_close_file( &file ); assert( !remove( "large-preserve.udi" ) );
  assert( disk_merge_sides( &merged, &a, &b, -1 ) == DISK_OK );
  output = edsk_round_trip( &merged, &output_length );
  libspectrum_free( output ); disk_close( &merged );
}

static void
edsk_check_unrepresentable( void )
{
  int test;
  for( test = 0; test < 10; test++ ) {
    disk_t disk = { 0 }, before;
    libspectrum_byte *image, *output = NULL, *original;
    size_t length, output_length = 0, size;
    image = edsk_fixture( EDSK_POSITIONS, &length );
    disk.flag = DISK_FLAG_PLUS3_CPC;
    assert( disk_read_buffer( &disk, image, length, LIBSPECTRUM_ID_DISK_ECPC ) == DISK_OK );
    libspectrum_free( image );
    switch( test ) {
    case 0: disk.track[0] = 0xfc; bitmap_set( disk.clocks, 0 ); break; /* index mark */
    case 1: disk.track[110] = 0x55; break;               /* non-standard gap2 */
    case 2: disk.track[90] = 1; break;                   /* malformed ID sync */
    case 3: bitmap_reset( disk.clocks, 98 ); break;      /* missing A1 clock */
    case 4: disk.track[105] ^= 0x40; break;              /* unencodable ID CRC */
    case 5: bitmap_set( disk.clocks, 150 ); break;       /* clock in payload */
    case 6: bitmap_set( disk.weak, 0 ); break;           /* weak gap */
    case 7: bitmap_set( disk.fm, 0 ); break;             /* mixed encoding */
    case 8: bitmap_set( disk.clocks, disk.c_bpt ); break;/* noncanonical map tail */
    case 9: disk.data[0] = disk.data[1] = 0; break;      /* invalid physical size */
    }
    memcpy( &before, &disk, sizeof( before ) );
    size = disk.tlen * disk.sides * disk.cylinders;
    original = libspectrum_new( libspectrum_byte, size );
    memcpy( original, disk.data, size );
    {
      int error = disk_export_buffer( &disk, DISK_ECPC, &output, &output_length );
      if( error != DISK_GEOM ) fprintf( stderr, "unrepresentable case %d: %d\n", test, error );
      assert( error == DISK_GEOM );
    }
    assert( !output && !output_length && !memcmp( &disk, &before, sizeof( disk ) ) );
    assert( !memcmp( original, disk.data, size ) );
    libspectrum_free( original ); disk_close( &disk );
  }
}

static void
edsk_check_generated( void )
{
  enum edsk_fixture_kind kind;
  for( kind = EDSK_CLASSIC; kind <= EDSK_FULL_32K_FM; kind++ ) {
    disk_t disk = { 0 }, before;
    libspectrum_byte *image, *output;
    size_t length, output_length;
    int error, start, j;

    image = edsk_fixture( kind, &length );
    disk.flag = DISK_FLAG_PLUS3_CPC;
    error = disk_read_buffer( &disk, image, length, LIBSPECTRUM_ID_DISK_ECPC );
    libspectrum_free( image );
    assert( error == DISK_OK );
    disk.dirty = disk.wrprot = 1; disk.i = 37;
    disk.filename = utils_safe_strdup( "deleted-source.dsk" );
    if( kind == EDSK_WEAK || kind == EDSK_WRAP ) {
      start = kind == EDSK_WEAK ? 145 : 6045;
      for( j = 0; j < ( kind == EDSK_WEAK ? 128 : 512 ); j++ )
        assert( !!bitmap_test( disk.weak, ( start + j ) % disk.c_bpt ) ==
                ( j == 7 || j == ( kind == EDSK_WEAK ? 127 : 511 ) ) );
    }
    if( kind == EDSK_GAP ) {
      assert( disk.track[145 + 128] == 0x12 );
      assert( !memcmp( disk.track + 145 + 130, "HELLO", 5 ) );
    }
    if( kind == EDSK_POSITIONS ) disk.track[0] = 0x5a; /* literal gap across index */
    if( kind == EDSK_MANY ) assert( disk.c_bpt == 6250 );
    if( kind >= EDSK_FULL_32K ) {
      assert( disk.sector_data &&
              disk.c_bpt == ( kind == EDSK_FULL_32K_FM ? 3125 : 6250 ) );
      assert( disk_export_buffer( &disk, DISK_UDI, &output, &output_length ) == DISK_GEOM );
    }
    output = edsk_round_trip( &disk, &output_length );
    assert( output[256 + 18] == ( kind == EDSK_HD ? 2 : 1 ) );
    assert( output[256 + 19] ==
            ( kind == EDSK_FM || kind == EDSK_FULL_32K_FM ? 1 : 2 ) );
    if( kind == EDSK_MANY )
      assert( output[256 + 21] == 32 && output[256 + 22] == 3 );
    if( kind == EDSK_LARGE_6_7 )
      assert( output[256 + 27] == 6 && output[256 + 35] == 7 );
    if( kind == EDSK_LARGE ) {
      assert( output[256 + 27] == 8 && output[256 + 35] == 255 );
      assert( utils_read_le16( output + 256 + 30 ) < 32768 );
    }
    libspectrum_free( output );
    edsk_check_auto_save( &disk, kind == EDSK_CLASSIC );
    if( kind == EDSK_WEAK ) {
      /* EDSK cannot combine copies and literal gap bytes in one record.
         Never flatten that state or substitute unchanged source bytes. */
      disk.track[145 + 130] = 0x5a;
      memcpy( &before, &disk, sizeof( before ) );
      output = NULL; output_length = 0;
      assert( disk_export_buffer( &disk, DISK_ECPC, &output,
                                   &output_length ) == DISK_GEOM );
      assert( !output && !output_length && !memcmp( &disk, &before, sizeof( disk ) ) );
    }
    disk_close( &disk );
  }
}

static void
edsk_check_manifest( void )
{
  const char *manifest = getenv( "FUSE_TEST_EDSK_MANIFEST" );
  char path[PATH_MAX];
  FILE *list;
  unsigned int accepted = 0, rejected = 0;

  if( !manifest ) return;
  list = fopen( manifest, "r" ); assert( list );
  while( fgets( path, sizeof( path ), list ) ) {
    utils_file file;
    disk_t disk = { 0 };
    libspectrum_id_t format;
    libspectrum_byte *output;
    size_t length, size = strlen( path );
    int error;
    assert( size && path[size - 1] == '\n' );
    path[size - 1] = 0;
    assert( !utils_read_file( path, &file ) );
    format = file.length >= 8 && !memcmp( file.buffer, "EXTENDED", 8 ) ?
      LIBSPECTRUM_ID_DISK_ECPC : LIBSPECTRUM_ID_DISK_CPC;
    disk.flag = DISK_FLAG_PLUS3_CPC;
    error = disk_read_buffer( &disk, file.buffer, file.length, format );
    if( error ) {
      fprintf( stderr, "EDSK manifest read rejected: %s: %s\n",
               path, disk_strerror( error ) );
      rejected++;
      utils_close_file( &file ); disk_close( &disk );
      continue;
    }
    utils_close_file( &file );
    disk.filename = utils_safe_strdup( path );
    output = edsk_round_trip( &disk, &length );
    libspectrum_free( output ); disk_close( &disk );
    accepted++;
  }
  assert( !ferror( list ) && !fclose( list ) && accepted + rejected );
  printf( "EDSK manifest: %u exact codec round trips; %u read rejections\n",
          accepted, rejected );
}

void
check_edsk_examples( void )
{
  static const char *names[] = {
    "copies.dsk", "32k.dsk", "32sectors.dsk", "gap3.dsk", "offsets.dsk"
  };
  const char *directory = getenv( "FUSE_TEST_EDSK_EXAMPLES" );
  const char *destination = getenv( "FUSE_TEST_EDSK_OUTPUT" );
  size_t i;

  edsk_check_generated();
  edsk_check_unrepresentable();
  edsk_check_large_save_merge();
  edsk_check_manifest();
  if( !directory ) return;
  for( i = 0; i < sizeof( names ) / sizeof( names[0] ); i++ ) {
    char path[PATH_MAX];
    utils_file file;
    disk_t disk = { 0 };
    libspectrum_byte *output;
    size_t length;
    int error;
    assert( snprintf( path, sizeof( path ), "%s/%s", directory, names[i] ) < sizeof( path ) );
    assert( !utils_read_file( path, &file ) );
    disk.flag = DISK_FLAG_PLUS3_CPC;
    error = disk_read_buffer( &disk, file.buffer, file.length, LIBSPECTRUM_ID_DISK_ECPC );
    utils_close_file( &file );
    {
      assert( error == DISK_OK );
      output = edsk_round_trip( &disk, &length );
      if( destination ) {
        assert( snprintf( path, sizeof( path ), "%s/%s", destination, names[i] ) < sizeof( path ) );
        assert( !utils_write_file( path, output, length ) );
      }
      printf( "%s: exact track/maps/read-stream round trip (%lu bytes)\n",
              names[i], (unsigned long)length );
      libspectrum_free( output );
    }
    disk_close( &disk );
  }
}
