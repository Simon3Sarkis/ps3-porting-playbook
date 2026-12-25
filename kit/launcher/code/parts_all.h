// All parts of the translated code as one table, for the side that is linked with it: tmx_code.dll (module.cpp), or the program itself without TMX_SPLIT (parts.cpp)
#pragma once
#include "parts.h"
namespace tmx {
#define TABLES_ extern const CodeEntry kCode[]; extern const u32 kCodeCount, kText, kTextEnd, kEntry; extern const ImportEntry kImports[]; extern const u32 kImportCount;
#define TABLES(space) namespace space { TABLES_ }
TABLES_
#include "parts.inc"
#undef TABLES
#undef TABLES_
#if TMX_PROGRAMS > 1
extern const u32 kSpuOf[];                                            // generated/spu/spu_programs.cpp
static const u32* spu_of_all() { return kSpuOf; }
#else
static const u32* spu_of_all() { return nullptr; }
#endif
struct AllParts { const Part* part; u32 count, programs; };
static AllParts all_parts() {
#define PART_(space, name, first) { space::kCode, space::kCodeCount, space::kText, space::kTextEnd, space::kEntry, space::kImports, space::kImportCount, first, name },
#define PROGRAM(space, name) PART_(space, name, 0)
#define LIBRARY(space, name, first) PART_(space, name, first)
    static const Part all[] = {
#include "parts.inc"
    }; return { all, sizeof all / sizeof *all, TMX_PROGRAMS };
#undef PROGRAM
#undef LIBRARY
#undef PART_
}
}
