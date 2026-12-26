// Made by make_fsr3.py out of AMD's shaders (MIT, see LICENSE.txt beside this folder): do not edit.
#pragma once
#include <stdint.h>
// AMD can unpack packed shaders with miniz. Ours are not packed, so this only says no
typedef unsigned char mz_uint8; typedef unsigned long mz_ulong; enum { MZ_OK = 0 }; static inline int mz_uncompress(unsigned char*, mz_ulong*, const unsigned char*, mz_ulong) { return -1; }
