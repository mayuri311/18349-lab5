#ifndef _BUTTON_H_
#define _BUTTON_H_

void button_init(void);
void button_irq_handler(void);
int sys_get_button_delta(void);

#endif
