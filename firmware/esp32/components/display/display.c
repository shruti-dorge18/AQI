#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>

#include "esp_log.h"
#include "esp_http_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "aqi_data.h"
#include "aqi_storage.h"
#include "display.h"

static const char *TAG = "AQI_DISPLAY";
static httpd_handle_t server = NULL;
static SemaphoreHandle_t export_mutex = NULL;
static const char export_path[] = "/sdcard/pending-export.csv";

/*
 * This page uses the 128x96 canvas layout supplied by the user.
 * Sensor values are NOT hard-coded: JavaScript fetches /data.json,
 * which reads the latest values from aqi_data_get_latest().
 */
static const char aqi_html[] =
"<!DOCTYPE html>"
"<html><head>"
"<meta charset='UTF-8'>"
"<meta name='viewport' content='width=128,initial-scale=1,user-scalable=no'>"
"<title>AQI Display</title>"
"<style>"
"html,body{margin:0;padding:0;background:#000;overflow:hidden;width:128px;height:96px;}"
"canvas{display:block;width:128px;height:96px;image-rendering:pixelated;}"
"</style></head><body>"
"<canvas id='c' width='128' height='96'></canvas>"
"<script>"
"const ctx=document.getElementById('c').getContext('2d');"

/*CHANGE YOUR LOCATION NAME HERE*/
"let TITLE='Mark Enterprises, VASHI PLAZA';"

"const TITLE_FONT='bold 12px Arial Narrow,Liberation Sans Narrow,Roboto Condensed,Arial,sans-serif';"
"const TITLE_Y=6,SCROLL_PX=1,SCROLL_MS=40;"

/* SEPARATE COLOURS FOR EACH ROW: label / value / unit. Change the hex codes as you like. */
"const COL={title:'#5d64e6',grid:'#00ffff',footer:'#ff0000',"
"aqi:{label:'#ffff00',value:'#00ff00',unit:'#ffff00'},"
"pm25:{label:'#ff8800',value:'#ffffff',unit:'#ff8800'},"
"pm10:{label:'#ff00ff',value:'#ffffff',unit:'#ff00ff'},"
"temp:{label:'#00ffff',value:'#ff4444',unit:'#00ffff'},"
"hum:{label:'#00aaff',value:'#ffffff',unit:'#00aaff'}};"

"const F={"
"'A':[14,17,17,31,17,17,17],'C':[14,17,16,16,16,17,14],"
"'D':[30,17,17,17,17,17,30],'E':[31,16,16,30,16,16,31],"
"'H':[17,17,17,31,17,17,17],'I':[14,4,4,4,4,4,14],"
"'M':[17,27,21,21,17,17,17],'N':[17,25,21,19,17,17,17],"
"'P':[30,17,17,30,16,16,16],'Q':[14,17,17,17,21,18,13],"
"'T':[31,4,4,4,4,4,4],"
"'u':[0,0,17,17,17,19,13],'g':[0,15,17,17,15,1,14],"
"'m':[0,0,26,21,21,21,21],'n':[0,0,22,25,17,17,17],"
"'d':[1,1,13,19,17,19,13],'e':[0,0,14,17,31,16,14],"
"'x':[0,0,17,10,4,10,17],"
"'G':[14,17,16,23,17,17,15],'S':[15,16,16,14,1,1,30],'V':[17,17,17,17,17,10,4],"
"'o':[0,0,14,17,17,17,14],'a':[0,0,14,1,15,17,15],'t':[8,8,30,8,8,9,6],"
"'i':[4,0,12,4,4,4,14],'s':[0,0,15,16,14,1,30],'f':[6,9,8,28,8,8,8],"
"'c':[0,0,14,17,16,17,14],'r':[0,0,22,25,16,16,16],'y':[0,0,17,17,15,1,14],"
"'v':[0,0,17,17,17,10,4],"
"'μ':[0,17,17,17,19,29,16],'³':[14,2,6,2,14,0,0],"
"'0':[14,17,19,21,25,17,14],'1':[4,12,4,4,4,4,14],"
"'2':[14,17,1,2,4,8,31],'3':[30,1,1,14,1,1,30],"
"'4':[2,6,10,18,31,2,2],'5':[31,16,30,1,1,17,14],"
"'6':[6,8,16,30,17,17,14],'7':[31,1,2,4,8,8,8],"
"'8':[14,17,17,14,17,17,14],'9':[14,17,17,15,1,2,12],"
"'.':[0,0,0,0,0,0,4],',':[0,0,0,0,4,4,8],'-':[0,0,0,31,0,0,0],"
"'/':[1,1,2,4,8,16,16],':':[0,4,4,0,4,4,0],"
"'%':[25,26,2,4,8,11,19],'°':[12,18,18,12,0,0,0],"
"' ':[0,0,0,0,0,0,0]};"
"function textWidth(s){return [...s].length*6-1;}"
"function drawText(s,x,y,color){ctx.fillStyle=color;const chars=[...String(s)];for(let i=0;i<chars.length;i++){const g=F[chars[i]]||F[' '];for(let r=0;r<7;r++){for(let b=0;b<5;b++){if(g[r]&(16>>b))ctx.fillRect(x+i*6+b,y+r,1,1);}}}}"
/* BIG TEXT for labels, values and units. Rows are stretched from 7 to 10px tall (RH = height of each of the 7 font rows).
   Mode 2 = bold (2px wide pixels, 7px per char), mode 1 = tall (1px wide pixels, 6px per char), mode 0 = normal small font.
   The biggest mode that fits maxW is chosen automatically. ctr=true centres the text inside maxW. */
"const RH=[2,1,1,2,1,1,2];"
"function drawBig(s,x,y,color,maxW,ctr){const chars=[...String(s)];const n=chars.length;const m=(n*7-1<=maxW)?2:((n*6-1<=maxW)?1:0);const st=(m==2)?7:6;const w=n*st-1;if(ctr){x+=Math.max(0,Math.floor((maxW-w)/2));}if(m==0){drawText(s,x,y+1,color);return;}const pw=(m==2)?2:1;ctx.fillStyle=color;for(let i=0;i<n;i++){const g=F[chars[i]]||F[' '];let yy=y;for(let r=0;r<7;r++){for(let b=0;b<5;b++){if(g[r]&(16>>b))ctx.fillRect(x+i*st+b,yy,pw,RH[r]);}yy+=RH[r];}}}"
/* ARIAL NARROW TEXT for labels, values and units. Change the size in BODY_FONT. BASE_Y = baseline position inside the 14px row.
   If the text is wider than maxW it is squeezed to fit. ctr=true centres it inside maxW. Pixels are made sharp like the title. */
"const BODY_FONT='bold 13px Arial Narrow,Liberation Sans Narrow,Roboto Condensed,Arial,sans-serif';"
"const BASE_Y=11;"
"const tcv=document.createElement('canvas');tcv.width=128;tcv.height=14;"
"const tctx=tcv.getContext('2d',{willReadFrequently:true});"
"function drawNarrow(s,x,rowTop,color,maxW,ctr){s=String(s);tctx.clearRect(0,0,128,14);tctx.font=BODY_FONT;tctx.textBaseline='alphabetic';const w=Math.ceil(tctx.measureText(s).width);const sx=(w>maxW)?maxW/w:1;const tw=Math.min(128,Math.ceil(w*sx)+1);const ox=ctr?Math.max(0,Math.floor((maxW-w*sx)/2)):0;tctx.save();tctx.scale(sx,1);tctx.fillStyle='#fff';tctx.fillText(s,0,BASE_Y);tctx.restore();const d=tctx.getImageData(0,0,128,14).data;ctx.fillStyle=color;for(let yy=1;yy<14;yy++){for(let xx=0;xx<tw;xx++){if(d[(yy*128+xx)*4+3]>110)ctx.fillRect(x+ox+xx,rowTop+yy,1,1);}}}"
"const off=document.createElement('canvas');off.width=128;off.height=12;"
"const octx=off.getContext('2d',{willReadFrequently:true});"
"let titleWidth=0,scrollPos=0;"
"function setTitle(t){TITLE=String(t);octx.font=TITLE_FONT;titleWidth=Math.ceil(octx.measureText(TITLE).width);scrollPos=0;}"
"function drawTitle(){octx.clearRect(0,0,128,12);octx.font=TITLE_FONT;octx.textBaseline='middle';octx.fillStyle='#fff';octx.fillText(TITLE,128-scrollPos,TITLE_Y);const d=octx.getImageData(0,0,128,12).data;ctx.fillStyle=COL.title;for(let y=0;y<12;y++){for(let x=0;x<128;x++){if(d[(y*128+x)*4+3]>110)ctx.fillRect(x,y,1,1);}}}"
"function stepScroll(){scrollPos++;if(scrollPos>titleWidth+128)scrollPos=0;}"
"const v={aqi:'--',pm25:'--',pm10:'--',temp:'--',hum:'--'};"

/* VALUE COLOURS BY RANGE. Each function returns null when the value is '--', so the fallback colour from COL is used. */
"function rng(x,a,b){return x>=a&&x<b;}"
"function cAqi(s){const x=parseFloat(s);if(isNaN(x))return null;return x<=50?'#00b050':x<=100?'#92d050':x<=200?'#ffff00':x<=300?'#ff9900':x<=400?'#ff0000':'#800000';}"
"function catAqi(s){const x=parseFloat(s);if(isNaN(x))return 'Index';return x<=50?'Good':x<=100?'Satisf.':x<=200?'Mod.':x<=300?'Poor':x<=400?'V.Poor':'Severe';}"
"function cPm25(s){const x=Math.round(parseFloat(s));if(isNaN(x))return null;return x<=30?'#00b050':x<=60?'#92d050':x<=90?'#ffff00':x<=120?'#ff9900':x<=250?'#ff0000':'#800000';}"
"function cPm10(s){const x=Math.round(parseFloat(s));if(isNaN(x))return null;return x<=50?'#00b050':x<=100?'#92d050':x<=250?'#ffff00':x<=350?'#ff9900':x<=430?'#ff0000':'#800000';}"
"function cTemp(s){const x=parseFloat(s);if(isNaN(x))return null;if(rng(x,20,27))return '#2ecc71';if(rng(x,15,20)||rng(x,27,33))return '#f1c40f';if(rng(x,10,15)||rng(x,33,39))return '#e67e22';if(rng(x,5,10)||rng(x,39,45))return '#e74c3c';return '#8e44ad';}"
"function cHum(s){const x=parseFloat(s);if(isNaN(x))return null;if(rng(x,40,61))return '#2ecc71';if(rng(x,30,40)||rng(x,61,71))return '#f1c40f';if(rng(x,20,30)||rng(x,71,81))return '#e67e22';if(rng(x,10,20)||rng(x,81,91))return '#e74c3c';return '#8e44ad';}"
"function setValues(d){v.aqi=(d.aqi!==null&&d.aqi!==undefined)?d.aqi:'--';v.pm25=(d.pm25!==null&&d.pm25!==undefined)?d.pm25:'--';v.pm10=(d.pm10!==null&&d.pm10!==undefined)?d.pm10:'--';v.temp=(d.temp!==null&&d.temp!==undefined)?d.temp:'--';v.hum=(d.hum!==null&&d.hum!==undefined)?d.hum:'--';}"
"function draw(){ctx.fillStyle='#000';ctx.fillRect(0,0,128,96);drawTitle();"
"ctx.fillStyle=COL.grid;for(let i=0;i<=5;i++)ctx.fillRect(0,12+i*14,128,1);[0,40,78,127].forEach(x=>ctx.fillRect(x,12,1,71));"
"const MG='μg/m³';const rows=[['AQI',v.aqi,catAqi(v.aqi),{label:COL.aqi.label,value:COL.aqi.value,unit:cAqi(v.aqi)||COL.aqi.unit},cAqi],['PM2.5',v.pm25,MG,COL.pm25,cPm25],['PM10',v.pm10,MG,COL.pm10,cPm10],['TEMP',v.temp,'°C',COL.temp,cTemp],['Humd',v.hum,'%',COL.hum,cHum]];"
"rows.forEach((r,i)=>{const y=16+i*14;const t=y-4;drawNarrow(r[0],3,t,r[3].label,36);drawNarrow(r[1],42,t,r[4](r[1])||r[3].value,36);drawNarrow(r[2],79,t,r[3].unit,47,true);});"
"}"
"async function refreshValues(){try{const r=await fetch('/data.json',{cache:'no-store'});if(!r.ok)throw new Error('HTTP '+r.status);setValues(await r.json());}catch(e){console.log('AQI data refresh failed',e);}}"
"setTitle(TITLE);refreshValues();setInterval(refreshValues,2000);setInterval(()=>{stepScroll();draw();},SCROLL_MS);draw();"
"</script></body></html>";

static void format_sensor_value(char *out, size_t out_size, double value)
{
    if (!isfinite(value)) {
        snprintf(out, out_size, "--");
        return;
    }
    snprintf(out, out_size, "%.1f", value);
}

static esp_err_t aqi_page_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "HTTP request received: /aqi.html");
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, no-cache, must-revalidate");
    httpd_resp_set_hdr(req, "Pragma", "no-cache");
    return httpd_resp_send(req, aqi_html, HTTPD_RESP_USE_STRLEN);
}

/* Supplies live readings to the canvas page. */
static esp_err_t aqi_data_handler(httpd_req_t *req)
{
    aqi_data_t data = {0};
    bool available = aqi_data_get_latest(&data);

    char aqi[16] = "--";
    char pm25[16] = "--";
    char pm10[16] = "--";
    char temp[16] = "--";
    char humidity[16] = "--";

    if (available && data.aqi_available) {
        snprintf(aqi, sizeof(aqi), "%u", (unsigned)data.aqi);
    }
    if (available && data.particulate_available) {
        format_sensor_value(pm25, sizeof(pm25), (double)data.pm25);
        format_sensor_value(pm10, sizeof(pm10), (double)data.pm10);
    }
    if (available && data.environment_available) {
        format_sensor_value(temp, sizeof(temp), (double)data.temperature);
        format_sensor_value(humidity, sizeof(humidity), (double)data.humidity);
    }

    char json[192];
    int len = snprintf(json, sizeof(json),
        "{\"aqi\":\"%s\",\"pm25\":\"%s\",\"pm10\":\"%s\",\"temp\":\"%s\",\"hum\":\"%s\"}",
        aqi, pm25, pm10, temp, humidity);

    if (len < 0 || (size_t)len >= sizeof(json)) {
        ESP_LOGE(TAG, "JSON response formatting failed");
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "JSON formatting failed");
    }

    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, no-cache, must-revalidate");
    httpd_resp_set_hdr(req, "Pragma", "no-cache");
    return httpd_resp_send(req, json, len);
}

/* Streams a CSV snapshot of the queue entries still awaiting MQTT PUBACK. */
static esp_err_t pending_export_handler(httpd_req_t *req)
{
    if (xSemaphoreTake(export_mutex, portMAX_DELAY) != pdTRUE) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Export lock unavailable");
    }

    FILE *file = fopen(export_path, "wb");
    if (file == NULL) {
        xSemaphoreGive(export_mutex);
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Could not create export file on SD card");
    }

    esp_err_t err = aqi_storage_export_pending_csv(file);
    int flush_result = fflush(file);
    int close_result = fclose(file);
    if (flush_result != 0 || close_result != 0) {
        err = ESP_FAIL;
    }
    if (err != ESP_OK) {
        remove(export_path);
        xSemaphoreGive(export_mutex);
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Could not prepare pending readings export");
    }

    file = fopen(export_path, "rb");
    if (file == NULL) {
        remove(export_path);
        xSemaphoreGive(export_mutex);
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Could not read export file from SD card");
    }

    httpd_resp_set_type(req, "text/csv; charset=utf-8");
    httpd_resp_set_hdr(req, "Content-Disposition",
                       "attachment; filename=aqi_pending_readings.csv");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");

    char buffer[1024];
    size_t bytes_read;
    while ((bytes_read = fread(buffer, 1, sizeof(buffer), file)) > 0) {
        if (httpd_resp_send_chunk(req, buffer, bytes_read) != ESP_OK) {
            fclose(file);
            remove(export_path);
            xSemaphoreGive(export_mutex);
            return ESP_FAIL;
        }
    }

    bool read_failed = ferror(file) != 0;
    fclose(file);
    remove(export_path);
    xSemaphoreGive(export_mutex);

    if (read_failed) {
        return ESP_FAIL;
    }
    return httpd_resp_send_chunk(req, NULL, 0);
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
        ESP_LOGE(TAG, "HTTP server start failed: %s", esp_err_to_name(err));
        return err;
    }

    httpd_uri_t page_uri = {
        .uri = "/aqi.html",
        .method = HTTP_GET,
        .handler = aqi_page_handler,
        .user_ctx = NULL
    };
    err = httpd_register_uri_handler(server, &page_uri);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "AQI page URI registration failed: %s", esp_err_to_name(err));
        httpd_stop(server);
        server = NULL;
        return err;
    }

    httpd_uri_t data_uri = {
        .uri = "/data.json",
        .method = HTTP_GET,
        .handler = aqi_data_handler,
        .user_ctx = NULL
    };
    err = httpd_register_uri_handler(server, &data_uri);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "AQI data URI registration failed: %s", esp_err_to_name(err));
        httpd_stop(server);
        server = NULL;
        return err;
    }

    export_mutex = xSemaphoreCreateMutex();
    if (export_mutex == NULL) {
        httpd_stop(server);
        server = NULL;
        return ESP_ERR_NO_MEM;
    }

    httpd_uri_t export_uri = {
        .uri = "/export.csv",
        .method = HTTP_GET,
        .handler = pending_export_handler,
        .user_ctx = NULL
    };
    err = httpd_register_uri_handler(server, &export_uri);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Export URI registration failed: %s", esp_err_to_name(err));
        vSemaphoreDelete(export_mutex);
        export_mutex = NULL;
        httpd_stop(server);
        server = NULL;
        return err;
    }

    ESP_LOGI(TAG, "AQI HTTP server started");
    ESP_LOGI(TAG, "Display URL: http://ESP32_IP:800/aqi.html");
    ESP_LOGI(TAG, "Live data URL: http://ESP32_IP:800/data.json");
    ESP_LOGI(TAG, "Pending readings CSV: http://ESP32_IP:800/export.csv");
    return ESP_OK;
}
