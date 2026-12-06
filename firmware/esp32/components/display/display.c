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
    ESP_LOGI(TAG, "HTTP request received: /aqi.html");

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

    /* only size changed: page is longer now because of static table + text */
    char html[4096];

    snprintf(html, sizeof(html),
        "<!DOCTYPE html>"
        "<html>"
        "<head>"
        "<meta charset='UTF-8'>"

        "<meta name='viewport' "
        "content='width=128,height=80,"
        "initial-scale=1,maximum-scale=1,"
        "user-scalable=no'>"

        "<style>"

        "*{"
        "box-sizing:border-box;"
        "}"

        /* ---------- BACKGROUND: solid black ---------- */
        "html,body{"
        "width:128px;"
        "height:80px;"
        "margin:0;"
        "padding:0;"
        "overflow:hidden;"
        "background:#000;"
        "}"

        /* ---------- DYNAMIC VALUES (font 9px -> 10px) ---------- */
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
        "font-size:10px;"
        "font-weight:700;"
        "line-height:1;"
        "white-space:nowrap;"
        "overflow:hidden;"
        "-webkit-text-size-adjust:none;"
        "text-rendering:geometricPrecision;"
        "}"

        "#aqi{top:22px;height:11px;}"
        "#pm25{top:34px;height:11px;}"
        "#pm10{top:46px;height:11px;}"
        "#temp{top:58px;height:11px;}"
        "#humidity{top:70px;height:11px;}"

        /* ---------- STATIC TABLE LINES ---------- */
        ".ln{"
        "position:absolute;"
        "background:#00ffff;"
        "}"

        ".h{left:1px;width:127px;height:1px;}"
        ".vt{top:20px;height:61px;width:1px;}"

        /* ---------- SCROLLING TITLE (right to left) ---------- */
        ".title{"
        "position:absolute;"
        "left:0;top:0;"
        "width:128px;height:19px;"
        "overflow:hidden;"
        "color:#ffa500;"
        "font-family:'Shruti',sans-serif;"
        "font-size:16px;"
        "font-weight:700;"
        "line-height:19px;"
        "white-space:nowrap;"
        "}"

        ".mq{"
        "display:inline-block;"
        "white-space:nowrap;"
        "animation:mq 8s linear infinite;"
        "}"

        "@keyframes mq{"
        "from{transform:translateX(128px);}"
        "to{transform:translateX(-110px);}"
        "}"

        /* ---------- STATIC LABELS + UNITS (font 8px -> 9px) ---------- */
        ".lbl,.unit{"
        "position:absolute;"
        "height:11px;"
        "display:flex;"
        "align-items:center;"
        "color:#ffff00;"
        "font-family:'Shruti',sans-serif;"
        "font-size:9px;"
        "font-weight:700;"
        "line-height:1;"
        "white-space:nowrap;"
        "overflow:hidden;"
        "}"

        ".lbl{left:3px;width:39px;justify-content:flex-start;}"
        ".unit{left:86px;width:40px;justify-content:center;}"

        "</style>"
        "</head>"

        "<body>"

        /* ---------- STATIC: scrolling title ---------- */
        "<div class='title'><span class='mq'>Location</span></div>"

        /* ---------- STATIC: table lines ---------- */
        "<div class='ln h' style='top:19px'></div>"
        "<div class='ln h' style='top:31px'></div>"
        "<div class='ln h' style='top:43px'></div>"
        "<div class='ln h' style='top:55px'></div>"
        "<div class='ln h' style='top:67px'></div>"
        "<div class='ln h' style='top:79px'></div>"

        "<div class='ln vt' style='left:1px'></div>"
        "<div class='ln vt' style='left:43px'></div>"
        "<div class='ln vt' style='left:85px'></div>"
        "<div class='ln vt' style='left:127px'></div>"

        /* ---------- STATIC: labels ---------- */
        "<div class='lbl' style='top:21px'>AQI</div>"
        "<div class='lbl' style='top:33px'>PM 2.5</div>"
        "<div class='lbl' style='top:45px'>PM 10</div>"
        "<div class='lbl' style='top:57px'>Temp</div>"
        "<div class='lbl' style='top:69px'>Humid</div>"

        /* ---------- STATIC: units ---------- */
        "<div class='unit' style='top:21px'>Index</div>"
        "<div class='unit' style='top:33px'>&micro;g/m&sup3;</div>"
        "<div class='unit' style='top:45px'>&micro;g/m&sup3;</div>"
        "<div class='unit' style='top:57px'>&deg;C</div>"
        "<div class='unit' style='top:69px'>%%</div>"

        /* ---------- DYNAMIC VALUES (unchanged) ---------- */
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

    config.server_port = 800;
    config.stack_size = 8192;

    esp_err_t err = httpd_start(&server, &config);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP server start failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    httpd_uri_t aqi_uri = {
        .uri = "/aqi.html",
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
    ESP_LOGI(TAG, "URL: http://ESP32_IP/aqi.html");

    return ESP_OK;
}