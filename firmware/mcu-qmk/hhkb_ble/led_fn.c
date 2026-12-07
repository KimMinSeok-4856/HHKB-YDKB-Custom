/*
Copyright 2011 Jun Wako <wakojun@gmail.com>

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <avr/io.h>
#include <avr/eeprom.h>
#include "quantum.h"
#include "stdint.h"
#include "led.h"
#include "via.h"
#include "command.h"
#include "ble51.h"

extern uint8_t battery_percentage;
extern bool bt_connected;
extern uint8_t ble_active_slot;
extern uint8_t ble_set_code;
extern bool ble_set_pair;

static uint8_t slot_default_layer_fallback(uint8_t idx) {
    /* All slots default to Layer 0 (standard HHKB layout) */
    (void)idx;
    return 0;
}

uint8_t hhkb_get_slot_layer(uint8_t slot_1_to_4) {
    if (slot_1_to_4 < 1 || slot_1_to_4 > 4) return 0;
    uint8_t idx = slot_1_to_4 - 1;
    uint8_t val = eeprom_read_byte((const uint8_t *)(VIA_EEPROM_CUSTOM_CONFIG_ADDR + idx));
    return (val < DYNAMIC_KEYMAP_LAYER_COUNT) ? val : slot_default_layer_fallback(idx);
}

void hhkb_apply_slot_layer(uint8_t slot_1_to_4) {
    uint8_t layer = hhkb_get_slot_layer(slot_1_to_4);
    default_layer_set(1UL << layer);
}

void raw_hid_receive_kb(uint8_t *data, uint8_t length) {
    (void)length;
    if (data[0] != 0xF0) {
        data[0] = id_unhandled;
        return;
    }
    switch (data[1]) {
        case 0x01: /* GET_STATE */
            data[2] = ble_active_slot;
            data[3] = bt_connected ? 1 : 0;
            data[4] = battery_percentage;
            for (uint8_t i = 0; i < 4; i++) {
                data[5 + i] = hhkb_get_slot_layer(i + 1);
            }
            break;
        case 0x02: /* SET_SLOT_LAYERS */
            for (uint8_t i = 0; i < 4; i++) {
                uint8_t lyr = data[2 + i];
                if (lyr < DYNAMIC_KEYMAP_LAYER_COUNT) {
                    eeprom_update_byte((uint8_t *)(VIA_EEPROM_CUSTOM_CONFIG_ADDR + i), lyr);
                }
            }
            hhkb_apply_slot_layer(ble_active_slot);
            break;
        case 0x03: /* SWITCH_SLOT (data[2]=1..4, data[3]=pair) */
            if (data[2] >= 1 && data[2] <= 4) {
                ble_set_pair = (data[3] != 0);
                ble_set_code = (uint8_t)(KC_1 + (data[2] - 1));
            }
            break;
        case 0x04: /* ENTER_BLE_DFU */
            ble51_cmd("AT+DFU\n");
            break;
        case 0x05: /* ENTER_MCU_BOOT */
            *(uint16_t *)0x0800 = 0xFC2B;
            for (;;);
            break;
        default:
            data[0] = id_unhandled;
            break;
    }
}

void ble51_handle_wireless_cfg(uint8_t *buf, uint8_t len) {
    if (len == 0) return;
    uint8_t resp_len = len;
    switch (buf[0]) {
        case id_dynamic_keymap_get_keycode: {
            uint16_t kc = dynamic_keymap_get_keycode(buf[1], buf[2], buf[3]);
            buf[4] = (uint8_t)(kc >> 8);
            buf[5] = (uint8_t)(kc & 0xFF);
            resp_len = 6;
            break;
        }
        case id_dynamic_keymap_set_keycode:
            dynamic_keymap_set_keycode(buf[1], buf[2], buf[3], (uint16_t)((buf[4] << 8) | buf[5]));
            resp_len = 6;
            break;
        case id_dynamic_keymap_reset:
            dynamic_keymap_reset();
            resp_len = 1;
            break;
        case 0xF0:
            raw_hid_receive_kb(buf, 16);
            resp_len = (buf[1] == 0x01) ? 9 : 6;
            break;
        default:
            buf[0] = id_unhandled;
            resp_len = 1;
            break;
    }
    static const char hex_tbl[] = "0123456789ABCDEF";
    ble51_puts("AT+BLECFG=");
    for (uint8_t i = 0; i < resp_len; i++) {
        ble51_putc((uint8_t)hex_tbl[buf[i] >> 4]);
        ble51_putc((uint8_t)hex_tbl[buf[i] & 0x0F]);
    }
    ble51_putc('\n');
}

void led_all_off(void) {
    DDRF  |=  (1<<PF4 |1<<PF1 | 1<<PF0);
    PORTF &= ~(1<<PF4 |1<<PF1 | 1<<PF0);
}

#if 0
void led_set_user(uint8_t usb_led)
{

    if (usb_led &  (1<<USB_LED_CAPS_LOCK)) {
        PORTF |= (1<<4);
    } else {
        PORTF &= ~(1<<4);
    }
    if (display_connection_status_check_times == 0) {
        PORTF &= ~(1<<1 | 1<<0);
    }
}
#endif

void post_process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (record->event.pressed) {
        static const uint8_t userx_to_command[10] = {
            KC_U,  // USER00: BT/USB Switch
            KC_B,  // USER01: Reset / Bootloader
            KC_V,  // USER02: Output Battery Value
            KC_L,  // USER03: Lock Mode
            KC_NO, // USER04: Inner USB Toggle (handled below)
            KC_D,  // USER05: BT Device Switch (A <-> B)
            KC_1,  // USER06: BT Slot 1 (LCtrl: Pair 1)
            KC_2,  // USER07: BT Slot 2 (LCtrl: Pair 2)
            KC_3,  // USER08: BT Slot 3 (LCtrl: Pair 3)
            KC_4   // USER09: BT Slot 4 (LCtrl: Pair 4)
        };
        if (keycode == USER04) {
            DDRF ^= (1<<7);
        } else if (keycode >= USER00 && keycode <= USER09) {
            command_extra(userx_to_command[keycode - USER00]);
        }
    }
    #if 0
    static uint8_t mod_keys_registered;
    uint8_t pressed_mods = get_mods();
    switch (keycode) {
        // 0x5f8f for Alt+Esc=f4 and RShift+Esc=~
        case 0x5F8F:
            if (record->event.pressed) {
                if ((pressed_mods & MOD_BIT(KC_RSHIFT)) && (~pressed_mods & MOD_BIT(KC_LCTRL))) {
                    mod_keys_registered = KC_GRV;
                } else if (pressed_mods & MOD_BIT(KC_LALT)) {
                    mod_keys_registered = KC_F4;
                } else {
                    mod_keys_registered = KC_ESC;
                }
                register_code(mod_keys_registered);
                send_keyboard_report();
            } else {
                unregister_code(mod_keys_registered);
                send_keyboard_report();
            }
            break;
    }
    #endif
}