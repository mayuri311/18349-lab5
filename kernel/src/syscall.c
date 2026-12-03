/**
 * @file 
 *
 * @brief      
 *
 * @date       
 *
 * @author     
 */

#include <unistd.h>
#include <syscall.h>

#include <uart.h>
#include <printk.h>
#include <lcd_driver.h>

#define UNUSED __attribute__((unused))

#define STDIN 0
#define STDOUT 1
#define EOT 4
#define DEL 0x7F

// heap bounds from the linker script
extern char __heap_low;
extern char __heap_top;

// where the heap currently ends
static char *heap_end = &__heap_low;

void *sys_sbrk( int incr){
  char *old_end = heap_end;

  // out of heap
  if ( heap_end + incr > &__heap_top || heap_end + incr < &__heap_low ) {
    return ( void * ) -1;
  }

  heap_end += incr;
  return old_end;
}

int sys_write( int file,  char *ptr,  int len){
  int i;

  if ( file != STDOUT ) {
    return -1;
  }

  for ( i = 0; i < len; i++ ) {
    // buffer full, wait for the tx interrupt to make room
    while ( uart_put_byte( ptr[i] ) == -1 ) {
      continue;
    }
  }
  return len;
}

int sys_read( int file,  char *ptr,  int len){
  // need this across calls so the \n after a \r gets skipped
  static int last_was_cr = 0;
  int count = 0;
  char c;

  if ( file != STDIN ) {
    return -1;
  }

  while ( count < len ) {
    // wait for a byte
    while ( uart_get_byte( &c ) == -1 ) {
      continue;
    }

    // \r\n should only count as one newline
    if ( c == '\n' && last_was_cr ) {
      last_was_cr = 0;
      continue;
    }
    last_was_cr = ( c == '\r' );

    if ( c == EOT ) {
      return count;
    }

    // mac sends DEL for backspace so check both
    if ( c == '\b' || c == DEL ) {
      if ( count > 0 ) {
        count--;
        sys_write( STDOUT, "\b \b", 3 );
      }
      continue;
    }

    // minicom sends \r when you hit enter
    if ( c == '\r' ) {
      c = '\n';
    }

    ptr[count] = c;
    count++;
    sys_write( STDOUT, &c, 1 );

    if ( c == '\n' ) {
      return count;
    }
  }
  return count;
}

void sys_exit( int status){
  char str[12];
  char digits[12];
  int n = 0;
  int i = 0;
  int num = status;

  printk( "Exit status: %d\n", status );
  uart_flush();

  // turn status into a string for the lcd
  if ( num < 0 ) {
    str[i++] = '-';
    num = -num;
  }
  do {
    digits[n++] = '0' + num % 10;
    num = num / 10;
  } while ( num > 0 );
  // digits are backwards so flip them
  while ( n > 0 ) {
    str[i++] = digits[--n];
  }
  str[i] = '\0';

  lcd_clear();
  lcd_set_cursor( 0, 0 );
  lcd_print( str );

  // sleep forever w/ interrupts off
  __asm volatile( "cpsid i" );
  while ( 1 ) {
    __asm volatile( "wfi" );
  }
}