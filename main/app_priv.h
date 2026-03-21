/*
   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define DEFAULT_TEMPERATURE 25.0f
#define DEFAULT_HUMIDITY    50.0f
#define REPORTING_PERIOD    300 /* temperature motion upload state to cloud period Seconds */
#define DEFAULT_LIGHT_POWER false
#define DEFAULT_LIGHT_BRIGHTNESS 50
#define DEFAULT_ENVIRONMENT_BRIGHTNESS 20

#define DEFAULT_MOTION_SENSOR_STATE false
#define DEFAULT_MOTION_SENSOR_NOTIFY true

#define REPORT_PERIOD_MIN 1 // minutes
#define REPORT_PERIOD_MAX 60 // minutes
#define REPORT_PERIOD_DEFAULT 5 // minutes

/* Custom Device and param */
#define CUSTOM_PARAM_HUIDITY   "Humidity"
#define CUSTOM_PARAM_HUIDITY_TYPE "esp.param.humidity"

#define CUSTOM_PARAM_ENVIRONMENT_LIGHT   "Environment Brightness"
#define CUSTOM_PARAM_ENVIRONMENT_LIGHT_TYPE   "esp.param.environment-light"

#define CUSTOM_PARAM_REPORT_PERIOD   "Report Period"
#define CUSTOM_PARAM_REPORT_PERIOD_TYPE   "esp.param.report-period"

#define ESP_RMAKER_DEVICE_MOTION_SENSOR   "esp.device.motion-sensor"
#define ESP_RMAKER_PARAM_MOTION_TRIGGERED    "esp.param.motion-triggered"
#define ESP_RMAKER_DEF_MOTION_NOTIFY_PARAM_NAME   "Notify" 

#define ESP_RMAKER_LITGHT_WHITE_BRIGHTNESS_NAME      "White Brightness"
#define ESP_RMAKER_LITGHT_WARM_BRIGHTNESS_NAME      "Warm Brightness"

extern esp_rmaker_device_t *temp_sensor_device;
extern esp_rmaker_device_t *motion_sensor_device;
extern esp_rmaker_device_t *light_device;

void app_driver_init(void);
float app_get_current_temperature();
float app_get_current_humidity();
int app_get_currtent_environment_light();

bool app_get_motion_sensor_state(void);
void app_set_motion_sensor_notify(bool notify);
bool app_get_motion_sensor_notify(void);

bool app_get_light_power(void);
void app_set_light_power(bool power);
int app_get_light_brightness_white(void);
void app_set_light_brightness_white(int white);
int app_get_light_brightness_warm(void);
void app_set_light_brightness_warm(int warm);

void change_report_period(int period);
int get_report_period(void);
