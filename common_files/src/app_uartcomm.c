/*
 * m365
 *
 * Copyright (c) 2021 Jens Kerrinnes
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

#include "main.h"
#include "app.h"
#include "utils.h"
#include "VescToSTM.h"
#include "FreeRTOS.h"
#include "task.h"
#include "product.h"
#include "VescCommand.h"
#include "task_init.h"
#include "timers.h"
#include "regular_conversion_manager.h"
#include <math.h>

dash_status_t dash_status = {.mode=DASH_MODE_SPORT};

void vTimerCallback( TimerHandle_t xTimer );
uint32_t app_updaterate();

TimerHandle_t xTimer;

// Throttle and brake, 12 bit (0-4095 = 0-3.3V)
static volatile uint16_t adc1;
static volatile uint16_t adc2;

#ifdef THROTTLE_ADC_CHANNEL
static RegConv_t throttle_conv = {
	.regADC = ADC1,
	.channel = THROTTLE_ADC_CHANNEL,
	.samplingTime = LL_ADC_SAMPLINGTIME_28CYCLES_5
};
static RegConv_t brake_conv = {
	.regADC = ADC1,
	.channel = BRAKE_ADC_CHANNEL,
	.samplingTime = LL_ADC_SAMPLINGTIME_28CYCLES_5
};
static bool armed = false;	// throttle has been seen released

static bool use_analog_in(void){
	return appconf.app_to_use == APP_ADC || appconf.app_to_use == APP_ADC_UART;
}

static bool analog_in_ok(uint16_t val){
	return val > (uint16_t)(ANALOG_IN_MIN_V / 3.3 * 4095) && val < (uint16_t)(ANALOG_IN_MAX_V / 3.3 * 4095);
}
#endif

/**
 * Sample the analog throttle and brake. Must be called from the safety task,
 * because it shares ADC1 with the voltage and temperature measurement.
 */
void app_adc_sample(void){
#ifdef THROTTLE_ADC_CHANNEL
	static uint8_t throttle_handle = 255;
	static uint8_t brake_handle = 255;
	static uint32_t filter1 = 0;	// value * 16
	static uint32_t filter2 = 0;

	if(!use_analog_in()) return;

	if(throttle_handle == 255){
		throttle_handle = RCM_RegisterRegConv(&throttle_conv);
		brake_handle = RCM_RegisterRegConv(&brake_conv);
	}
	// Result is left aligned, 12 bit << 4
	filter1 += (RCM_ExecRegularConv(throttle_handle) >> 4) - (filter1 >> 4);
	filter2 += (RCM_ExecRegularConv(brake_handle) >> 4) - (filter2 >> 4);
	adc1 = filter1 >> 4;
	adc2 = filter2 >> 4;
#endif
}

/**
 * Set throttle and brake from a remote ADC (0-255 = 0-3.3V). Ignored while the
 * analog inputs of the board are in use.
 *
 * When no new values arrive the timeout stops the output timer, and it stays
 * stopped until the next call.
 */
void app_adc_set_adc(uint8_t AD1, uint8_t AD2){
#ifdef THROTTLE_ADC_CHANNEL
	if(use_analog_in()) return;
#endif
	adc1 = AD1 << 4;
	adc2 = AD2 << 4;
	VescToSTM_timeout_reset();
	if(xTimer!=NULL && xTimerIsTimerActive(xTimer)==pdFALSE){
		xTimerChangePeriod(xTimer, app_updaterate(), 100); //also starts the timer
	}
}

static float decoded_level = 0.0;
static float decoded_level2 = 0.0;

#define config		appconf.app_adc_conf

#define TimeMsElapsedSinceX(start)                                        \
  ((uint32_t)((xTaskGetTickCount()- (start))/2))


void vTimerCallback( TimerHandle_t xTimer ){
	//uint32_t cycles = *DWT_CYCCNT;
	if(SpeednTorqCtrlM1.SPD->open_loop==true){
#ifdef THROTTLE_ADC_CHANNEL
		armed = false;
#endif
		return;
	}
	uint32_t temp1 = adc1;
	uint32_t temp2 = adc2;
	static uint16_t aver1=0;
	static uint16_t aver2=0;

	if(config.use_filter){
		aver1 += temp1;
		aver1 /=2;
		aver2 += temp2;
		aver2 /=2;
	}else{
		aver1 = temp1;
		aver2 = temp2;
	}

	float pwr = utils_map(aver1, 0, 255<<4, 0, 3.3); //Throttle;
	float brake = utils_map(aver2, 0, 255<<4, 0, 3.3); //Brake;
	VescToSTM_set_ADC1(pwr);
	VescToSTM_set_ADC2(brake);


	// Map the read voltage
	switch (config.ctrl_type) {
	case ADC_CTRL_TYPE_CURRENT_REV_CENTER:
	case ADC_CTRL_TYPE_CURRENT_REV_BUTTON_BRAKE_CENTER:
	case ADC_CTRL_TYPE_CURRENT_NOREV_BRAKE_CENTER:
	case ADC_CTRL_TYPE_DUTY_REV_CENTER:
	case ADC_CTRL_TYPE_PID_REV_CENTER:
		// Mapping with respect to center voltage
		if (pwr < config.voltage_center) {
			pwr = utils_map(pwr, config.voltage_start,
					config.voltage_center, 0.0, 0.5);
		} else {
			pwr = utils_map(pwr, config.voltage_center,
					config.voltage_end, 0.5, 1.0);
		}
		break;

	default:
		// Linear mapping between the start and end voltage
		pwr = utils_map(pwr, config.voltage_start, config.voltage_end, 0.0, 1.0);
		break;
	}

	// Optionally invert the read voltage
	if (config.voltage_inverted) {
		pwr = 1.0 - pwr;
	}
	pwr *= mc_conf.lo_current_max_scale;
	utils_truncate_number(&pwr, 0.0, 1.0);

	brake = utils_map(brake, config.voltage2_start, config.voltage2_end, 0.0, 1.0);
	// Optionally invert the read voltage
	if (config.voltage2_inverted) {
		brake = 1.0 - brake;
	}
	utils_truncate_number(&brake, 0.0, 1.0);
	decoded_level = pwr;
	decoded_level2 = brake;

	switch (config.ctrl_type) {
		case ADC_CTRL_TYPE_CURRENT_REV_CENTER:
		case ADC_CTRL_TYPE_CURRENT_REV_BUTTON_BRAKE_CENTER:
		case ADC_CTRL_TYPE_CURRENT_NOREV_BRAKE_CENTER:
		case ADC_CTRL_TYPE_DUTY_REV_CENTER:
		case ADC_CTRL_TYPE_PID_REV_CENTER:
			// Scale the voltage and set 0 at the center
			pwr *= 2.0;
			pwr -= 1.0;
			break;

		case ADC_CTRL_TYPE_CURRENT_NOREV_BRAKE_ADC:
		case ADC_CTRL_TYPE_CURRENT_REV_BUTTON_BRAKE_ADC:
			pwr -= brake;
			break;

		default:
			break;
	}

	// Apply deadband
	utils_deadband(&pwr, config.hyst, 1.0);
	utils_deadband(&brake, config.hyst, 1.0);

#ifdef THROTTLE_ADC_CHANNEL
	bool wiring_fault = false;
	if(use_analog_in()){
		// Control types without an analog brake work without a brake lever
		bool use_brake = config.ctrl_type == ADC_CTRL_TYPE_CURRENT_NOREV_BRAKE_ADC
				|| config.ctrl_type == ADC_CTRL_TYPE_CURRENT_REV_BUTTON_BRAKE_ADC;
		if(!use_brake) brake = 0.0;
		if(!analog_in_ok(temp1) || (use_brake && !analog_in_ok(temp2))){
			// Broken wire or short: coast until all are plausible and released again
			wiring_fault = true;
			armed = false;
		}else if(pwr == 0.0 && brake == 0.0){
			armed = true;
		}
		// After a fault or a stop the motor must not run on until the throttle was released
		if(STM_GetState(pMCI[M1]->pSTM) != RUN) armed = false;
		if(!armed) pwr = 0.0;	// the brake works without being armed
	}
#endif

	// Apply throttle curve
	pwr = utils_throttle_curve(pwr, config.throttle_exp, config.throttle_exp_brake, config.throttle_exp_mode);

	// Apply ramping
	static uint32_t last_time = 0;
	static float pwr_ramp = 0.0;
	float ramp_time = fabsf(pwr) > fabsf(pwr_ramp) ? config.ramp_time_pos : config.ramp_time_neg;

	if (ramp_time > 0.01) {
		const float ramp_step = (float)TimeMsElapsedSinceX(last_time) / (ramp_time * 1000.0);
		utils_step_towards(&pwr_ramp, pwr, ramp_step);
		last_time = xTaskGetTickCount();
		pwr = pwr_ramp;
	}

	if(app_is_output_disabled()){
#ifdef THROTTLE_ADC_CHANNEL
		armed = false;
#endif
		return;
	}

#ifdef THROTTLE_ADC_CHANNEL
	if(use_analog_in()){
		if(!VescToSTM_timeout_enabled()){	// motor detection is running
			armed = false;
			return;
		}
		VescToSTM_timeout_reset();
		if(wiring_fault){
			pwr_ramp = 0.0;
			VescToSTM_set_current_rel(0.0);
			return;
		}
	}
#endif

	// Use the filtered and mapped voltage for control according to the configuration.
	switch (config.ctrl_type) {
	case ADC_CTRL_TYPE_CURRENT:
	case ADC_CTRL_TYPE_CURRENT_REV_CENTER:
		VescToSTM_set_current_rel(pwr);
		break;

	case ADC_CTRL_TYPE_CURRENT_NOREV_BRAKE_CENTER:
		if(pwr>=0){
			VescToSTM_set_current_rel(pwr);
		}else{
			VescToSTM_set_brake_current_rel(pwr);
		}
		break;
	case ADC_CTRL_TYPE_CURRENT_NOREV_BRAKE_ADC:
		if(brake>0){
			VescToSTM_set_brake_current_rel(brake);
		}else if(pwr>=0){
			VescToSTM_set_current_rel(pwr);
		}

		break;

	case ADC_CTRL_TYPE_PID:
	case ADC_CTRL_TYPE_PID_REV_CENTER:
	case ADC_CTRL_TYPE_PID_REV_BUTTON:{
		float speed = 0.0;
		if (pwr >= 0.0) {
			speed = pwr * mc_conf.lo_max_erpm;
		} else {
			speed = pwr * fabsf(mc_conf.lo_min_erpm);
		}
		VescToSTM_set_speed(speed);
	}
		break;
	default:
		break;
	}
//	FOCVars[M1].cycles_last = *DWT_CYCCNT - cycles;
//		if(FOCVars[M1].cycles_last > FOCVars[M1].cycles_max){
//			FOCVars[M1].cycles_max = FOCVars[M1].cycles_last;
//		}
}

float app_adc_get_decoded_level(void) {
	return decoded_level;
}
float app_adc_get_decoded_level2(void) {
	return decoded_level2;
}

void app_adc_stop_output(void) {
#ifdef THROTTLE_ADC_CHANNEL
	if(use_analog_in()) return;	// keeps running, needs a released throttle to start again
#endif
	if(xTimer!=NULL){
		xTimerStop(xTimer, 2000);
	}
}

void app_adc_set_mode(uint8_t mode_bit){
	dash_status.mode |= mode_bit;
}

void app_adc_clear_mode(uint8_t mode_bit){
	dash_status.mode &= ~mode_bit;
}

uint32_t app_updaterate(){
	return 2000 / config.update_rate_hz;
}

void app_adc_init_timer(){
	if(xTimer==NULL){
		xTimer = xTimerCreate("ADC_UP",app_updaterate() , pdTRUE, ( void * ) 0,vTimerCallback );
	}
}

/**
 * Apply a changed app configuration to the output timer.
 */
void app_adc_configure(void){
	app_adc_init_timer();
#ifdef THROTTLE_ADC_CHANNEL
	static bool was_analog = false;
	armed = false;
	if(use_analog_in()){
		was_analog = true;
		xTimerChangePeriod(xTimer, app_updaterate(), 1000); //also starts the timer
		return;
	}
	if(was_analog){
		// Without the timer the timeout releases the motor
		was_analog = false;
		xTimerStop(xTimer, 1000);
		return;
	}
#endif
	// Changing the period would start a stopped timer
	if(xTimerIsTimerActive(xTimer)!=pdFALSE){
		xTimerChangePeriod(xTimer, app_updaterate(), 1000);
	}
}

/**
 * Terminal command "adc": show the inputs and why the throttle does nothing.
 */
void app_adc_print_status(PACKET_STATE_t * phandle){
#ifdef THROTTLE_ADC_CHANNEL
	int throttle_mv = adc1 * 3300 / 4095;
	int brake_mv = adc2 * 3300 / 4095;
	bool use_brake = config.ctrl_type == ADC_CTRL_TYPE_CURRENT_NOREV_BRAKE_ADC
			|| config.ctrl_type == ADC_CTRL_TYPE_CURRENT_REV_BUTTON_BRAKE_ADC;
	const char * reason;

	if(!use_analog_in()) reason = "1 app is not ADC";
	else if(!analog_in_ok(adc1)) reason = "2 throttle voltage out of range";
	else if(use_brake && !analog_in_ok(adc2)) reason = "3 brake voltage out of range";
	else if(motor_locked) reason = "11 over current several times, check the board and restart it";
	else if(pMCI[M1]->pSTM->hFaultOccurred) reason = "4 motor fault";
	else if(STM_GetState(pMCI[M1]->pSTM) != RUN) reason = "12 motor off, starts when the wheel is slow";
	else if(app_is_output_disabled()) reason = "5 output disabled by VESC Tool";
	else if(!VescToSTM_timeout_enabled()) reason = "6 motor detection active";
	else if(SpeednTorqCtrlM1.SPD->open_loop) reason = "7 open loop active";
	else if(!armed) reason = "8 release throttle, or start voltage too low";
	else if(decoded_level2 > 0 && use_brake) reason = "9 brake pressed";
	else if(decoded_level < config.hyst) reason = "10 ready, throttle not pressed";
	else reason = "0 throttle active";

	commands_printf(phandle, "throttle %d mV, brake %d mV", throttle_mv, brake_mv);
	commands_printf(phandle, "app %d, control type %d, start %d mV, end %d mV", appconf.app_to_use, config.ctrl_type,
			(int)(config.voltage_start * 1000), (int)(config.voltage_end * 1000));
	commands_printf(phandle, "level %d %%, fault %d", (int)(decoded_level * 100), pMCI[M1]->pSTM->hFaultOccurred);
	commands_printf(phandle, "status: %s", reason);
#else
	commands_printf(phandle, "This board has no analog inputs");
#endif
}

void app_update_dash_status(void){
	float speed = VescToSTM_get_speed() * DIR_MUL;
	speed *= (dash_status.mode & DASH_MODE_MPH) ? 2.2369 : 3.6;
	dash_status.speed = (int)speed;
	dash_status.battery = utils_map(VescToSTM_get_battery_level(0), 0, 1, 0, 96);
	dash_status.beep = 0;
	dash_status.faultcode = pMCI[M1]->pSTM->hFaultOccurred;
}
