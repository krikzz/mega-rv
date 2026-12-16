#pragma once
#include <stddef.h>
#include <stdint.h>

// Called on the emergency stack. Append context like snprintf, without heap or I/O.
typedef int (*crash_context_fn)(char *out, size_t capacity);
void platform_init(const char *title, crash_context_fn context);
_Noreturn void platform_error(const char *reason, unsigned caller);
_Noreturn void platform_exit(void);
void boot_write(const unsigned char *text, unsigned length);
void boot_finish(void);
int platform_file_active(void);
int platform_file_attach(int write_mode, uint32_t size);
#ifdef BOOT_TRACE
void debug_line(const char *s);
void debug_check_video(void);
#endif

// Bit indices in the 12-bit Mega Drive controller word.
enum { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_B, PAD_C, PAD_A, PAD_START,
       PAD_Z, PAD_Y, PAD_X, PAD_MODE, PAD_COUNT };
unsigned boot_pad(void);
unsigned input_read(void);

// PSRAM banks for assets and application allocations. The heap is separate.
#define PLATFORM_ASSET_SIZE 0x410000u
uint8_t *platform_assets(void);
uint8_t *platform_arena(int *bytes);

// Indexed 320x200 surface. Hardware reads the central 288x192 pixels.
enum { VIDEO_WIDTH=320, VIDEO_HEIGHT=200 };
uint8_t *video_framebuffer(void);
void video_set_palette(const uint8_t *rgb);
void video_present(const uint8_t *pixels);
uint8_t video_counter(void);
// Atomic snapshot: 7-bit completed VRAM flips, 13-bit milliseconds, 12-bit pad.
uint32_t video_status(void);

// Unsigned 8-bit PCM, 16 KiB per channel, gain 0..15.
#ifdef MEGA_OPL2
enum { PCM_CHANNELS=8 };
#else
enum { PCM_CHANNELS=3 };
#endif
int pcm_play(const uint8_t *samples, unsigned length, int volume);
int pcm_playing(int handle);
// Reader in units of 8 KiB, modulo four. Negative when stopped.
int pcm_cursor(int handle);
void pcm_append(int handle,unsigned end,const uint8_t *samples,unsigned count);
void pcm_stop(int handle);
void pcm_volume(int handle,int volume);
void music_volume(int volume);
void mixer_volume(uint8_t fx,uint8_t music);
void music_pause(void);
void music_resume(void);
void music_stop(void);
void music_start(int loop);
#ifdef MEGA_OPL2
void opl_write(unsigned addr,unsigned data);
void opl_delay(unsigned ticks);
unsigned opl_pending(void);
#else
volatile uint16_t *music_sequence(void);
#endif
