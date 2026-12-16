#pragma once

// A, B, C, X, Y, Z, Mode. Start and menu controls are fixed.
enum { ACTION_USE, ACTION_FIRE, ACTION_NEXT, ACTION_RUN, ACTION_STRAFE,
       ACTION_PREV, ACTION_MAP, ACTION_COUNT };
extern unsigned char pad_action[ACTION_COUNT];
extern int pad_run;

static inline void pad_defaults(void)
{
    for (int i=0;i<ACTION_COUNT;i++) pad_action[i]=i;
}
