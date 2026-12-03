/**
* @file   systick.h
*
* @brief  Prototypes for SysTick control functions
*
* @date   20 Oct 2019
*
* @author Benjamin Huang <zemingbh@andrew.cmu.edu>
*/

#ifndef _SYSTICK_H_
#define _SYSTICK_H_

#include <unistd.h>

/** @brief  The processor frequency (16MHz) */
#define BASE_FREQ 16000000

void systick_init(void);

uint32_t systick_get_sys_time();

void systick_stop_scheduler();

void systick_delay(uint32_t ticks);

uint32_t systick_get_ticks();

void systick_start_scheduler(uint32_t frequency);

void systick_c_handler();

void scheduler_tick(void);

#endif /* _SYSTICK_H_ */
