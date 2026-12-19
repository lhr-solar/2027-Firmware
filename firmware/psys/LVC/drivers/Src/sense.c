#include "sense.h"

static const lvc_adc_t adc[NUM_ADCS] = {
    [HV_IN_I_CHANNEL] = {hadc2, 100, x},
    [HV_IN_V_CHANNEL] = {hadc2, 100, x}, 
};

static float calibration[NUM_ADCS];

void Sense_Init(void) {

}

void HAL_ADC_MspInit(ADC_HandleTypeDef* h) {
    ADC_InitTypeDef ADC_InitStruct = {0};

    __HAL_RCC_GPIO
}
