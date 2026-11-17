#ifndef UI_DISPLAY_SELFTEST_H
#define UI_DISPLAY_SELFTEST_H

/* Runs forever in the UI task and drives the display directly over SPI1. */
_Noreturn void display_selftest_run(void);

#endif
