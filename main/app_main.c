/* Temperature Sensor Example

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_log.h>
#include <nvs_flash.h>

#include <esp_rmaker_core.h>
#include <esp_rmaker_standard_params.h>
#include <esp_rmaker_standard_devices.h>
#include <esp_rmaker_standard_types.h>

#include <app_network.h>
#include <app_insights.h>

#include "app_priv.h"

static const char *TAG = "app_main";

esp_rmaker_device_t *temp_sensor_device;
esp_rmaker_device_t *motion_sensor_device;
esp_rmaker_device_t *light_device;

/* Callback to handle commands received from the RainMaker cloud */
static esp_err_t motion_sensor_write_cb(const esp_rmaker_device_t *device, const esp_rmaker_param_t *param,
                                        const esp_rmaker_param_val_t val, void *priv_data, esp_rmaker_write_ctx_t *ctx)
{
    if (ctx)
    {
        ESP_LOGI(TAG, "Received write request via : %s", esp_rmaker_device_cb_src_to_str(ctx->src));
    }
    const char *device_name = esp_rmaker_device_get_name(device);
    const char *param_name = esp_rmaker_param_get_name(param);
    if (strcmp(param_name, ESP_RMAKER_DEF_MOTION_NOTIFY_PARAM_NAME) == 0)
    {
        ESP_LOGI(TAG, "Received value = %s for %s - %s",
                 val.val.b ? "true" : "false", device_name, param_name);
        bool notify = val.val.b;
        app_set_motion_sensor_notify(notify);
    }

    esp_rmaker_param_update(param, val);
    return ESP_OK;
}

static esp_rmaker_device_t *esp_rmaker_motion_sensor_device_create(const char *dev_name,
                                                                   void *priv_data, bool motion_triggered)
{
    esp_rmaker_device_t *device = esp_rmaker_device_create(dev_name, ESP_RMAKER_DEVICE_MOTION_SENSOR, priv_data);
    if (device)
    {
        esp_rmaker_device_add_param(device, esp_rmaker_name_param_create(ESP_RMAKER_DEF_NAME_PARAM, dev_name));

        esp_rmaker_param_t *primary = esp_rmaker_param_create("Motion Detection State", ESP_RMAKER_PARAM_MOTION_TRIGGERED,
                                                              esp_rmaker_bool(motion_triggered), PROP_FLAG_READ | PROP_FLAG_TIME_SERIES);
        esp_rmaker_param_add_ui_type(primary, ESP_RMAKER_UI_TEXT);
        esp_rmaker_device_add_param(device, primary);
        esp_rmaker_device_assign_primary_param(device, primary);

        esp_rmaker_param_t *param = esp_rmaker_param_create(ESP_RMAKER_DEF_MOTION_NOTIFY_PARAM_NAME, ESP_RMAKER_PARAM_POWER,
                                                            esp_rmaker_bool(app_get_motion_sensor_notify()), PROP_FLAG_READ | PROP_FLAG_WRITE);
        esp_rmaker_param_add_ui_type(param, ESP_RMAKER_UI_TOGGLE);
        esp_rmaker_device_add_param(device, param);
    }
    return device;
}

static esp_err_t light_write_cb(const esp_rmaker_device_t *device, const esp_rmaker_param_t *param,
                                const esp_rmaker_param_val_t val, void *priv_data, esp_rmaker_write_ctx_t *ctx)
{
    if (ctx)
    {
        ESP_LOGI(TAG, "Received write request via : %s", esp_rmaker_device_cb_src_to_str(ctx->src));
    }
    const char *device_name = esp_rmaker_device_get_name(device);
    const char *param_name = esp_rmaker_param_get_name(param);
    if (strcmp(param_name, ESP_RMAKER_DEF_POWER_NAME) == 0)
    {
        ESP_LOGI(TAG, "Received value = %s for %s - %s",
                 val.val.b ? "true" : "false", device_name, param_name);
        bool power = val.val.b;
        app_set_light_power(power);
    }
    else if (strcmp(param_name, ESP_RMAKER_LITGHT_WHITE_BRIGHTNESS_NAME) == 0)
    {
        ESP_LOGI(TAG, "Received value = %d for %s - %s",
                 val.val.i, device_name, param_name);
        int brightness = val.val.i;
        app_set_light_brightness_white(brightness);
    }
    else if (strcmp(param_name, ESP_RMAKER_LITGHT_WARM_BRIGHTNESS_NAME) == 0)
    {
        ESP_LOGI(TAG, "Received value = %d for %s - %s",
                 val.val.i, device_name, param_name);
        int brightness = val.val.i;
        app_set_light_brightness_warm(brightness);
    }

    esp_rmaker_param_update(param, val);
    return ESP_OK;
}

esp_rmaker_device_t *esp_rmaker_light_device_create(const char *dev_name,
                                                    void *priv_data, bool power)
{
    esp_rmaker_device_t *device = esp_rmaker_device_create(dev_name, ESP_RMAKER_DEVICE_LIGHTBULB, priv_data);
    if (device)
    {
        esp_rmaker_device_add_param(device, esp_rmaker_name_param_create(ESP_RMAKER_DEF_NAME_PARAM, dev_name));
        esp_rmaker_param_t *primary = esp_rmaker_power_param_create(ESP_RMAKER_DEF_POWER_NAME, power);
        esp_rmaker_device_add_param(device, primary);
        esp_rmaker_device_assign_primary_param(device, primary);

        esp_rmaker_param_t *param = esp_rmaker_brightness_param_create(ESP_RMAKER_LITGHT_WHITE_BRIGHTNESS_NAME, app_get_light_brightness_white());
        esp_rmaker_device_add_param(device, param);
        esp_rmaker_param_t *param1 = esp_rmaker_brightness_param_create(ESP_RMAKER_LITGHT_WARM_BRIGHTNESS_NAME, app_get_light_brightness_warm());
        esp_rmaker_device_add_param(device, param1);
    }
    return device;
}

static esp_err_t report_period_write_cb(const esp_rmaker_device_t *device, const esp_rmaker_param_t *param,
                                        const esp_rmaker_param_val_t val, void *priv_data, esp_rmaker_write_ctx_t *ctx)
{
    if (ctx)
    {
        ESP_LOGI(TAG, "Received write request via : %s", esp_rmaker_device_cb_src_to_str(ctx->src));
    }
    const char *device_name = esp_rmaker_device_get_name(device);
    const char *param_name = esp_rmaker_param_get_name(param);
    if (strcmp(param_name, CUSTOM_PARAM_REPORT_PERIOD) == 0)
    {
        ESP_LOGI(TAG, "Received value = %d for %s - %s",
                 val.val.i, device_name, param_name);
        int period = val.val.i;
        if (period < REPORT_PERIOD_MIN)
        {
            period = REPORT_PERIOD_MIN;
        }
        else if (period > REPORT_PERIOD_MAX)
        {
            period = REPORT_PERIOD_MAX;
        }
        change_report_period(period);
        esp_rmaker_param_update(param, val);
    }

    return ESP_OK;
}

void app_main()
{
    /* Initialize Application specific hardware drivers and
     * set initial state.
     */
    app_driver_init();

    /* Initialize NVS. */
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    /* Initialize Wi-Fi. Note that, this should be called before esp_rmaker_node_init()
     */
    app_network_init();

    /* Initialize the ESP RainMaker Agent.
     * Note that this should be called after app_network_init() but before app_network_start()
     * */
    esp_rmaker_config_t rainmaker_cfg = {
        .enable_time_sync = false,
    };
    esp_rmaker_node_t *node = esp_rmaker_node_init(&rainmaker_cfg, "ESP RainMaker Device", "Temperature Sensor");
    if (!node)
    {
        ESP_LOGE(TAG, "Could not initialise node. Aborting!!!");
        vTaskDelay(5000 / portTICK_PERIOD_MS);
        abort();
    }

    /* Create a device and add the relevant parameters to it */
    temp_sensor_device = esp_rmaker_device_create("Temperature Sensor", ESP_RMAKER_DEVICE_TEMP_SENSOR, NULL);
    if (!temp_sensor_device)
    {
        ESP_LOGE(TAG, "Could not create device. Aborting!!!");
        vTaskDelay(5000 / portTICK_PERIOD_MS);
        abort();
    }

    /* Add device name parameter */
    esp_rmaker_device_add_param(temp_sensor_device, esp_rmaker_name_param_create(ESP_RMAKER_DEF_NAME_PARAM, "Temperature Sensor"));

    /* Add temperature parameters */
    esp_rmaker_param_t *primary = esp_rmaker_param_create(ESP_RMAKER_DEF_TEMPERATURE_NAME, ESP_RMAKER_PARAM_TEMPERATURE,
                                                          esp_rmaker_float(app_get_current_temperature()), PROP_FLAG_READ | PROP_FLAG_SIMPLE_TIME_SERIES);
    if (primary)
    {
        esp_rmaker_param_add_ui_type(primary, ESP_RMAKER_UI_TEXT);
    }
    esp_rmaker_device_add_param(temp_sensor_device, primary);
    esp_rmaker_device_assign_primary_param(temp_sensor_device, primary);

    /* Add humidity parameters */
    esp_rmaker_param_t *param = esp_rmaker_param_create(CUSTOM_PARAM_HUIDITY, CUSTOM_PARAM_HUIDITY_TYPE,
                                                        esp_rmaker_float(app_get_current_humidity()), PROP_FLAG_READ | PROP_FLAG_SIMPLE_TIME_SERIES);
    if (param)
    {
        esp_rmaker_param_add_ui_type(param, ESP_RMAKER_UI_TEXT);
        esp_rmaker_device_add_param(temp_sensor_device, param);
    }
    esp_rmaker_node_add_device(node, temp_sensor_device);

    /* Add light parameters */
    param = esp_rmaker_param_create(CUSTOM_PARAM_ENVIRONMENT_LIGHT, CUSTOM_PARAM_ENVIRONMENT_LIGHT_TYPE,
                                    esp_rmaker_int(app_get_currtent_environment_light()), PROP_FLAG_READ | PROP_FLAG_SIMPLE_TIME_SERIES);
    if (param)
    {
        esp_rmaker_param_add_ui_type(param, ESP_RMAKER_UI_TEXT);
        esp_rmaker_device_add_param(temp_sensor_device, param);
    }

    /* Add report period parameter */
    param = esp_rmaker_param_create(CUSTOM_PARAM_REPORT_PERIOD, CUSTOM_PARAM_REPORT_PERIOD_TYPE,
                                    esp_rmaker_int(REPORT_PERIOD_DEFAULT), PROP_FLAG_READ | PROP_FLAG_WRITE | PROP_FLAG_PERSIST);
    if (param)
    {
        esp_rmaker_param_add_ui_type(param, ESP_RMAKER_UI_SLIDER);
        esp_rmaker_param_add_bounds(param, esp_rmaker_int(REPORT_PERIOD_MIN), esp_rmaker_int(REPORT_PERIOD_MAX), esp_rmaker_int(1));
        esp_rmaker_device_add_param(temp_sensor_device, param);
        esp_rmaker_device_add_cb(temp_sensor_device, report_period_write_cb, NULL);
    }

    esp_rmaker_node_add_device(node, temp_sensor_device);

#if 0
    /* Add motion detect sensor */
    motion_sensor_device = esp_rmaker_motion_sensor_device_create("Motion Sensor", NULL, false);
    if (!motion_sensor_device) {
        ESP_LOGE(TAG, "Could not create device. Aborting!!!");
        vTaskDelay(5000/portTICK_PERIOD_MS);
        abort();
    }
    esp_rmaker_device_add_cb(motion_sensor_device, motion_sensor_write_cb, NULL);
    esp_rmaker_node_add_device(node, motion_sensor_device);

    light_device = esp_rmaker_light_device_create("Light", NULL, app_get_light_power());
    if (!light_device) {
        ESP_LOGE(TAG, "Could not create device. Aborting!!!");
        vTaskDelay(5000/portTICK_PERIOD_MS);
        abort();
    }
    esp_rmaker_device_add_cb(light_device, light_write_cb, NULL);
    esp_rmaker_node_add_device(node, light_device);
#endif

    /* Enable OTA */
    esp_rmaker_ota_enable_default();

    /* Enable Insights. Requires CONFIG_ESP_INSIGHTS_ENABLED=y */
    app_insights_enable();

    esp_rmaker_system_serv_config_t system_serv_config = {
        .flags = SYSTEM_SERV_FLAGS_ALL,
        .reboot_seconds = 2,
        .reset_seconds = 2,
        .reset_reboot_seconds = 2
    };
    esp_rmaker_system_service_enable(&system_serv_config);

    /* Start the ESP RainMaker Agent */
    esp_rmaker_start();

    /* Start the Wi-Fi.
     * If the node is provisioned, it will start connection attempts,
     * else, it will start Wi-Fi provisioning. The function will return
     * after a connection has been successfully established
     */
    err = app_network_start(POP_TYPE_RANDOM);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Could not start Wifi. Aborting!!!");
        vTaskDelay(5000 / portTICK_PERIOD_MS);
        abort();
    }
}
