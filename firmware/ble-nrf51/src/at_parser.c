#include "at_parser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AT_LINE_MAX 96

static at_callbacks_t m_cb;
static char           m_line[AT_LINE_MAX];
static uint8_t        m_pos  = 0;
static bool           m_echo = false;

static void reply_ok(void)
{
    if (m_cb.uart_write_str) m_cb.uart_write_str("OK\r\n");
}

static void reply_err(void)
{
    if (m_cb.uart_write_str) m_cb.uart_write_str("ERROR\r\n");
}

static uint8_t hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return (uint8_t)(c - '0');
    if (c >= 'A' && c <= 'F') return (uint8_t)(c - 'A' + 10);
    if (c >= 'a' && c <= 'f') return (uint8_t)(c - 'a' + 10);
    return 0;
}

static bool parse_hex_byte(const char * s, uint8_t * out)
{
    if (!s[0] || !s[1]) return false;
    *out = (uint8_t)((hex_nibble(s[0]) << 4) | hex_nibble(s[1]));
    return true;
}

static void process_line(char * line)
{
    char resp[32];

    if (line[0] == '\0') return;

    if (strcmp(line, "AT") == 0)
    {
        reply_ok();
        return;
    }
    if (strncmp(line, "ATE=", 4) == 0)
    {
        m_echo = (line[4] != '0');
        reply_ok();
        return;
    }
    if (strncmp(line, "AT+BLEKEYBOARDCODE=", 19) == 0)
    {
        /* Format: MM-00-K0-K1-K2-K3-K4-K5 */
        const char * p = line + 19;
        uint8_t rpt[8];
        memset(rpt, 0, sizeof(rpt));
        for (uint8_t i = 0; i < 8; i++)
        {
            if (!parse_hex_byte(p, &rpt[i])) break;
            p += 2;
            if (*p == '-') p++;
        }
        if (m_cb.send_keyboard) m_cb.send_keyboard(rpt);
        reply_ok();
        return;
    }
    if (strncmp(line, "AT+BLEHIDMOUSEMOVE=", 19) == 0)
    {
        int x = 0, y = 0, v = 0, h = 0;
        char * p = line + 19;
        x = (int)strtol(p, &p, 10); if (*p == ',') p++;
        y = (int)strtol(p, &p, 10); if (*p == ',') p++;
        v = (int)strtol(p, &p, 10); if (*p == ',') p++;
        h = (int)strtol(p, &p, 10);
        if (m_cb.send_mouse) m_cb.send_mouse((int8_t)x, (int8_t)y, (int8_t)v, (int8_t)h);
        reply_ok();
        return;
    }
    if (strncmp(line, "AT+BLEHIDMOUSEBUTTON=", 21) == 0)
    {
        uint8_t btn = (uint8_t)atoi(line + 21);
        if (m_cb.send_mouse_btn) m_cb.send_mouse_btn(btn);
        reply_ok();
        return;
    }
    if (strncmp(line, "AT+BLEHIDCONTROLKEY=", 20) == 0)
    {
        uint16_t usage = (uint16_t)strtoul(line + 20, NULL, 10);
        if (m_cb.send_consumer) m_cb.send_consumer(usage);
        reply_ok();
        return;
    }
    if (strcmp(line, "AT+GAPGETCONN") == 0)
    {
        bool conn = m_cb.is_connected ? m_cb.is_connected() : false;
        snprintf(resp, sizeof(resp), "%d\r\nOK\r\n", conn ? 1 : 0);
        if (m_cb.uart_write_str) m_cb.uart_write_str(resp);
        return;
    }
    if (strcmp(line, "AT+GAPDISCONNECT") == 0)
    {
        if (m_cb.disconnect) m_cb.disconnect();
        reply_ok();
        return;
    }
    if (strcmp(line, "AT+GAPSTARTADV") == 0)
    {
        if (m_cb.start_adv) m_cb.start_adv(true);
        reply_ok();
        return;
    }
    if (strncmp(line, "AT+GAPSETADVDATA=", 17) == 0)
    {
        bool disc = (strstr(line + 17, "06") != NULL);
        if (m_cb.start_adv) m_cb.start_adv(disc);
        reply_ok();
        return;
    }
    if (strcmp(line, "AT+GAPDELBONDS") == 0)
    {
        if (m_cb.del_bonds) m_cb.del_bonds();
        reply_ok();
        return;
    }
    if (strncmp(line, "AT+GAPDEVNAME=", 14) == 0)
    {
        if (m_cb.set_dev_name) m_cb.set_dev_name(line + 14);
        reply_ok();
        return;
    }
    if (strncmp(line, "AT+BLEPOWERLEVEL=", 17) == 0)
    {
        if (m_cb.set_tx_power) m_cb.set_tx_power((int8_t)atoi(line + 17));
        reply_ok();
        return;
    }
    if (strncmp(line, "AT+BAUDRATE=", 12) == 0)
    {
        uint32_t baud = (uint32_t)strtoul(line + 12, NULL, 10);
        reply_ok();
        if (m_cb.set_baudrate) m_cb.set_baudrate(baud);
        return;
    }
    if (strncmp(line, "AT+HWADC=", 9) == 0)
    {
        uint8_t ch = (uint8_t)atoi(line + 9);
        uint16_t val = m_cb.read_adc ? m_cb.read_adc(ch) : 0;
        snprintf(resp, sizeof(resp), "%u\r\nOK\r\n", (unsigned)val);
        if (m_cb.uart_write_str) m_cb.uart_write_str(resp);
        return;
    }
    if (strncmp(line, "AT+BLEBATTVAL=", 14) == 0)
    {
        if (m_cb.update_battery) m_cb.update_battery((uint8_t)atoi(line + 14));
        reply_ok();
        return;
    }
    if (strncmp(line, "AT+GATTCHAR=1,", 14) == 0)
    {
        if (m_cb.update_battery) m_cb.update_battery((uint8_t)atoi(line + 14));
        reply_ok();
        return;
    }
    /* --- Custom 4-Slot Multi-Pairing Extensions --- */
    if (strncmp(line, "AT+BTSLOT=", 10) == 0)
    {
        uint8_t slot = (uint8_t)atoi(line + 10);
        if (m_cb.select_slot && m_cb.select_slot(slot, false)) reply_ok();
        else reply_err();
        return;
    }
    if (strncmp(line, "AT+BTPAIR=", 10) == 0)
    {
        uint8_t slot = (uint8_t)atoi(line + 10);
        if (m_cb.select_slot && m_cb.select_slot(slot, true)) reply_ok();
        else reply_err();
        return;
    }
    if (strcmp(line, "AT+BTSTAT") == 0)
    {
        uint8_t slot = m_cb.active_slot ? m_cb.active_slot() : 1;
        bool conn = m_cb.is_connected ? m_cb.is_connected() : false;
        snprintf(resp, sizeof(resp), "%u,%d\r\nOK\r\n", (unsigned)slot, conn ? 1 : 0);
        if (m_cb.uart_write_str) m_cb.uart_write_str(resp);
        return;
    }
    /* --- Wireless Config Bridge Response (MCU -> BLE NUS Notify) --- */
    if (strncmp(line, "AT+BLECFG=", 10) == 0)
    {
        const char * p = line + 10;
        uint8_t buf[20];
        uint8_t len = 0;
        while (len < sizeof(buf) && p[0] && p[1])
        {
            if (!parse_hex_byte(p, &buf[len])) break;
            len++;
            p += 2;
        }
        if (len > 0 && m_cb.send_cfg_resp) m_cb.send_cfg_resp(buf, len);
        reply_ok();
        return;
    }
    /* --- OTA Recovery Backdoor --- */
    if (strcmp(line, "AT+DFU") == 0)
    {
        reply_ok();
        if (m_cb.enter_dfu) m_cb.enter_dfu();
        return;
    }
    if (strcmp(line, "ATZ") == 0)
    {
        reply_ok();
        if (m_cb.sys_reset) m_cb.sys_reset();
        return;
    }
    if (strcmp(line, "AT+FACTORYRESET") == 0)
    {
        if (m_cb.del_bonds) m_cb.del_bonds();
        reply_ok();
        if (m_cb.sys_reset) m_cb.sys_reset();
        return;
    }
    /* Compatibility no-ops used during YDKB ble51_init() */
    if (strncmp(line, "AT+BLEHIDEN=", 12) == 0 ||
        strncmp(line, "AT+BLEBATTEN=", 13) == 0 ||
        strncmp(line, "AT+GATTADDSERVICE=", 18) == 0 ||
        strncmp(line, "AT+GATTADDCHAR=", 15) == 0)
    {
        reply_ok();
        return;
    }

    reply_err();
}

void at_parser_init(const at_callbacks_t * p_cb)
{
    if (p_cb) m_cb = *p_cb;
    m_pos  = 0;
    m_echo = false;
}

void at_parser_feed_char(uint8_t c)
{
    if (m_echo && m_cb.uart_write_str)
    {
        char s[2] = {(char)c, '\0'};
        m_cb.uart_write_str(s);
    }

    if (c == '\r' || c == '\n')
    {
        if (m_pos > 0)
        {
            m_line[m_pos] = '\0';
            m_pos = 0;
            process_line(m_line);
        }
        return;
    }

    if (m_pos < (AT_LINE_MAX - 1))
    {
        m_line[m_pos++] = (char)c;
    }
    else
    {
        m_pos = 0; /* overflow reset */
    }
}
