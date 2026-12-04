/** @file main.c
 *
 *  @brief  Lab 5 Fall 2024
 */
#include <349_lib.h>
#include <349_peripheral.h>
#include <349_threads.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define TICKS_PER_REV   1200
#define MAX_MOTOR_SPEED 90
#define MIN_MOTOR_SPEED 0

#define MAX_TARGET_RPM  200
#define TARGET_STEP_RPM 10

#define KP 0.3f
#define KI 2.0f
#define KD 0.0f

#define SCHED_HZ   1000
#define NUM_THREADS 3
#define STACK_WORDS 512
#define PID_C  5
#define PID_T  20
#define UART_C 8
#define UART_T 40
#define LCD_C  100
#define LCD_T  1000

#define MS_PER_MIN   60000.0f
#define PID_DT       (PID_T / 1000.0f)
#define RPM_FILTER   0.5f
#define LINE_LEN     100
#define LCD_LINE_LEN 17
#define NUM_WHEELS   2

typedef struct {
    motor_t motor;
    int encoder_sign;
    volatile int32_t position;
    uint32_t encoder_state;
    int32_t last_position;
    float rpm;
    volatile float p, i, d;
    volatile int rpm_int;
    volatile int error_int;
} wheel_t;

static wheel_t wheels[NUM_WHEELS] = {
    {.motor = LEFT_MOTOR, .encoder_sign = 1},
    {.motor = RIGHT_MOTOR, .encoder_sign = 1},
};

static volatile int target_rpm = 0;

static void update_encoder(wheel_t *w, uint32_t a, uint32_t b)
{
    static const int8_t step[16] = {0, 1, -1, 0,  -1, 0, 0, 1,
                                    1, 0, 0,  -1, 0, -1, 1, 0};
    uint32_t state = (a << 1) | b;
    w->position += step[(w->encoder_state << 2) | state];
    w->encoder_state = state;
}

static void left_encoder_callback(uint32_t a, uint32_t b)
{
    update_encoder(&wheels[LEFT_ENCODER], a, b);
}

static void right_encoder_callback(uint32_t a, uint32_t b)
{
    update_encoder(&wheels[RIGHT_ENCODER], a, b);
}

// keep target within range
static float clamp(float x, float lo, float hi)
{
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

static void drive_wheel(wheel_t *w, int target)
{
    // measure the speed
    int32_t position = w->position;
    int32_t moved = (position - w->last_position) * w->encoder_sign;
    w->last_position = position;

    float raw_rpm = moved * MS_PER_MIN / (TICKS_PER_REV * PID_T);
    float last_rpm = w->rpm;
    w->rpm += RPM_FILTER * (raw_rpm - w->rpm);

    // find error (pos error means too slow, neg error means too fast)
    float error = target - w->rpm;
    w->rpm_int = (int)w->rpm;
    w->error_int = (int)error;

    // let the motor free
    // clear P and D so that it doesnt jump when you restart
    if (target == 0) {
        w->p = w->i = w->d = 0;
        motor_set(w->motor, 0, MOTOR_FREE);
        return;
    }

    // p reacts to the current error
    w->p = KP * error;
    // i adds error over time, grows until wheel reaches target and then holds power
    // needed to stay there
    w->i = clamp(w->i + KI * error * PID_DT, MIN_MOTOR_SPEED, MAX_MOTOR_SPEED);
    // d pushes back when speed changes too quickly to reduce overshoot
    w->d = -KD * (w->rpm - last_rpm) / PID_DT;

    // add, clamp, motor_set
    float duty = clamp(w->p + w->i + w->d, MIN_MOTOR_SPEED, MAX_MOTOR_SPEED);
    motor_set(w->motor, (uint32_t)duty, MOTOR_FORWARD);
}

// control loop keeping wheels at target speed
static void pid_thread(UNUSED void *arg)
{
    while (1) {
        target_rpm = (int)clamp(
            target_rpm + get_button_delta() * TARGET_STEP_RPM, 0,
            MAX_TARGET_RPM);
        // get_button_delta returns presses since last check
        for (int i = 0; i < NUM_WHEELS; i++) {
            drive_wheel(&wheels[i], target_rpm);
        }
        wait_until_next_period();
        // sleep so that uart and lcd threads can run
    }
}

static void uart_thread(UNUSED void *arg)
{
    static char line[LINE_LEN];
    int len = 0;
    char out[LINE_LEN];

    while (1) {
        int c;
        while ((c = uart_getc()) != -1) {
            if (c != '\r' && c != '\n') {
                if (len < LINE_LEN - 1) line[len++] = toupper(c);
            } else if (len > 0) {
                line[len++] = '\n';
                write(STDOUT_FILENO, line, len);
                len = 0;
            }
        }

        int n = snprintf(out, sizeof(out), "$%d,%d,%d,%d,%d\n", target_rpm,
                         wheels[0].rpm_int, wheels[1].rpm_int,
                         (int)wheels[0].position, (int)wheels[1].position);
        write(STDOUT_FILENO, out, n);
        wait_until_next_period();
    }
}

static void lcd_thread(UNUSED void *arg)
{
    static const char names[NUM_WHEELS] = {'L', 'R'};
    char text[LCD_LINE_LEN];
    int i = 0;

    while (1) {
        wheel_t *w = &wheels[i];

        int n = snprintf(text, sizeof(text), "%c err:%d", names[i],
                         w->error_int);
        while (n < LCD_LINE_LEN - 1) text[n++] = ' ';
        text[LCD_LINE_LEN - 1] = '\0';
        lcd_write(0, text);

        n = snprintf(text, sizeof(text), "P%d I%d D%d", (int)w->p, (int)w->i,
                     (int)w->d);
        while (n < LCD_LINE_LEN - 1) text[n++] = ' ';
        text[LCD_LINE_LEN - 1] = '\0';
        lcd_write(1, text);

        i = (i + 1) % NUM_WHEELS;
        wait_until_next_period();
    }
}

int main(UNUSED int argc, UNUSED char const *argv[])
{
    register_encoder_callback(LEFT_ENCODER, left_encoder_callback);
    register_encoder_callback(RIGHT_ENCODER, right_encoder_callback);

    ABORT_ON_ERROR(thread_init(NUM_THREADS, STACK_WORDS, NULL, 0));
    ABORT_ON_ERROR(thread_create(pid_thread, 0, PID_C, PID_T, NULL));
    ABORT_ON_ERROR(thread_create(uart_thread, 1, UART_C, UART_T, NULL));
    ABORT_ON_ERROR(thread_create(lcd_thread, 2, LCD_C, LCD_T, NULL));
    ABORT_ON_ERROR(scheduler_start(SCHED_HZ));

    return RET_0349;
}
