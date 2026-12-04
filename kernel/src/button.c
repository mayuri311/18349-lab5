#include <arm.h>
#include <button.h>
#include <exti.h>
#include <gpio.h>
#include <nvic.h>
#include <systick.h>

#define NUM_BUTTONS 2
#define DEBOUNCE_MS 30

struct button {
    gpio_port port;
    uint32_t num;
    uint32_t irq_num;
    int step;
    uint32_t last_edge;
};

static struct button buttons[NUM_BUTTONS] = {
    {GPIO_A, 10, 40, -1, 0},
    {GPIO_B, 5, 23, +1, 0},
};

static volatile int press_delta = 0;

void button_init(void)
{
    for (int i = 0; i < NUM_BUTTONS; i++) {
        struct button *b = &buttons[i];
        gpio_init(b->port, b->num, MODE_INPUT, OUTPUT_PUSH_PULL,
                  OUTPUT_SPEED_LOW, PUPD_PULL_UP, ALT0);
        enable_exti(b->port, b->num, RISING_FALLING_EDGE);
        nvic_irq(b->irq_num, IRQ_ENABLE);
    }
}

void button_irq_handler(void)
{
    uint32_t now = systick_get_ticks();

    for (int i = 0; i < NUM_BUTTONS; i++) {
        struct button *b = &buttons[i];
        if (!exti_is_pending(b->num)) continue;
        exti_clear_pending_bit(b->num);

        if (gpio_read(b->port, b->num) == 0 &&
            now - b->last_edge > DEBOUNCE_MS) {
            press_delta += b->step;
        }
        b->last_edge = now;
    }
}

int sys_get_button_delta(void)
{
    disable_interrupts();
    int delta = press_delta;
    press_delta = 0;
    enable_interrupts();
    return delta;
}
