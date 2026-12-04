/**
 * @file   swi_stubs.S
 *
 * @brief  Stub functions for newlib and 349libc syscalls
 *
 * @date
 * @author
 */

.cpu cortex-m4
.syntax unified
.section .swi_stub, "ax"
.thumb

#include "../../kernel/include/svc_num.h"

// not a real syscall, crt0 is the entry point
.thumb_func
.global _start
_start:
  bkpt

// args are already in r0-r3, kernel puts the return val back in r0

.thumb_func
.global _sbrk
_sbrk:
  svc #SVC_SBRK
  bx lr

.thumb_func
.global _write
_write:
  svc #SVC_WRITE
  bx lr

.thumb_func
.global _close
_close:
  svc #SVC_CLOSE
  bx lr

.thumb_func
.global _fstat
_fstat:
  svc #SVC_FSTAT
  bx lr

.thumb_func
.global _isatty
_isatty:
  svc #SVC_ISATTY
  bx lr

.thumb_func
.global _lseek
_lseek:
  svc #SVC_LSEEK
  bx lr

.thumb_func
.global _read
_read:
  svc #SVC_READ
  bx lr

.thumb_func
.global _exit
_exit:
  svc #SVC_EXIT
  b _exit

.thumb_func
.global thread_init
thread_init:
  svc #SVC_THR_INIT
  bx lr

.thumb_func
.global thread_create
thread_create:
  svc #SVC_THR_CREATE
  bx lr

.thumb_func
.global thread_kill
thread_kill:
  svc #SVC_THR_KILL
  bx lr

.thumb_func
.global scheduler_start
scheduler_start:
  svc #SVC_SCHD_START
  bx lr

.thumb_func
.global mutex_init
mutex_init:
  svc #SVC_MUT_INIT
  bx lr

.thumb_func
.global mutex_lock
mutex_lock:
  svc #SVC_MUT_LOK
  bx lr

.thumb_func
.global mutex_unlock
mutex_unlock:
  svc #SVC_MUT_ULK
  bx lr

.thumb_func
.global wait_until_next_period
wait_until_next_period:
  svc #SVC_WAIT
  bx lr

.thumb_func
.global get_time
get_time:
  svc #SVC_TIME
  bx lr

.thumb_func
.global get_priority
get_priority:
  svc #SVC_PRIORITY
  bx lr

.thumb_func
.global thread_time
thread_time:
  svc #SVC_THR_TIME
  bx lr

.thumb_func
.global servo_enable
servo_enable:
  svc #SVC_SERVO_ENABLE
  bx lr

.thumb_func
.global servo_set
servo_set:
  svc #SVC_SERVO_SET
  bx lr

// new in lab 5
.thumb_func
.global register_encoder_callback
register_encoder_callback:
  svc #SVC_REG_ENC_CALLBACK
  bx lr

.thumb_func
.global motor_set
motor_set:
  svc #SVC_SET_MOTOR
  bx lr

.thumb_func
.global lcd_write
lcd_write:
  svc #SVC_LCD_WRITE
  bx lr

.thumb_func
.global uart_getc
uart_getc:
  svc #SVC_UART_GETC
  bx lr

.thumb_func
.global get_button_delta
get_button_delta:
  svc #SVC_BUTTON_DELTA
  bx lr

.thumb_func
.global _kill
_kill:
  svc #SVC_EXIT
  b _kill

.thumb_func
.global _gettimeofday
_gettimeofday:
  bkpt

.thumb_func
.global _times
_times:
  bkpt

.thumb_func
.global _getpid
_getpid:
  bkpt

@ idle_default puts processor to sleep
.thumb_func
.global idle_default
idle_default:
  wfi
  b idle_default
