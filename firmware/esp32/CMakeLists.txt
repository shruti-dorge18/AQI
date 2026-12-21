cmake_minimum_required(VERSION 3.16)

# Load Wi-Fi credentials from a local .env file or from environment variables.
# Wi-Fi credentials must be supplied locally or through the environment.
set(AQI_ENV_FILE "${CMAKE_CURRENT_LIST_DIR}/.env")
set(WIFI_SSID "")
set(WIFI_PASSWORD "")
set(AQI_EXPORT_AP_SSID "")
set(AQI_EXPORT_AP_PASSWORD "")

if(EXISTS "${AQI_ENV_FILE}")
    file(STRINGS "${AQI_ENV_FILE}" AQI_ENV_LINES)

    foreach(LINE IN LISTS AQI_ENV_LINES)
        string(STRIP "${LINE}" LINE)

        if(LINE STREQUAL "" OR LINE MATCHES "^[#;]")
            continue()
        endif()

        string(REGEX REPLACE "^[ \t]*export[ \t]+" "" LINE "${LINE}")

        if(LINE MATCHES "^[A-Za-z_][A-Za-z0-9_]*=")
            string(REGEX REPLACE "^[A-Za-z_][A-Za-z0-9_]*=" "" VALUE "${LINE}")
            string(STRIP "${VALUE}" VALUE)
            string(REGEX REPLACE "^\"(.*)\"$" "\\1" VALUE "${VALUE}")
            string(REGEX REPLACE "^'(.*)'$" "\\1" VALUE "${VALUE}")

            if(LINE MATCHES "^WIFI_SSID=")
                set(WIFI_SSID "${VALUE}")
            elseif(LINE MATCHES "^WIFI_PASSWORD=")
                set(WIFI_PASSWORD "${VALUE}")
            elseif(LINE MATCHES "^AQI_EXPORT_AP_SSID=")
                set(AQI_EXPORT_AP_SSID "${VALUE}")
            elseif(LINE MATCHES "^AQI_EXPORT_AP_PASSWORD=")
                set(AQI_EXPORT_AP_PASSWORD "${VALUE}")
            endif()
        endif()
    endforeach()
endif()

if(AQI_EXPORT_AP_SSID STREQUAL "")
    if(DEFINED ENV{AQI_EXPORT_AP_SSID} AND NOT "$ENV{AQI_EXPORT_AP_SSID}" STREQUAL "")
        set(AQI_EXPORT_AP_SSID "$ENV{AQI_EXPORT_AP_SSID}")
    else()
        set(AQI_EXPORT_AP_SSID "AQI-Rescue")
    endif()
endif()

if(AQI_EXPORT_AP_PASSWORD STREQUAL "")
    if(DEFINED ENV{AQI_EXPORT_AP_PASSWORD} AND NOT "$ENV{AQI_EXPORT_AP_PASSWORD}" STREQUAL "")
        set(AQI_EXPORT_AP_PASSWORD "$ENV{AQI_EXPORT_AP_PASSWORD}")
    else()
        message(FATAL_ERROR "Set AQI_EXPORT_AP_PASSWORD in firmware/esp32/.env or the build environment")
    endif()
endif()

if(AQI_EXPORT_AP_PASSWORD STREQUAL "CHANGE_ME_TO_PRIVATE_PASSWORD")
    message(FATAL_ERROR "Replace the example AQI_EXPORT_AP_PASSWORD with a private password")
endif()

string(LENGTH "${AQI_EXPORT_AP_PASSWORD}" AQI_EXPORT_AP_PASSWORD_LENGTH)
if(AQI_EXPORT_AP_PASSWORD_LENGTH LESS 8)
    message(FATAL_ERROR "AQI_EXPORT_AP_PASSWORD must contain at least 8 characters")
endif()

if(WIFI_SSID STREQUAL "")
    if(DEFINED ENV{WIFI_SSID} AND NOT "$ENV{WIFI_SSID}" STREQUAL "")
        set(WIFI_SSID "$ENV{WIFI_SSID}")
    else()
        set(WIFI_SSID "YOUR_WIFI_NAME")
        message(WARNING "WIFI_SSID not set. Copy firmware/esp32/.env.example to firmware/esp32/.env and set a real Wi-Fi SSID.")
    endif()
endif()

if(WIFI_PASSWORD STREQUAL "")
    if(DEFINED ENV{WIFI_PASSWORD} AND NOT "$ENV{WIFI_PASSWORD}" STREQUAL "")
        set(WIFI_PASSWORD "$ENV{WIFI_PASSWORD}")
    else()
        set(WIFI_PASSWORD "YOUR_WIFI_PASSWORD")
        message(WARNING "WIFI_PASSWORD not set. Copy firmware/esp32/.env.example to firmware/esp32/.env and set a real Wi-Fi password.")
    endif()
endif()

# Pass credentials to firmware compilation
message(STATUS "AQI Wi-Fi SSID: ${WIFI_SSID}")
message(STATUS "AQI rescue hotspot SSID: ${AQI_EXPORT_AP_SSID}")

# Generate Wi-Fi configuration header
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")

configure_file(
    "${CMAKE_CURRENT_LIST_DIR}/wifi_config.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/wifi_config.h"
    @ONLY
)

include_directories("${CMAKE_CURRENT_BINARY_DIR}/generated")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(aqi_firmware)
