#pragma once

#include "stm32xx_hal.h"
#include "pinDefs.h"
#include "ADC.h"

typedef enum {
    HV_IN_I_CHANNEL,
    HV_IN_V_CHANNEL,
    NUM_CHANNELS
} lvc_channels_t;

typedef struct {
    ADC_HandleTypeDef* adc,
    uint32_t ADC_SAMPLE_TIME,
    float conversion
} lvc_adc_t;

void Sense_Init(void);
void Zero_Calibration(void);

// reads must be called from a FreeRTOS task
adc_status_t sense_read(void);