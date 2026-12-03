.cpu cortex-m4
.syntax unified
.thumb

.section .text

.thumb_func
.global enter_user_mode
enter_user_mode:
  @bkpt
  ldr r0, =__psp_stack_top   @ top of the user stack
  msr psp, r0                @ only msr can write special registers
  b _crt0                    @ crt0, switches to PSP, calls main