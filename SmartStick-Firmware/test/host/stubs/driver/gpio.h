#ifndef SMARTSTICK_TEST_GPIO_H
#define SMARTSTICK_TEST_GPIO_H

typedef int gpio_num_t;
#define GPIO_IS_VALID_GPIO(pin) ((pin) >= 0 && (pin) <= 39)
#define GPIO_IS_VALID_OUTPUT_GPIO(pin) ((pin) >= 0 && (pin) <= 33)

#endif
