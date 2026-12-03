#ifndef SIMTOOLS_TPC_READ_H
#define SIMTOOLS_TPC_READ_H
#include "tape_convert.h"

enum tpc_layout { TPC_AUTO, TPC_PADDED, TPC_PACKED };
int tpc_to_simh(const char *name, FILE *in, FILE *out, size_t layout);
#endif
