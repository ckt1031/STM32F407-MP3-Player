#include "gpio/gpio_buttons.h"
#include <assert.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdio.h>

/* Virtual time drives the real Input task, including its falling-edge wakeups. */
typedef struct { uint32_t start, end; } interval_t;
static const interval_t *intervals;
static size_t interval_count;
static uint32_t now, finish;
static uint16_t test_pin = GPIO_BUTTON_SPEED;
static unsigned presses;
static unsigned long_presses;
static osThreadId_t notified_task;
static uint32_t notified_flags;

void HAL_GPIO_EXTI_Callback(uint16_t pin);
void xpt2046_irq_handler(void) {}
static jmp_buf done;

static bool speed_down(uint32_t tick) {
  for (size_t i = 0; i < interval_count; ++i) {
    if (tick >= intervals[i].start && tick < intervals[i].end) return true;
  }
  return false;
}
int HAL_GPIO_ReadPin(void *port, uint16_t pin) {
  (void)port;
  return pin == test_pin && speed_down(now) ? GPIO_PIN_RESET : GPIO_PIN_SET;
}
uint32_t osKernelGetTickFreq(void) { return 1000U; }
uint32_t osKernelGetTickCount(void) { return now; }
uint32_t osThreadFlagsWait(uint32_t flags, uint32_t options, uint32_t timeout) {
  (void)flags;
  (void)options;
  uint32_t next = timeout == osWaitForever ? finish : now + timeout;
  bool edge = false;
  for (size_t i = 0; i < interval_count; ++i) {
    if (intervals[i].start > now && intervals[i].start <= next) {
      next = intervals[i].start;
      edge = true;
    }
  }
  now = next;
  if (now >= finish) longjmp(done, 1);
  return edge ? test_pin : osFlagsError;
}
uint32_t osThreadFlagsSet(osThreadId_t thread, uint32_t flags) {
  notified_task = thread;
  notified_flags = flags;
  assert((flags & ~(GPIO_BUTTONS_FLAGS | GPIO_BUTTON_SPEED_LONG)) == 0U);
  if ((flags & test_pin) != 0U) ++presses;
  if ((flags & GPIO_BUTTON_SPEED_LONG) != 0U) ++long_presses;
  return flags;
}
static void run(const interval_t *events, size_t count, uint32_t until,
                unsigned expected_presses, unsigned expected_long_presses) {
  intervals = events;
  interval_count = count;
  now = presses = long_presses = 0;
  finish = until;
  if (setjmp(done) == 0) gpio_buttons_run(NULL);
  assert(presses == expected_presses);
  assert(long_presses == expected_long_presses);
}
int main(void) {
  osThreadId_t task = (osThreadId_t)&now;
  HAL_GPIO_EXTI_Callback(GPIO_BUTTON_PLAY);
  assert(notified_task == NULL);
  gpio_buttons_set_task(task);
  HAL_GPIO_EXTI_Callback((uint16_t)(1U << 5));
  assert(notified_task == NULL);
  HAL_GPIO_EXTI_Callback(GPIO_BUTTON_PREV);
  assert(notified_task == task && notified_flags == GPIO_BUTTON_PREV);
  const interval_t short_press[] = {{100, 1090}};
  const interval_t threshold_press[] = {{100, 1100}};
  const interval_t long_press[] = {{100, 4000}};
  const interval_t repeated[] = {{100, 2400}, {2600, 5000}};
  const interval_t startup[] = {{0, 2500}, {2700, 5000}};
  run(short_press, 1, 1000, 0, 0);
  run(short_press, 1, 1200, 1, 0);
  run(threshold_press, 1, 1200, 0, 1);
  run(long_press, 1, 1099, 0, 0);
  run(long_press, 1, 1110, 0, 1);
  run(long_press, 1, 4200, 0, 1);
  run(repeated, 2, 5200, 0, 2);
  run(startup, 2, 5200, 0, 1);
  test_pin = GPIO_BUTTON_NEXT;
  run(long_press, 1, 4200, 1, 0);
  const interval_t bounce[] = {{100, 110}, {115, 125}, {130, 500}};
  const interval_t brief[] = {{100, 120}};
  const uint16_t pins[] = {GPIO_BUTTON_PLAY, GPIO_BUTTON_SPEED,
                           GPIO_BUTTON_PREV, GPIO_BUTTON_NEXT};
  for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
    test_pin = pins[i];
    run(bounce, 3, 600, 1, 0);
    run(brief, 1, 200, 0, 0);
  }
  puts("Button debounce tests passed");
}
