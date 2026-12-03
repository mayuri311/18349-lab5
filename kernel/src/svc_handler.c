/**
 * @file 
 *
 * @brief      
 *
 * @date       
 *
 * @author     
 */

#include <stdint.h>
#include <debug.h>

#include <unistd.h>
#include <svc_num.h>
#include <syscall.h>
#include <syscall_thread.h>

#include <syscall_mutex.h>

#define UNUSED __attribute__((unused))

extern void idle_default(void);

void svc_c_handler( uint32_t *frame ) {
  //int svc_number = -1;
  uint16_t *pc = ( uint16_t * ) frame[6];
  int svc_number = pc[-1] & 0xFF;

  switch ( svc_number ) {

  // return values go back in frame[0] so the stub gets them in r0
  case SVC_SBRK:
    frame[0] = ( uint32_t ) sys_sbrk( frame[0] );
    break;
  case SVC_WRITE:
    frame[0] = sys_write( frame[0], ( char * ) frame[1], frame[2] );
    break;
  case SVC_READ:
    frame[0] = sys_read( frame[0], ( char * ) frame[1], frame[2] );
    break;
  case SVC_EXIT:
    sys_exit( frame[0] );
    break;
  case SVC_ISATTY:
    // stdin/stdout are the terminal
    frame[0] = 1;
    break;
  // no file system so these just fail
  case SVC_CLOSE:
  case SVC_FSTAT:
  case SVC_LSEEK:
    frame[0] = -1;
    break;
  case SVC_THR_INIT:
    frame[0] = sys_thread_init(frame[0], frame[1], (void *) frame[2], frame[3]);
    break;
  case SVC_THR_CREATE:
    frame[0] = sys_thread_create((void *) frame[0], frame[1], frame[2], frame[3], (void *)frame[8]);
    break;
  case SVC_SCHD_START:
    frame[0] = sys_scheduler_start(frame[0]);
    break;
  case SVC_THR_TIME:
    frame[0] = sys_thread_time();
    break;
  case SVC_WAIT:
    sys_wait_until_next_period();
    break;
  case SVC_TIME:
    frame[0] = sys_get_time();
    break;
  case SVC_PRIORITY:
    frame[0] = sys_get_priority();
    break;

  case SVC_MUT_INIT:
    frame[0] = (uint32_t) sys_mutex_init(frame[0]);
    break;
  case SVC_MUT_LOK:
    sys_mutex_lock((kmutex_t *) frame[0]);
    break;
  case SVC_MUT_ULK:
    sys_mutex_unlock((kmutex_t *) frame[0]);
    break;

  case SVC_THR_KILL:
    if (sys_thread_is_idle())
      frame[6] = (uint32_t)idle_default & ~1u;
    else
      sys_thread_kill();
    break;
  // case SVC_SERVO_ENABLE:
  //   frame[0] = sys_servo_enable( frame[0], frame[1] );
  //   break;
  // case SVC_SERVO_SET:
  //   frame[0] = sys_servo_set( frame[0], frame[1] );
  //   break;

  default:
    DEBUG_PRINT( "Not implemented, svc num %d\n", svc_number );
    ASSERT( 0 );
  }
}