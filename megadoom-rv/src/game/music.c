// Modified for Mega-RV (OPL2), 2026-12-16.
//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 2005-2014 Simon Howard
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
// Adapted for MegaDoom from Chocolate Doom src/i_oplmusic.c (DOOM 1.9).
// https://github.com/chocolate-doom/chocolate-doom/blob/master/src/i_oplmusic.c
// See COPYING.chocolate-doom.

// MUS to OPL2 register stream. GENMIDI is read from the active IWAD.
#include <stdint.h>
#include <string.h>
#include "platform.h"
#include "doomdef.h"
#include "i_sound.h"
#include "w_wad.h"

#include "dmx_tables.h"
#define VOICES 9
#include "z_zone.h"

typedef struct {
    byte program,velocity,volume,expression,bend,sustain;
} Channel;
typedef struct {
    const byte *patch;
    int pitch; // index in 1/32 semitones before channel bend
    byte channel,key,velocity,held,high,layer;
} Voice;
static Channel channels[16];
static Voice voices[VOICES];
static const byte *bank,*score,*pos,*end;
// Active voices in allocation order followed by the FIFO of free voices.
static byte order[VOICES];
static unsigned used;
static int looping;

static unsigned le16(const byte *p) {return p[0]+256u*p[1];}
static unsigned op(unsigned v) {
    static const byte offsets[]={0,1,2,8,9,10,16,17,18};
    return offsets[v];
}
static void release(unsigned index) {
    unsigned v=order[index];
    opl_write(0xb0+v,voices[v].high);
    voices[v].patch=NULL;
    for(unsigned i=index+1;i<VOICES;i++) order[i-1]=order[i];
    order[VOICES-1]=v;
    used--;
}
static void silence(void) {
    while(used) release(0);
}
static void tune(unsigned v) {
    Voice *a=&voices[v];
    int index=a->pitch+(channels[a->channel].bend>>1)-64;
    if(index<0) index=0;
    unsigned freq;
    if(index<284) freq=frequency_curve[index];
    else {
        unsigned n=index-284, octave=n/384;
        if(octave>7) octave=7;
        freq=frequency_curve[284+n%384] | (octave<<10);
    }
    opl_write(0xa0+v,freq);
    a->high=freq>>8;
    opl_write(0xb0+v,0x20|a->high);
}
static void bend_channel(unsigned ch,byte bend) {
    channels[ch].bend=bend;
    // DMX moves retuned voices to the end of the allocated list.
    byte moved[VOICES];
    unsigned keep=0,count=0;
    for(unsigned i=0;i<used;i++) {
        unsigned v=order[i];
        if(voices[v].channel==ch) {
            tune(v);
            moved[count++]=v;
        } else order[keep++]=v;
    }
    for(unsigned i=0;i<count;i++) order[keep+i]=moved[i];
}
static void levels(unsigned v) {
    Voice *a=&voices[v];
    const Channel *c=&channels[a->channel];
    const byte *p=a->patch;
    unsigned volume=(c->volume*c->expression+63)/127;
    unsigned car=63-((volume_mapping_table[a->velocity]*
                     (volume_mapping_table[volume]+1))>>8);
    unsigned mod=p[5]&63;
    // In additive mode both operators are audible. In FM mode the
    // modulator level controls timbre and must stay at the patch value.
    if((p[6]&1) && mod<car) mod=car;
    opl_write(0x40+op(v),(p[4]&192)|mod);
    opl_write(0x43+op(v),(p[11]&192)|car);
}
static void note_off(unsigned ch,unsigned key) {
    for(unsigned i=0;i<used;) {
        Voice *a=&voices[order[i]];
        if(a->channel==ch && a->key==key) {
            if(!channels[ch].sustain) {release(i); continue;}
            a->held=1;
        }
        i++;
    }
}
static void note_on(unsigned ch,unsigned key) {
    Channel *c=&channels[ch];
    if(ch==15 && (key<35 || key>81)) return;
    const byte *instrument=bank+36*(ch==15 ? 128+key-35 : c->program);
    unsigned flags=le16(instrument);
    if(used==VOICES) {
        unsigned victim=0;
        for(unsigned i=0;i<used;i++) {
            Voice *candidate=&voices[order[i]];
            if(candidate->layer || candidate->channel>=voices[order[victim]].channel)
                victim=i;
        }
        release(victim);
    }
    for(unsigned layer=0;layer<=((flags>>2)&1) && used<VOICES;layer++) {
        unsigned v=order[used++];
        const byte *p=instrument+4+16*layer;
        int n=(flags&1) ? instrument[3] : (ch==15 ? 60 : (int)key);
        if(!(flags&1)) n+=(int16_t)le16(p+14);
        while(n<0) n+=12;
        while(n>95) n-=12;
        voices[v]=(Voice){p,64+32*n+(layer ? instrument[2]/2-64 : 0),
                          ch,key,c->velocity,0,0,layer};
        for(unsigned i=0;i<2;i++) {
            unsigned off=op(v)+3*i;
            const byte *o=p+7*i;
            opl_write(0x20+off,o[0]); opl_write(0x60+off,o[1]);
            opl_write(0x80+off,o[2]); opl_write(0xe0+off,o[3]);
        }
        levels(v);
        opl_write(0xc0+v,p[6]&15); // feedback and connection, mono
        tune(v);
    }
}
static void control(unsigned ch,unsigned id,unsigned val) {
    Channel *c=&channels[ch];
    if(id==0) c->program=val;
    if(id==3) c->volume=val;
    if(id==4) return; // OPL2 has no panning
    if(id==5) c->expression=val;
    if(id==8) c->sustain=val>=64;
    if(id==14) {c->sustain=0; c->expression=127; c->bend=128;}
    for(unsigned i=0;i<used;) {
        unsigned v=order[i];
        Voice *a=&voices[v];
        if(a->channel!=ch) {i++; continue;}
        if(id==10 || id==11 || (a->held && !c->sustain)) {release(i); continue;}
        i++;
        if(id==3 || id==5 || id==14) levels(v);
        if(id==14) tune(v);
    }
}
static void rewind_music(void) {
    used=0;
    for(unsigned i=0;i<VOICES;i++) order[i]=i;
    for(unsigned i=0;i<16;i++) channels[i]=(Channel){0,100,100,127,128,0};
    pos=score;
}
static int event(void) {
    unsigned ev=*pos++,kind=(ev>>4)&7,ch=ev&15;
    Channel *c=&channels[ch];
    if(kind==6 || pos==end) return 0;
    unsigned param=*pos++,key=param&127;
    switch(kind) {
    case 0: note_off(ch,key); break;
    case 1:
        if(param&128) {if(pos==end) return 0; c->velocity=*pos++&127;}
        if(c->velocity) note_on(ch,key);
        else note_off(ch,key);
        break;
    case 2: bend_channel(ch,param); break;
    case 3: control(ch,param,0); break;
    case 4:
        if(pos==end) return 0;
        control(ch,param,*pos++&127);
        break;
    default: return 0;
    }
    if(ev&128) {
        unsigned ticks=0,b;
        do {
            if(pos==end || ticks>1023) return 0;
            b=*pos++; ticks=(ticks<<7)|(b&127);
        } while(b&128);
        if(ticks) opl_delay(ticks);
    }
    return 1;
}

// A single event produces at most 90 words. Keep enough free FIFO space
// for all affected voices, even for simultaneous controller changes.
void music_fill(void) {
    for(unsigned i=0;pos && i<256 && opl_pending()<640;i++) {
        if(pos>=end || !event()) {
            silence();
            if(looping) rewind_music();
            else pos=NULL;
        }
    }
}
void I_StopSong(int h) {music_stop(); pos=NULL;}
void I_UnRegisterSong(int h) {pos=score=NULL;}
int I_RegisterSong(void *data) {
    const byte *p=data;
    I_StopSong(0);
    int lump=W_CheckNumForName("GENMIDI");
    if(lump<0 || W_LumpLength(lump)<8+175*36 || memcmp(p,"MUS\x1a",4)) return 0;
    bank=W_CacheLumpNum(lump,PU_STATIC);
    if(memcmp(bank,"#OPL_II#",8)) return 0;
    bank+=8;
    score=p+le16(p+6);
    end=score+le16(p+4);
    return end>score;
}
void I_PlaySong(int h,int loop) {
    if(!h || !score) return;
    memset(voices,0,sizeof voices);
    looping=loop;
    rewind_music();
    opl_write(0x01,0x20); opl_write(0xbd,0);
    for(unsigned i=0;i<VOICES;i++) {
        opl_write(0xb0+i,0);
        opl_write(0x40+op(i),63); opl_write(0x43+op(i),63);
    }
    music_fill();
    music_start(0);
}
