/*  Temperature Sensor demo implementation using RGB LED and timer

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

#include <freertos/FreeRTOS.h>
#include <freertos/timers.h>
#include <sdkconfig.h>
#include <esp_rmaker_core.h>
#include <esp_rmaker_standard_types.h>
#include <esp_rmaker_standard_params.h>
#include <esp_log.h>
#include <string.h>
#include <driver/gpio.h>
#include <esp_timer.h>
#include <driver/ledc.h>
#include <esp_adc/adc_oneshot.h>

#include "app_priv.h"
#include "app_reset.h"

#include <sht3x.h>
#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#define TAG "APP_DRIVER"

/* This is the button that is used for toggling the power */
#define BUTTON_GPIO CONFIG_EXAMPLE_BOARD_BUTTON_GPIO
#define BUTTON_ACTIVE_LEVEL 0

#define WIFI_RESET_BUTTON_TIMEOUT 3
#define FACTORY_RESET_BUTTON_TIMEOUT 10

static sht3x_t sht3x = {0};
static float g_temperature = DEFAULT_TEMPERATURE;
static float g_humidity = DEFAULT_HUMIDITY;

#define LIGHT_ADC_BITWIDTH ADC_BITWIDTH_12
static int g_environment_brightness = 0; // current environment brightness from light sensor, range 0 ~100
static adc_oneshot_unit_handle_t adc1_handle = NULL;

static int l_report_period_ms = REPORT_PERIOD_DEFAULT * 60 * 1000; /* minute */
static SemaphoreHandle_t report_period_mutex = NULL;

void change_report_period(int period)
{
    if (report_period_mutex) {
        xSemaphoreTake(report_period_mutex, portMAX_DELAY);
        l_report_period_ms = period * 60 * 1000;
        xSemaphoreGive(report_period_mutex);
    }
}

int get_report_period()
{
    if (report_period_mutex) {
        xSemaphoreTake(report_period_mutex, portMAX_DELAY);
        int period_ms = l_report_period_ms;
        xSemaphoreGive(report_period_mutex);
        return period_ms;
    }
    return REPORT_PERIOD_DEFAULT * 60 * 1000;
}

static void sht3x_sensror_init(void)
{
    ESP_ERROR_CHECK(i2cdev_init());
    memset(&sht3x, 0, sizeof(sht3x_t));

    ESP_ERROR_CHECK(sht3x_init_desc(&sht3x, CONFIG_EXAMPLE_SHT3X_ADDR, 0, CONFIG_EXAMPLE_I2C_SDA_PIN, CONFIG_EXAMPLE_I2C_SCL_PIN));
    ESP_ERROR_CHECK(sht3x_init(&sht3x));
}

static void light_sensror_init(void)
{
    /* Use ADC to read light sensor */
    adc_oneshot_unit_init_cfg_t init_config1 = {
        .unit_id = ADC_UNIT_1,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config1, &adc1_handle));

    adc_oneshot_chan_cfg_t adc1_chan_cfg = {
        .atten = ADC_ATTEN_DB_6, // GPIO 34 for esp32； //GPIO 7 for esp32-s3
        .bitwidth = LIGHT_ADC_BITWIDTH,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, ADC_CHANNEL_6, &adc1_chan_cfg));

    /* Read ADC value to get light brightness */
    int adc_raw;
    if (adc_oneshot_read(adc1_handle, ADC_CHANNEL_6, &adc_raw))
    {
        ESP_LOGE(TAG, "Failed to read light sensor");
        return;
    }
    g_environment_brightness = adc_raw * 100 / (1 << LIGHT_ADC_BITWIDTH); // convert to 0~100
    ESP_LOGI(TAG, "Light sensor ADC raw: %d, environment brightness: %d", adc_raw, g_environment_brightness);
}

static bool motion_sensor_state = DEFAULT_MOTION_SENSOR_STATE;
static bool motion_sensor_notify = DEFAULT_MOTION_SENSOR_NOTIFY;
static int motion_start_time = 0; /* ms */
static QueueHandle_t gpio_evt_queue = NULL;

static void IRAM_ATTR pir_motion_sensor_isr_handler(void *arg)
{
    uint32_t gpio_num = (uint32_t)arg;
    xQueueSendFromISR(gpio_evt_queue, &gpio_num, NULL);
}

static void pir_motion_sensor_init(void)
{
    // Initialize PIR motion sensor GPIO
    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_ANYEDGE,
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = (1ULL << CONFIG_PIR_SENSOR_GPIO),
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE,
    };
    gpio_config(&io_conf);

    gpio_install_isr_service(ESP_INTR_FLAG_LEVEL1);

    // Attach interrupt service routine
    gpio_isr_handler_add(CONFIG_PIR_SENSOR_GPIO, pir_motion_sensor_isr_handler, (void *)CONFIG_PIR_SENSOR_GPIO);

    // Create a queue to handle GPIO events
    gpio_evt_queue = xQueueCreate(4, sizeof(uint32_t));
}

static bool g_light_opwery = DEFAULT_LIGHT_POWER;
static int g_light_brightness_white = DEFAULT_LIGHT_BRIGHTNESS;
static int g_light_brightness_warm = DEFAULT_LIGHT_BRIGHTNESS;
#define LIGHT_BRIGHTNESS_MAX 100
#define LIGHT_BRIGHTNESS_MIN 0
#define LIGHT_LEDC_BITS LEDC_TIMER_8_BIT
void light_init(void)
{
    /* use LEDC to control LED brightness */
    ledc_timer_config_t ledc_timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_0,
        .duty_resolution = LIGHT_LEDC_BITS, // resolution of PWM duty
        .freq_hz = 5000,                    // frequency of PWM signal
        .clk_cfg = LEDC_AUTO_CLK};
    ledc_timer_config(&ledc_timer);
    ledc_channel_config_t ledc_channel_white = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .intr_type = LEDC_INTR_DISABLE,
        .gpio_num = CONFIG_LIGHT_WHITE_GPIO,
        .duty = 0, // Set duty to 0%
        .hpoint = 0};
    ledc_channel_config(&ledc_channel_white);

    ledc_channel_config_t ledc_channel_warm = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_1,
        .timer_sel = LEDC_TIMER_0,
        .intr_type = LEDC_INTR_DISABLE,
        .gpio_num = CONFIG_LIGHT_WARM_GPIO,
        .duty = 0, // Set duty to 0%
        .hpoint = 0};
    ledc_channel_config(&ledc_channel_warm);
}

void app_set_light_brightness_white(int white)
{
    bool last_power = g_light_opwery;
    if (white < LIGHT_BRIGHTNESS_MIN)
    {
        white = LIGHT_BRIGHTNESS_MIN;
    }
    else if (white > LIGHT_BRIGHTNESS_MAX)
    {
        white = LIGHT_BRIGHTNESS_MAX;
    }

    g_light_opwery = true; /* turn on light when set brightness */
    g_light_brightness_white = white;
    ESP_LOGI(TAG, "Set light brightness: white %d", white);
    uint32_t duty_white = (g_light_brightness_white * (1 << LIGHT_LEDC_BITS)) / 100;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty_white);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);

    if (last_power != g_light_opwery)
    {
        /* Update light power parameter */
        esp_rmaker_param_update_and_report(
            esp_rmaker_device_get_param_by_type(light_device, ESP_RMAKER_PARAM_POWER),
            esp_rmaker_bool(g_light_opwery));
    }
}

void app_set_light_brightness_warm(int warm)
{
    bool last_power = g_light_opwery;
    if (warm < LIGHT_BRIGHTNESS_MIN)
    {
        warm = LIGHT_BRIGHTNESS_MIN;
    }
    else if (warm > LIGHT_BRIGHTNESS_MAX)
    {
        warm = LIGHT_BRIGHTNESS_MAX;
    }

    g_light_opwery = true; /* turn on light when set brightness */
    g_light_brightness_warm = warm;
    ESP_LOGI(TAG, "Set light brightness: warm %d", warm);
    uint32_t duty_warm = (g_light_brightness_warm * (1 << LIGHT_LEDC_BITS)) / 100;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, duty_warm);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);

    if (last_power != g_light_opwery)
    {
        /* Update light power parameter */
        esp_rmaker_param_update_and_report(
            esp_rmaker_device_get_param_by_type(light_device, ESP_RMAKER_PARAM_POWER),
            esp_rmaker_bool(g_light_opwery));
    }
}

void app_set_light_power(bool on)
{
    if (g_light_opwery == on)
    {
        return;
    }
    g_light_opwery = on;
    ESP_LOGI(TAG, "Set light power: %s", on ? "ON" : "OFF");
    if (on)
    {
        app_set_light_brightness_white(g_light_brightness_white);
        app_set_light_brightness_warm(g_light_brightness_warm);
    }
    else
    {
        ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
        ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 0);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
    }
}

bool app_get_light_power()
{
    return g_light_opwery;
}

int app_get_light_brightness_white()
{
    return g_light_brightness_white;
}

int app_get_light_brightness_warm()
{
    return g_light_brightness_warm;
}

bool app_get_motion_sensor_state()
{
    return motion_sensor_state;
}

void app_set_motion_sensor_notify(bool notify)
{
    motion_sensor_notify = notify;
    ESP_LOGI(TAG, "Motion Notify set to %s", notify ? "true" : "false");
}

bool app_get_motion_sensor_notify()
{
    return motion_sensor_notify;
}

float app_get_current_temperature()
{
    return g_temperature;
}

float app_get_current_humidity()
{
    return g_humidity;
}

int app_get_currtent_environment_light()
{
    return g_environment_brightness;
}

static void sensor_data_update()
{
    float temperature = DEFAULT_TEMPERATURE;
    float humidity = DEFAULT_HUMIDITY;
    int adc_raw = 0;

    // get the measurement duration for high repeatability;
    uint8_t duration = sht3x_get_measurement_duration(SHT3X_HIGH);

    // Trigger one measurement in single shot mode with high repeatability.
    ESP_ERROR_CHECK(sht3x_start_measurement(&sht3x, SHT3X_SINGLE_SHOT, SHT3X_HIGH));

    // Wait until measurement is ready (constant time of at least 30 ms
    // or the duration returned from *sht3x_get_measurement_duration*).
    vTaskDelay(duration);

    // retrieve the values and do something with them
    ESP_ERROR_CHECK(sht3x_get_results(&sht3x, &temperature, &humidity));
    ESP_LOGI(TAG, "SHT3x Sensor: %.2f °C, %.2f %%", temperature, humidity);

    g_temperature = (int)(temperature * 100) / 100.0f;
    g_humidity = (int)(humidity * 100) / 100.0f; // keep two decimal places

    // Read ADC value to get light brightness
    if (ESP_OK == adc_oneshot_read(adc1_handle, ADC_CHANNEL_6, &adc_raw))
    {
        g_environment_brightness = adc_raw * 100 / (1 << LIGHT_ADC_BITWIDTH); // convert to 0~100
        ESP_LOGI(TAG, "Light sensor ADC raw: %d, environment brightness: %d", adc_raw, g_environment_brightness);
    }
    else
    {
        ESP_LOGE(TAG, "Failed to read light sensor");
    }
}

static void app_sensor_driver_task(void *arg)
{
    int last_temp_update_time = 0;          /* ms */
    int current_time = 0, wait_time = 1000; /* ms */
    uint32_t io_num = 0;
    int motion_time = 0;
    int period = REPORT_PERIOD_DEFAULT;
    int period_ms = period * 60 * 1000;
    esp_rmaker_param_t * param = NULL;

    while (true)
    {
#if 0
        if(xQueueReceive(gpio_evt_queue, &io_num, wait_time/portTICK_PERIOD_MS) == pdTRUE) {
            bool level = gpio_get_level(io_num);
            ESP_LOGI(TAG, "GPIO[%lu] intr, val: %d\n", io_num, level);
            if (level == motion_sensor_state) {
                goto temp_proc;
            }
            if (level == true && motion_sensor_state == false) {
                ESP_LOGI(TAG, "Motion Detected");
                motion_start_time = esp_timer_get_time() / 1000; /* ms */
            }
            if (level == false && motion_sensor_state == true) {
                motion_time = (esp_timer_get_time() / 1000) - motion_start_time; /* ms */
                ESP_LOGI(TAG, "Motion Stopped. Motion Time %0.2f seconds", motion_time / 1000.0f);
            }
            motion_sensor_state = level;
            if (motion_sensor_notify == false) {
                /* Update motion sensor state parameter */
                esp_rmaker_param_update_and_report(
                    esp_rmaker_device_get_param_by_type(motion_sensor_device, ESP_RMAKER_PARAM_MOTION_TRIGGERED),
                    esp_rmaker_bool(level));
            } else {
                /* Update motion sensor state parameter and notify */
                esp_rmaker_param_update_and_notify(
                    esp_rmaker_device_get_param_by_type(motion_sensor_device, ESP_RMAKER_PARAM_MOTION_TRIGGERED),
                    esp_rmaker_bool(level));
            }
        }
temp_proc:
#endif
        period_ms = get_report_period();

        current_time = esp_timer_get_time() / 1000; /* ms */
        if ((current_time - last_temp_update_time) >= period_ms)
        {

            sensor_data_update();

            esp_rmaker_param_update_and_report(
                esp_rmaker_device_get_param_by_type(temp_sensor_device, ESP_RMAKER_PARAM_TEMPERATURE),
                esp_rmaker_float(g_temperature));
            esp_rmaker_param_update_and_report(
                esp_rmaker_device_get_param_by_type(temp_sensor_device, CUSTOM_PARAM_HUIDITY_TYPE),
                esp_rmaker_float(g_humidity));
            esp_rmaker_param_update_and_report(
                esp_rmaker_device_get_param_by_type(temp_sensor_device, CUSTOM_PARAM_ENVIRONMENT_LIGHT_TYPE),
                esp_rmaker_int(g_environment_brightness));
            last_temp_update_time = current_time;
        }

        wait_time = period_ms - (current_time - last_temp_update_time);
        if (wait_time < 0)
        {
            wait_time = 10;
        }
        if (wait_time > period_ms)
        {
            wait_time = period_ms;
        }
        ESP_LOGI(TAG, "remaining %d bytes stack", uxTaskGetStackHighWaterMark(NULL));
        vTaskDelay(wait_time / portTICK_PERIOD_MS);
    }
}

esp_err_t app_sensor_init(void)
{
    // Create a task to handle GPIO events
    xTaskCreate(app_sensor_driver_task, "app_sensor_driver_task", 1024 * 6, NULL, 10, NULL);
    return ESP_OK;
}

void app_driver_init()
{
    light_sensror_init();
    sht3x_sensror_init();
    sensor_data_update();

    report_period_mutex = xSemaphoreCreateMutex();

#if 0
    pir_motion_sensor_init();
    light_init();
#endif
    app_sensor_init();
    app_reset_button_register(app_reset_button_create(BUTTON_GPIO, BUTTON_ACTIVE_LEVEL),
                              WIFI_RESET_BUTTON_TIMEOUT, FACTORY_RESET_BUTTON_TIMEOUT);
}
