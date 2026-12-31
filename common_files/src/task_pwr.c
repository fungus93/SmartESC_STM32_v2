/*
 * m365
 *
 * Copyright (c) 2021 Francois Deslandes
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include "task_pwr.h"
#include "task_LED.h"
#include "task_init.h"
#include "main.h"
#include "task.h"
#include "task_cli.h"
#include <string.h>
#include "VescCommand.h"
#include "music.h"
#include "conf_general.h"
#include "VescToSTM.h"
#include "app.h"

//Not a real Task... it's called from safety task. No delays allowed

uint32_t shutdown_limit = 0;

void PWR_set_shutdown_time(uint32_t seconds){

	shutdown_limit = seconds * 2000;

}

//This is not a FreeRTOS Task... its called from safety task to safe some heap space every 500us
void task_PWR(void *argument) {
	static uint32_t shutdown_timer = 0;


	if(SpeednTorqCtrlM1.SPD->hAvrMecSpeedUnit){
		shutdown_timer = 0;
	}else if (shutdown_limit > 0){
		shutdown_timer++;
		if(shutdown_timer>shutdown_limit){
			shutdown_timer=0;
			power_control(DEV_PWR_OFF);
		}
	}

}

void task_PWR_init(port_str * port) {
    /* Power ON board temporarily, ultimate decision to keep hardware ON or OFF is made later */
	power_control(DEV_PWR_ON);

}

/**
 * Reset the processor when the safety task does not run for about 100 ms (67 to
 * 133 ms), a reset switches the PWM off. It cannot be shorter: erasing a flash page
 * stops the processor for up to 40 ms.
 */
void watchdog_start(void)
{
	__HAL_DBGMCU_FREEZE_IWDG();	//Not while the debugger has stopped the processor
	IWDG->KR = 0xCCCC;	//start
	IWDG->KR = 0x5555;	//unlock
	IWDG->PR = 2;		//40 kHz / 16
	IWDG->RLR = 250;
	while(IWDG->SR);
	watchdog_kick();
}

void watchdog_kick(void)
{
	IWDG->KR = 0xAAAA;
}

void power_control(uint8_t pwr)
{
	if(pwr == DEV_PWR_ON) {
		/* Turn the PowerON line high to keep the board powered on */
		HAL_GPIO_WritePin(TPS_ENA_GPIO_Port, TPS_ENA_Pin, GPIO_PIN_SET);
	} else if(pwr == DEV_PWR_OFF) {

		vTaskDelay(1);

		HAL_GPIO_WritePin(TPS_ENA_GPIO_Port, TPS_ENA_Pin, GPIO_PIN_RESET);
		while(1) watchdog_kick();	//Wait for the power to go away, a reset would switch it on again
	} else if(pwr == DEV_PWR_RESTART) {

		/* Restart the system */
		NVIC_SystemReset();
	}
}
