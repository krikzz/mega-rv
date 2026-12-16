#pragma once
#include "rv/build_api.h"
#include "rv/fixed.h"
#include <ctype.h>
#include "dukenukem3d-master/source/GAMEDEFS.H"
#include "dukenukem3d-master/source/FUNCTION.H"
#include "dukenukem3d-master/source/SOUNDEFS.H"
#include "dukenukem3d-master/source/TYPES.H"
#include "dukenukem3d-master/source/KEYBOARD.H"
#include "dukenukem3d-master/source/CONTROL.H"
#include "dukenukem3d-master/source/FX_MAN.H"
#include "dukenukem3d-master/source/CONFIG.H"
#include "dukenukem3d-master/source/SOUNDS.H"
#include "dukenukem3d-master/source/SNDCARDS.H"
extern long lastvisinc;

#define FP_OFF(p) ((long)(uintptr_t)(p))
#define clearbufbyte(d,n,v) clearbufbyte((uintptr_t)(d),n,v)
#define copybufbyte(s,d,n) copybufbyte((uintptr_t)(s),(uintptr_t)(d),n)
#define clearbuf(d,n,v) clearbuf((uintptr_t)(d),n,v)
#define copybuf(s,d,n) copybuf((uintptr_t)(s),(uintptr_t)(d),n)
#define swaplong(a,b) swaplong((uintptr_t)(a),(uintptr_t)(b))
#define swapshort(a,b) swapshort((uintptr_t)(a),(uintptr_t)(b))
#define swapchar(a,b) swapchar((uintptr_t)(a),(uintptr_t)(b))
void MUSIC_Pause(void);
void MUSIC_Continue(void);
int FindDistance2D(int,int);
int FindDistance3D(int,int,int);
void pollVoices(void);
#define allocache(a,n,l) allocache((long *)(a),n,(char *)(l))
