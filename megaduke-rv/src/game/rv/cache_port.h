#pragma once
#include "rv/fixed.h"
#include <stdio.h>
#define FP_OFF(p) ((uintptr_t)(p))
#define copybufbyte(s,d,n) memmove((d),(s),(n))
void build_fatal(const char *);
int build_read(unsigned,void *,unsigned);
int reportandexit(char *);
int compress(char *,long,char *);
int uncompress(char *,long,char *);
