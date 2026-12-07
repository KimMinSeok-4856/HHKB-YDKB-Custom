#ifndef AT_PARSER_H__
#define AT_PARSER_H__

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
    void     (*send_keyboard)(const uint8_t report[8]);
    void     (*send_mouse)(int8_t x, int8_t y, int8_t v, int8_t h);
    void     (*send_mouse_btn)(uint8_t buttons);
    void     (*send_consumer)(uint16_t usage);
    bool     (*is_connected)(void);
    void     (*disconnect)(void);
    void     (*start_adv)(bool discoverable);
    void     (*del_bonds)(void);
    void     (*set_dev_name)(const char * name);
    void     (*set_tx_power)(int8_t dbm);
    void     (*set_baudrate)(uint32_t baud);
    uint16_t (*read_adc)(uint8_t ch);
    void     (*update_battery)(uint8_t pct);
    bool     (*select_slot)(uint8_t slot, bool pair_mode);
    uint8_t  (*active_slot)(void);
    void     (*enter_dfu)(void);
    void     (*sys_reset)(void);
    void     (*send_cfg_resp)(const uint8_t * data, uint8_t len);
    void     (*uart_write_str)(const char * s);
} at_callbacks_t;

void at_parser_init(const at_callbacks_t * p_cb);
void at_parser_feed_char(uint8_t c);

#endif // AT_PARSER_H__
