#include "FreeRTOS.h"
#include "pico/stdlib.h"
#include "pico/time.h"
#include "portmacro.h"
#include "queue.h"
#include "task.h"
#include <cstdio>

#include "hardware/timer.h"

#define BTN_0 9
#define BTN_1 8
#define BTN_2 7

#define MS2TICKS(ms) (ms) / portTICK_PERIOD_MS

extern "C" {
uint32_t read_runtime_ctr(void) { return timer_hw->timerawl; }
}

struct button_params {
    uint pin;
    uint debounce_delay;
    QueueHandle_t button_queue;
};

void read_button_task(void *param) {
    button_params *bpr = (button_params *)param;
    const uint button_pin = bpr->pin;
    const uint delay = MS2TICKS(bpr->debounce_delay);
    const QueueHandle_t queue = bpr->button_queue;
    // button init
    gpio_init(button_pin);
    gpio_set_dir(button_pin, GPIO_IN);
    gpio_pull_up(button_pin);

    while (true) {
        // send button press to queue
        if (gpio_get(button_pin) == 0) {
            vTaskDelay(delay); // rebound filter delay
            if (gpio_get(button_pin) == 0) {
                xQueueSend(queue, &button_pin, portMAX_DELAY);

                // do nothing while button is pressed
                while (gpio_get(button_pin) == 0) {
                    vTaskDelay(delay); // avoid busy loops
                }
            }
        } else {
            vTaskDelay(delay); // avoid busy loops
        }
    }
}

void read_queue(void *param) {
    const QueueHandle_t queue = *(QueueHandle_t *)param;
    const uint safe_passcode[] = {9, 9, 7, 8, 7}; // correct sequence
    bool correct_code =
        true; // flag to remember if 5 button sequence is correct
    // led init
    gpio_init(21);
    gpio_set_dir(21, GPIO_OUT);

    uint press_counter = 0;
    uint rx_buffer; // queue receive buffer
    printf("Enter lock code:\n");

    while (true) {
        // read queue
        if (xQueueReceive(queue, &rx_buffer, MS2TICKS(5000)) == pdPASS) {
            printf("%d\n", rx_buffer);
            // remember any wrong press in 5 number sequence
            correct_code &= (rx_buffer == safe_passcode[press_counter]);
            press_counter++;
            if (press_counter == 5) { // if five numbers are pressed
                press_counter = 0;    // reset press counter
                if (correct_code) {   // if correct passcode
                    printf("Lock open\n");
                    gpio_put(21, 1); // led on
                    // wait 5 sec and clear queue
                    vTaskDelay(MS2TICKS(5000));
                    while (xQueueReceive(queue, &rx_buffer, 0) == pdPASS) {
                    }
                    gpio_put(21, 0); // led off
                    printf("Lock close\n");
                    printf("Enter lock code:\n");
                } else {
                    correct_code = true; // reset correct code flag
                    uint flash_delay = MS2TICKS(200);
                    printf("wrong code, wait 1s\n");
                    gpio_put(21, 1);
                    vTaskDelay(flash_delay);
                    gpio_put(21, 0);
                    vTaskDelay(flash_delay);
                    gpio_put(21, 1);
                    vTaskDelay(flash_delay);
                    gpio_put(21, 0);
                    vTaskDelay(flash_delay);
                    gpio_put(21, 1);
                    vTaskDelay(flash_delay);
                    gpio_put(21, 0);
                    // clear queue
                    while (xQueueReceive(queue, &rx_buffer, 0) == pdPASS) {
                    }
                    printf("Enter lock code:\n");
                }
            }
        } else {                 // if no press is noticed within 5 sec
            press_counter = 0;   // reset press counter
            correct_code = true; // reset correct code flag
            printf("rx error\n");
        }
    }
}

int main() {
    stdio_init_all();
    printf("Boot\n");

    // queue for inter task communication
    static QueueHandle_t ButtonQueue;
    ButtonQueue = xQueueCreate(500, sizeof(unsigned int));

    // button parameters
    static button_params bp0 = {
        .pin = BTN_0, .debounce_delay = 20, .button_queue = ButtonQueue};
    static button_params bp1 = {
        .pin = BTN_1, .debounce_delay = 20, .button_queue = ButtonQueue};
    static button_params bp2 = {
        .pin = BTN_2, .debounce_delay = 20, .button_queue = ButtonQueue};

    // button tasks
    xTaskCreate(read_button_task, "BTN_0", 256, (void *)&bp0,
                tskIDLE_PRIORITY + 2, NULL);
    xTaskCreate(read_button_task, "BTN_1", 256, (void *)&bp1,
                tskIDLE_PRIORITY + 2, NULL);
    xTaskCreate(read_button_task, "BTN_2", 256, (void *)&bp2,
                tskIDLE_PRIORITY + 2, NULL);
    // door lock logic task
    xTaskCreate(read_queue, "QUEUE", 256, (void *)&ButtonQueue,
                tskIDLE_PRIORITY + 1, NULL);

    // start the task scheduler
    vTaskStartScheduler();

    while (1) {
    };
}
