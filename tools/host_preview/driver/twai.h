#pragma once
#include <cstdint>
using gpio_num_t=int;
constexpr int ESP_OK=0,TWAI_MODE_NORMAL=0,TWAI_STATE_RUNNING=1,TWAI_STATE_BUS_OFF=2,TWAI_STATE_STOPPED=3;
struct twai_general_config_t{uint32_t rx_queue_len=5;};
struct twai_timing_config_t{};
struct twai_filter_config_t{};
#define TWAI_GENERAL_CONFIG_DEFAULT(...) twai_general_config_t{}
#define TWAI_TIMING_CONFIG_500KBITS() twai_timing_config_t{}
#define TWAI_FILTER_CONFIG_ACCEPT_ALL() twai_filter_config_t{}
#define pdMS_TO_TICKS(ms) (ms)
struct twai_message_t {uint32_t identifier=0;uint8_t data_length_code=0,data[8]={};bool extd=false,rtr=false;};
struct twai_status_info_t {int state=TWAI_STATE_RUNNING;uint32_t bus_error_count=0,rx_missed_count=0,rx_overrun_count=0;};
inline uint32_t twai_installed_rx_queue_len=0;
inline twai_message_t twai_last_tx={};
inline uint32_t twai_tx_count=0;
inline int twai_driver_install(const twai_general_config_t* cfg,const twai_timing_config_t*,const twai_filter_config_t*){twai_installed_rx_queue_len=cfg->rx_queue_len;return ESP_OK;}
inline int twai_driver_uninstall(){return ESP_OK;}
inline int twai_start(){return ESP_OK;}
inline int twai_stop(){return ESP_OK;}
inline int twai_clear_receive_queue(){return ESP_OK;}
inline int twai_get_status_info(twai_status_info_t* s){*s={};return ESP_OK;}
inline int twai_initiate_recovery(){return ESP_OK;}
inline int twai_transmit(const twai_message_t* frame,int){twai_last_tx=*frame;++twai_tx_count;return ESP_OK;}
inline int twai_receive(twai_message_t*,int){return -1;}
