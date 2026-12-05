
#include <stdio.h>
#include <stdbool.h>

#include "esp_log.h"
#include "esp_http_server.h"

#include "aqi_data.h"
#include "display.h"

static const char *TAG = "AQI_DISPLAY";
static httpd_handle_t server = NULL;

static esp_err_t aqi_page_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "HTTP request received: /index_035366271537184.html");

    aqi_data_t data = {0};
    bool available = aqi_data_get_latest(&data);

    char aqi[16] = "--";
    char pm25[16] = "--";
    char pm10[16] = "--";
    char temp[16] = "--";
    char humidity[16] = "--";

    if (available && data.aqi_available) {
        snprintf(aqi, sizeof(aqi), "%u",
                 (unsigned)data.aqi);
    }

    if (available && data.particulate_available) {
        snprintf(pm25, sizeof(pm25), "%.1f",
                 (double)data.pm25);

        snprintf(pm10, sizeof(pm10), "%.1f",
                 (double)data.pm10);
    }

    if (available && data.environment_available) {
        snprintf(temp, sizeof(temp), "%.1f",
                 (double)data.temperature);

        snprintf(humidity, sizeof(humidity), "%.1f",
                 (double)data.humidity);
    }

    char html[2500];

    snprintf(html, sizeof(html),
        "<!DOCTYPE html>"
        "<html>"
        "<head>"
        "<meta charset='UTF-8'>"

        "<meta name='viewport' "
        "content='width=128,height=96,"
        "initial-scale=1,maximum-scale=1,"
        "user-scalable=no'>"

        "<style>"

        "*{"
        "box-sizing:border-box;"
        "}"

        "html,body{"
        "width:128px;"
        "height:96px;"
        "margin:0;"
        "padding:0;"
        "overflow:hidden;"
        "background:transparent !important;"
        "background-color:rgba(0,0,0,0) !important;"
        "}"

        ".reading{"
        "position:absolute;"
        "left:44px;"
        "width:41px;"
        "display:flex;"
        "align-items:center;"
        "justify-content:center;"
        "background:transparent !important;"
        "background-color:rgba(0,0,0,0) !important;"
        "color:#ff0000;"
        "font-family:'Shruti',sans-serif;"
        "font-size:9px;"
        "font-weight:700;"
        "line-height:1;"
        "white-space:nowrap;"
        "overflow:hidden;"
        "-webkit-text-size-adjust:none;"
        "text-rendering:geometricPrecision;"
        "}"

        "#aqi{top:21px;height:11px;}"
        "#pm25{top:33px;height:11px;}"
        "#pm10{top:45px;height:11px;}"
        "#temp{top:57px;height:11px;}"
        "#humidity{top:69px;height:10px;}"

        "</style>"
        "</head>"

        "<body>"

        "<div class='reading' id='aqi'>%s</div>"
        "<div class='reading' id='pm25'>%s</div>"
        "<div class='reading' id='pm10'>%s</div>"
        "<div class='reading' id='temp'>%s</div>"
        "<div class='reading' id='humidity'>%s</div>"

        "</body>"
        "</html>",

        aqi, pm25, pm10, temp, humidity
    );

    httpd_resp_set_type(req, "text/html");

    httpd_resp_set_hdr(req, "Cache-Control",
                       "no-store, no-cache, must-revalidate");

    httpd_resp_set_hdr(req, "Pragma", "no-cache");

    esp_err_t ret = httpd_resp_send(
        req, html, HTTPD_RESP_USE_STRLEN
    );

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "HTTP response failed: %s",
                 esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "AQI page served successfully");
    }

    return ret;
}

esp_err_t display_start(void)
{
    if (server != NULL) {
        ESP_LOGW(TAG, "HTTP server already running");
        return ESP_OK;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    config.server_port = 80;
    config.stack_size = 8192;

    esp_err_t err = httpd_start(&server, &config);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP server start failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    httpd_uri_t aqi_uri = {
        .uri = "/aqi",
        .method = HTTP_GET,
        .handler = aqi_page_handler,
        .user_ctx = NULL
    };

    err = httpd_register_uri_handler(server, &aqi_uri);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "URI registration failed: %s",
                 esp_err_to_name(err));

        httpd_stop(server);
        server = NULL;

        return err;
    }

    ESP_LOGI(TAG, "AQI HTTP server started");
    ESP_LOGI(TAG, "URL: http://ESP32_IP/aqi");

    return ESP_OK;
}
