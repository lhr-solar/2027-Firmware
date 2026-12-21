// Toggles the HV- contactor every 2.5 s through the normal (mutex + sense timer) path.
// Heartbeat LED: green, on = closed, off = open. Solid red = test failure (halts).
// Also checks that an emergency close is rejected.
// When testing sense must be connected for it to work.
#include "stm32xx_hal.h"
#include "common.h"
#include "StatusLEDs.h"
#include "Contactors.h"

// Task configuration
#define CONTACTOR_TASK_STACK_SIZE configMINIMAL_STACK_SIZE
#define CONTACTOR_TASK_PRIORITY   (tskIDLE_PRIORITY + 1)
#define CONTACTOR_TOGGLE_PERIOD   pdMS_TO_TICKS(2500)
// wait past the sense delay so vContactorCallback has definitely run
#define CONTACTOR_VERIFY_WAIT     (CONTACTOR_SENSE_DELAY_TICKS + pdMS_TO_TICKS(50))

// Static task buffers
static StaticTask_t xContactorTaskBuffer;
static StackType_t xContactorStack[CONTACTOR_TASK_STACK_SIZE];

static void test_fail(void) {
    Contactors_EmergencyOpenAll();
    (void)StatusLEDs_SetHeartbeatColor(RGB_RED);
    StatusLEDs_SetHeartbeat(true);
    while (true) {
        vTaskDelay(portMAX_DELAY);
    }
}

static void vContactorTask(void* pvParameters) {
    (void)pvParameters;
    contactor_state_t target = CONTACTOR_CLOSED;

    // emergency path must refuse to close
    if (Contactors_Set(HV_MINUS_CONTACTOR, CONTACTOR_CLOSED, CONTACTOR_CALLBACK_BLOCKING_TIME_MS,
                       true) != CONTACTOR_ERROR) {
        test_fail();
    }

    if (StatusLEDs_SetHeartbeatColor(RGB_GREEN) != LED_OK) {
        configASSERT(pdFALSE);
    }

    while (true) {
        // normal path: takes the mutex, writes the pin, starts the sense timer, gives the mutex.
        // a leaked mutex shows up here as CONTACTOR_ERROR on the next iteration.
        if (Contactors_Set(HV_MINUS_CONTACTOR, target,
                           CONTACTOR_CALLBACK_BLOCKING_TIME_MS, false) != CONTACTOR_OK) {
            test_fail();
        }

        vTaskDelay(CONTACTOR_VERIFY_WAIT);

        // sense timer has expired: feedback must match the command, and no fault latched
        if (Contactors_GetFaultedStatus(HV_MINUS_CONTACTOR) ||
            (Contactors_Verify(HV_MINUS_CONTACTOR) != CONTACTOR_OK)) {
            test_fail();
        }

        StatusLEDs_SetHeartbeat(Contactors_Get(HV_MINUS_CONTACTOR) == CONTACTOR_CLOSED);

        target = (target == CONTACTOR_CLOSED) ? CONTACTOR_OPEN : CONTACTOR_CLOSED;
        vTaskDelay(CONTACTOR_TOGGLE_PERIOD - CONTACTOR_VERIFY_WAIT);
    }
}

int main(void) {
    if (HAL_Init() != HAL_OK) {
        Error_Handler();
    }

    SystemClock_Config();

    if (StatusLEDs_Init() != LED_OK) {
        Error_Handler();
    }
    Contactors_Init();

    TaskHandle_t handle =
        xTaskCreateStatic(vContactorTask, "Contactor", CONTACTOR_TASK_STACK_SIZE, NULL,
                          CONTACTOR_TASK_PRIORITY, xContactorStack, &xContactorTaskBuffer);
    configASSERT(handle != NULL);
    (void)handle;

    vTaskStartScheduler();

    // only reached if the scheduler failed to start
    Error_Handler();
}
