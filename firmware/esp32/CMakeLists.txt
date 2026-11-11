cmake_minimum_required(VERSION 3.16)

# Load Wi-Fi credentials from .env
set(AQI_ENV_FILE "${CMAKE_CURRENT_LIST_DIR}/.env")

if(NOT EXISTS "${AQI_ENV_FILE}")
    message(FATAL_ERROR ".env file not found: ${AQI_ENV_FILE}")
endif()

file(STRINGS "${AQI_ENV_FILE}" AQI_ENV_LINES)

foreach(LINE IN LISTS AQI_ENV_LINES)
    if(LINE MATCHES "^WIFI_SSID=(.*)$")
        string(STRIP "${CMAKE_MATCH_1}" WIFI_SSID)
    elseif(LINE MATCHES "^WIFI_PASSWORD=(.*)$")
        string(STRIP "${CMAKE_MATCH_1}" WIFI_PASSWORD)
    endif()
endforeach()

if(NOT DEFINED WIFI_SSID OR NOT DEFINED WIFI_PASSWORD)
    message(FATAL_ERROR "WIFI_SSID or WIFI_PASSWORD missing in .env")
endif()

# Pass credentials to firmware compilation
add_compile_definitions(
    WIFI_SSID="${WIFI_SSID}"
    WIFI_PASSWORD="${WIFI_PASSWORD}"
)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(aqi_firmware)