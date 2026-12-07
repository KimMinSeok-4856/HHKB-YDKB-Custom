#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "nrf.h"
#include "nrf_delay.h"
#include "nrf_gpio.h"
#include "nrf_adc.h"
#include "nordic_common.h"
#include "app_error.h"
#include "app_timer.h"
#include "ble.h"
#include "ble_hci.h"
#include "ble_srv_common.h"
#include "ble_advdata.h"
#include "ble_conn_params.h"
#include "ble_hids.h"
#include "ble_bas.h"
#include "ble_dis.h"
#include "ble_dfu.h"
#include "ble_nus.h"
#include "dfu_app_handler.h"
#include "device_manager.h"
#include "pstorage.h"
#include "softdevice_handler.h"

#include "board_ydkb.h"
#include "slot_manager.h"
#include "at_parser.h"

#define DEVICE_NAME_DEFAULT             "HHKB BLE"
#define MANUFACTURER_NAME               "HHKB-YDKB-Custom"
#define PNP_ID_VENDOR_ID_SOURCE         0x02
#define PNP_ID_VENDOR_ID                0x9D5B
#define PNP_ID_PRODUCT_ID               0x19C0
#define PNP_ID_PRODUCT_VERSION          0x0200

#define APP_TIMER_PRESCALER             0
#define APP_TIMER_OP_QUEUE_SIZE         6

#define MIN_CONN_INTERVAL               MSEC_TO_UNITS(7.5, UNIT_1_25_MS)
#define MAX_CONN_INTERVAL               MSEC_TO_UNITS(15, UNIT_1_25_MS)
#define SLAVE_LATENCY                   20
#define CONN_SUP_TIMEOUT                MSEC_TO_UNITS(4000, UNIT_10_MS)

#define FIRST_CONN_PARAMS_UPDATE_DELAY  APP_TIMER_TICKS(5000, APP_TIMER_PRESCALER)
#define NEXT_CONN_PARAMS_UPDATE_DELAY   APP_TIMER_TICKS(30000, APP_TIMER_PRESCALER)
#define MAX_CONN_PARAMS_UPDATE_COUNT    3

#define SEC_PARAM_BOND                  1
#define SEC_PARAM_MITM                  0
#define SEC_PARAM_IO_CAPABILITIES       BLE_GAP_IO_CAPS_NONE
#define SEC_PARAM_OOB                   0
#define SEC_PARAM_MIN_KEY_SIZE          7
#define SEC_PARAM_MAX_KEY_SIZE          16

#define BASE_USB_HID_SPEC_VERSION       0x0111

/* HID Report indices & IDs */
#define INPUT_REP_KB_INDEX              0
#define INPUT_REP_MOUSE_INDEX           1
#define INPUT_REP_CONSUMER_INDEX        2
#define INPUT_REP_COUNT                 3

#define OUTPUT_REP_KB_INDEX             0
#define OUTPUT_REP_COUNT                1

#define REPORT_ID_KEYBOARD              1
#define REPORT_ID_MOUSE                 2
#define REPORT_ID_CONSUMER              3

#define INPUT_REP_KB_LEN                8
#define INPUT_REP_MOUSE_LEN             5
#define INPUT_REP_CONSUMER_LEN          2
#define OUTPUT_REP_KB_LEN               1

/* Lightweight UART0 RX ring buffer */
#define UART_RX_BUF_SIZE                128
static volatile uint8_t  m_rx_buf[UART_RX_BUF_SIZE];
static volatile uint8_t  m_rx_head = 0;
static volatile uint8_t  m_rx_tail = 0;

/* BLE instances */
static ble_hids_t                m_hids;
static ble_bas_t                 m_bas;
static ble_dfu_t                 m_dfus;
static ble_nus_t                 m_nus;
static uint16_t                  m_conn_handle   = BLE_CONN_HANDLE_INVALID;
static bool                      m_in_boot_mode  = false;
static bool                      m_is_adv        = false;
static bool                      m_discoverable  = true;
static bool                      m_pending_adv   = false;
static dm_application_instance_t m_app_handle;
static uint8_t                   m_mouse_buttons = 0;
static char                      m_dev_name[24]  = DEVICE_NAME_DEFAULT;
static bool                      m_kb_pending    = false;
static uint8_t                   m_kb_pending_rpt[INPUT_REP_KB_LEN];

static void try_send_kb_report(const uint8_t report[INPUT_REP_KB_LEN])
{
    if (m_conn_handle == BLE_CONN_HANDLE_INVALID)
    {
        m_kb_pending = false;
        return;
    }
    uint32_t err;
    if (m_in_boot_mode)
    {
        err = ble_hids_boot_kb_inp_rep_send(&m_hids, INPUT_REP_KB_LEN, (uint8_t *)report);
    }
    else
    {
        err = ble_hids_inp_rep_send(&m_hids, INPUT_REP_KB_INDEX, INPUT_REP_KB_LEN, (uint8_t *)report);
    }

    if (err == BLE_ERROR_NO_TX_BUFFERS)
    {
        memcpy(m_kb_pending_rpt, report, INPUT_REP_KB_LEN);
        m_kb_pending = true;
    }
    else
    {
        m_kb_pending = false;
    }
}

/* -------------------------------------------------------------------------- */
/* Error / Assert Handlers                                                    */
/* -------------------------------------------------------------------------- */

void app_error_handler(uint32_t error_code, uint32_t line_num, const uint8_t * p_file_name)
{
    (void)error_code;
    (void)line_num;
    (void)p_file_name;
    /* Recover gracefully instead of halting permanently */
    NVIC_SystemReset();
}

void assert_nrf_callback(uint16_t line_num, const uint8_t * p_file_name)
{
    app_error_handler(0xDEADBEEF, line_num, p_file_name);
}

static void service_error_handler(uint32_t nrf_error)
{
    if (nrf_error != NRF_ERROR_INVALID_STATE &&
        nrf_error != BLE_ERROR_NO_TX_BUFFERS &&
        nrf_error != BLE_ERROR_GATTS_SYS_ATTR_MISSING)
    {
        APP_ERROR_HANDLER(nrf_error);
    }
}

/* -------------------------------------------------------------------------- */
/* UART0 Lightweight Driver (Verified pins: RX=P0.11, TX=P0.09)               */
/* -------------------------------------------------------------------------- */

static uint32_t baud_to_reg(uint32_t baud)
{
    switch (baud)
    {
        case 9600:   return UART_BAUDRATE_BAUDRATE_Baud9600;
        case 19200:  return UART_BAUDRATE_BAUDRATE_Baud19200;
        case 38400:  return UART_BAUDRATE_BAUDRATE_Baud38400;
        case 57600:  return UART_BAUDRATE_BAUDRATE_Baud57600;
        case 76800:  return UART_BAUDRATE_BAUDRATE_Baud76800;
        case 115200: return UART_BAUDRATE_BAUDRATE_Baud115200;
        default:     return UART_BAUDRATE_BAUDRATE_Baud76800;
    }
}

static void uart0_init(uint32_t baud)
{
    NRF_UART0->ENABLE        = UART_ENABLE_ENABLE_Disabled;
    NRF_UART0->TASKS_STOPRX  = 1;
    NRF_UART0->TASKS_STOPTX  = 1;

    nrf_gpio_cfg_output(YDKB_UART_TX_PIN);
    nrf_gpio_pin_set(YDKB_UART_TX_PIN);
    nrf_gpio_cfg_input(YDKB_UART_RX_PIN, NRF_GPIO_PIN_PULLUP);

    NRF_UART0->PSELTXD       = YDKB_UART_TX_PIN;
    NRF_UART0->PSELRXD       = YDKB_UART_RX_PIN;
    NRF_UART0->PSELRTS       = 0xFFFFFFFFUL;
    NRF_UART0->PSELCTS       = 0xFFFFFFFFUL;
    NRF_UART0->CONFIG        = 0; /* No HWFC, no parity */
    NRF_UART0->BAUDRATE      = baud_to_reg(baud);

    NRF_UART0->EVENTS_RXDRDY = 0;
    NRF_UART0->EVENTS_TXDRDY = 0;
    NRF_UART0->EVENTS_ERROR  = 0;
    NRF_UART0->ERRORSRC      = 0x0F;

    NRF_UART0->INTENCLR      = 0xFFFFFFFFUL;
    NRF_UART0->INTENSET      = UART_INTENSET_RXDRDY_Msk | UART_INTENSET_ERROR_Msk;

    NRF_UART0->ENABLE        = UART_ENABLE_ENABLE_Enabled;
    NRF_UART0->TASKS_STARTRX = 1;
    NRF_UART0->TASKS_STARTTX = 1;

    (void)sd_nvic_SetPriority(UART0_IRQn, NRF_APP_PRIORITY_LOW);
    (void)sd_nvic_ClearPendingIRQ(UART0_IRQn);
    (void)sd_nvic_EnableIRQ(UART0_IRQn);
}

void UART0_IRQHandler(void)
{
    if (NRF_UART0->EVENTS_ERROR)
    {
        NRF_UART0->EVENTS_ERROR = 0;
        NRF_UART0->ERRORSRC     = 0x0F;
    }
    if (NRF_UART0->EVENTS_RXDRDY)
    {
        NRF_UART0->EVENTS_RXDRDY = 0;
        uint8_t c    = (uint8_t)NRF_UART0->RXD;
        uint8_t next = (uint8_t)((m_rx_head + 1) & (UART_RX_BUF_SIZE - 1));
        if (next != m_rx_tail)
        {
            m_rx_buf[m_rx_head] = c;
            m_rx_head           = next;
        }
    }
}

static void uart0_write_str(const char * s)
{
    while (*s)
    {
        NRF_UART0->EVENTS_TXDRDY = 0;
        NRF_UART0->TXD           = (uint8_t)(*s++);
        uint32_t guard           = 20000;
        while (!NRF_UART0->EVENTS_TXDRDY && --guard) {}
    }
}

/* -------------------------------------------------------------------------- */
/* ADC Battery Reader (YDKB AT+HWADC=6 compatible)                            */
/* -------------------------------------------------------------------------- */

static uint16_t adc_read_channel(uint8_t ch)
{
    nrf_adc_config_input_t input = YDKB_BATT_ADC_INPUT;
    switch (ch)
    {
        case 0: input = NRF_ADC_CONFIG_INPUT_0; break;
        case 1: input = NRF_ADC_CONFIG_INPUT_1; break;
        case 2: input = NRF_ADC_CONFIG_INPUT_2; break;
        case 3: input = NRF_ADC_CONFIG_INPUT_3; break;
        case 4: input = NRF_ADC_CONFIG_INPUT_4; break;
        case 5: input = NRF_ADC_CONFIG_INPUT_5; break;
        case 6: input = NRF_ADC_CONFIG_INPUT_6; break;
        case 7: input = NRF_ADC_CONFIG_INPUT_7; break;
        default: input = YDKB_BATT_ADC_INPUT; break;
    }

    const nrf_adc_config_t cfg = {
        .resolution = NRF_ADC_CONFIG_RES_10BIT,
        .scaling    = NRF_ADC_CONFIG_SCALING_INPUT_ONE_THIRD,
        .reference  = NRF_ADC_CONFIG_REF_VBG
    };
    nrf_adc_configure((nrf_adc_config_t *)&cfg);
    return (uint16_t)nrf_adc_convert_single(input);
}

/* -------------------------------------------------------------------------- */
/* Advertising (Per-Slot Static Random MAC + Whitelist / Pairing)             */
/* -------------------------------------------------------------------------- */

static void advertising_stop(void)
{
    if (m_is_adv)
    {
        (void)sd_ble_gap_adv_stop();
        m_is_adv = false;
    }
}

static void advertising_start_slot(bool allow_discoverable)
{
    if (m_conn_handle != BLE_CONN_HANDLE_INVALID) return;

    advertising_stop();

    /* Apply this slot's unique Static Random MAC address */
    slot_mgr_apply_mac();

    /* Build advertising data */
    ble_advdata_t advdata;
    ble_uuid_t    adv_uuids[] = {{BLE_UUID_HUMAN_INTERFACE_DEVICE_SERVICE, BLE_UUID_TYPE_BLE}};
    memset(&advdata, 0, sizeof(advdata));

    advdata.name_type               = BLE_ADVDATA_FULL_NAME;
    advdata.include_appearance      = true;
    advdata.uuids_complete.uuid_cnt = sizeof(adv_uuids) / sizeof(adv_uuids[0]);
    advdata.uuids_complete.p_uuids  = adv_uuids;

    ble_gap_adv_params_t adv_params;
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.type        = BLE_GAP_ADV_TYPE_ADV_IND;
    adv_params.p_peer_addr = NULL;
    adv_params.interval    = MSEC_TO_UNITS(40, UNIT_0_625_MS);
    adv_params.timeout     = 0; /* Advertise continuously until connected or ATmega powers off BLE */

    ble_gap_whitelist_t whitelist;
    ble_gap_addr_t    * p_wl_addrs[BLE_GAP_WHITELIST_ADDR_MAX_COUNT];
    ble_gap_irk_t     * p_wl_irks[BLE_GAP_WHITELIST_IRK_MAX_COUNT];

    bool use_whitelist = (!slot_mgr_is_pairing()) &&
                         slot_mgr_fill_whitelist(&whitelist, p_wl_addrs, p_wl_irks);

    if (use_whitelist)
    {
        advdata.flags       = BLE_GAP_ADV_FLAG_BR_EDR_NOT_SUPPORTED;
        adv_params.fp       = BLE_GAP_ADV_FP_FILTER_BOTH;
        adv_params.p_whitelist = &whitelist;
    }
    else
    {
        advdata.flags = allow_discoverable
                            ? BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE
                            : BLE_GAP_ADV_FLAG_BR_EDR_NOT_SUPPORTED;
        adv_params.fp = BLE_GAP_ADV_FP_ANY;
    }

    (void)ble_advdata_set(&advdata, NULL);
    if (sd_ble_gap_adv_start(&adv_params) == NRF_SUCCESS)
    {
        m_is_adv = true;
    }
}

/* -------------------------------------------------------------------------- */
/* GAP / Services Initialization                                              */
/* -------------------------------------------------------------------------- */

static void gap_params_init(void)
{
    uint32_t                err_code;
    ble_gap_conn_params_t   gap_conn_params;
    ble_gap_conn_sec_mode_t sec_mode;

    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&sec_mode);
    err_code = sd_ble_gap_device_name_set(&sec_mode, (const uint8_t *)m_dev_name, strlen(m_dev_name));
    APP_ERROR_CHECK(err_code);

    err_code = sd_ble_gap_appearance_set(BLE_APPEARANCE_HID_KEYBOARD);
    APP_ERROR_CHECK(err_code);

    memset(&gap_conn_params, 0, sizeof(gap_conn_params));
    gap_conn_params.min_conn_interval = MIN_CONN_INTERVAL;
    gap_conn_params.max_conn_interval = MAX_CONN_INTERVAL;
    gap_conn_params.slave_latency     = SLAVE_LATENCY;
    gap_conn_params.conn_sup_timeout  = CONN_SUP_TIMEOUT;

    err_code = sd_ble_gap_ppcp_set(&gap_conn_params);
    APP_ERROR_CHECK(err_code);
}

static void dis_init(void)
{
    uint32_t         err_code;
    ble_dis_init_t   dis_init_obj;
    ble_dis_pnp_id_t pnp_id;

    pnp_id.vendor_id_source = PNP_ID_VENDOR_ID_SOURCE;
    pnp_id.vendor_id        = PNP_ID_VENDOR_ID;
    pnp_id.product_id       = PNP_ID_PRODUCT_ID;
    pnp_id.product_version  = PNP_ID_PRODUCT_VERSION;

    memset(&dis_init_obj, 0, sizeof(dis_init_obj));
    ble_srv_ascii_to_utf8(&dis_init_obj.manufact_name_str, MANUFACTURER_NAME);
    dis_init_obj.p_pnp_id = &pnp_id;
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&dis_init_obj.dis_attr_md.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&dis_init_obj.dis_attr_md.write_perm);

    err_code = ble_dis_init(&dis_init_obj);
    APP_ERROR_CHECK(err_code);
}

static void bas_init(void)
{
    uint32_t       err_code;
    ble_bas_init_t bas_init_obj;

    memset(&bas_init_obj, 0, sizeof(bas_init_obj));
    bas_init_obj.evt_handler          = NULL;
    bas_init_obj.support_notification = true;
    bas_init_obj.p_report_ref         = NULL;
    bas_init_obj.initial_batt_level   = 100;

    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&bas_init_obj.battery_level_char_attr_md.cccd_write_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&bas_init_obj.battery_level_char_attr_md.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&bas_init_obj.battery_level_char_attr_md.write_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&bas_init_obj.battery_level_report_read_perm);

    err_code = ble_bas_init(&m_bas, &bas_init_obj);
    APP_ERROR_CHECK(err_code);
}

static void on_hids_evt(ble_hids_t * p_hids, ble_hids_evt_t * p_evt)
{
    (void)p_hids;
    switch (p_evt->evt_type)
    {
        case BLE_HIDS_EVT_BOOT_MODE_ENTERED:
            m_in_boot_mode = true;
            break;
        case BLE_HIDS_EVT_REPORT_MODE_ENTERED:
            m_in_boot_mode = false;
            break;
        default:
            break;
    }
}

static void hids_init(void)
{
    uint32_t                   err_code;
    ble_hids_init_t            hids_init_obj;
    ble_hids_inp_rep_init_t    input_report_array[INPUT_REP_COUNT];
    ble_hids_outp_rep_init_t   output_report_array[OUTPUT_REP_COUNT];
    ble_hids_inp_rep_init_t  * p_inp;
    ble_hids_outp_rep_init_t * p_outp;

    /* Composite HID Report Map:
     *   Report ID 1: Keyboard (8 bytes, supports Usage up to 0xFF incl. F13-F24 & JIS/KR keys)
     *   Report ID 2: Mouse (5 bytes: buttons, x, y, wheel, pan)
     *   Report ID 3: Consumer Control (2 bytes: 16-bit usage 0x0000..0x03FF)
     */
    static uint8_t report_map_data[] = {
        /* Keyboard */
        0x05, 0x01,       // Usage Page (Generic Desktop)
        0x09, 0x06,       // Usage (Keyboard)
        0xA1, 0x01,       // Collection (Application)
        0x85, REPORT_ID_KEYBOARD,
        0x05, 0x07,       //   Usage Page (Key Codes)
        0x19, 0xE0,       //   Usage Min (224)
        0x29, 0xE7,       //   Usage Max (231)
        0x15, 0x00,       //   Logical Min (0)
        0x25, 0x01,       //   Logical Max (1)
        0x75, 0x01,       //   Report Size (1)
        0x95, 0x08,       //   Report Count (8)
        0x81, 0x02,       //   Input (Data, Variable, Absolute) - Modifier byte
        0x95, 0x01,       //   Report Count (1)
        0x75, 0x08,       //   Report Size (8)
        0x81, 0x01,       //   Input (Constant) - Reserved byte
        0x95, 0x05,       //   Report Count (5)
        0x75, 0x01,       //   Report Size (1)
        0x05, 0x08,       //   Usage Page (LEDs)
        0x19, 0x01,       //   Usage Min (1)
        0x29, 0x05,       //   Usage Max (5)
        0x91, 0x02,       //   Output (Data, Variable, Absolute) - LED report
        0x95, 0x01,       //   Report Count (1)
        0x75, 0x03,       //   Report Size (3)
        0x91, 0x01,       //   Output (Constant) - LED padding
        0x95, 0x06,       //   Report Count (6)
        0x75, 0x08,       //   Report Size (8)
        0x15, 0x00,       //   Logical Min (0)
        0x26, 0xFF, 0x00, //   Logical Max (255)
        0x05, 0x07,       //   Usage Page (Key Codes)
        0x19, 0x00,       //   Usage Min (0)
        0x29, 0xFF,       //   Usage Max (255)
        0x81, 0x00,       //   Input (Data, Array) - 6 key array
        0xC0,             // End Collection

        /* Mouse */
        0x05, 0x01,       // Usage Page (Generic Desktop)
        0x09, 0x02,       // Usage (Mouse)
        0xA1, 0x01,       // Collection (Application)
        0x85, REPORT_ID_MOUSE,
        0x09, 0x01,       //   Usage (Pointer)
        0xA1, 0x00,       //   Collection (Physical)
        0x05, 0x09,       //     Usage Page (Buttons)
        0x19, 0x01,       //     Usage Min (1)
        0x29, 0x05,       //     Usage Max (5)
        0x15, 0x00,       //     Logical Min (0)
        0x25, 0x01,       //     Logical Max (1)
        0x95, 0x05,       //     Report Count (5)
        0x75, 0x01,       //     Report Size (1)
        0x81, 0x02,       //     Input (Data, Variable, Absolute)
        0x95, 0x01,       //     Report Count (1)
        0x75, 0x03,       //     Report Size (3)
        0x81, 0x01,       //     Input (Constant)
        0x05, 0x01,       //     Usage Page (Generic Desktop)
        0x09, 0x30,       //     Usage (X)
        0x09, 0x31,       //     Usage (Y)
        0x09, 0x38,       //     Usage (Wheel)
        0x15, 0x81,       //     Logical Min (-127)
        0x25, 0x7F,       //     Logical Max (127)
        0x75, 0x08,       //     Report Size (8)
        0x95, 0x03,       //     Report Count (3)
        0x81, 0x06,       //     Input (Data, Variable, Relative)
        0x05, 0x0C,       //     Usage Page (Consumer)
        0x0A, 0x38, 0x02, //     Usage (AC Pan)
        0x15, 0x81,       //     Logical Min (-127)
        0x25, 0x7F,       //     Logical Max (127)
        0x75, 0x08,       //     Report Size (8)
        0x95, 0x01,       //     Report Count (1)
        0x81, 0x06,       //     Input (Data, Variable, Relative)
        0xC0,             //   End Collection
        0xC0,             // End Collection

        /* Consumer Control */
        0x05, 0x0C,       // Usage Page (Consumer)
        0x09, 0x01,       // Usage (Consumer Control)
        0xA1, 0x01,       // Collection (Application)
        0x85, REPORT_ID_CONSUMER,
        0x15, 0x00,       //   Logical Min (0)
        0x26, 0xFF, 0x03, //   Logical Max (0x03FF)
        0x19, 0x00,       //   Usage Min (0)
        0x2A, 0xFF, 0x03, //   Usage Max (0x03FF)
        0x75, 0x10,       //   Report Size (16)
        0x95, 0x01,       //   Report Count (1)
        0x81, 0x00,       //   Input (Data, Array)
        0xC0              // End Collection
    };

    memset(input_report_array, 0, sizeof(input_report_array));
    memset(output_report_array, 0, sizeof(output_report_array));

    /* Input 0: Keyboard */
    p_inp = &input_report_array[INPUT_REP_KB_INDEX];
    p_inp->max_len             = INPUT_REP_KB_LEN;
    p_inp->rep_ref.report_id   = REPORT_ID_KEYBOARD;
    p_inp->rep_ref.report_type = BLE_HIDS_REP_TYPE_INPUT;
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&p_inp->security_mode.cccd_write_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&p_inp->security_mode.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&p_inp->security_mode.write_perm);

    /* Input 1: Mouse */
    p_inp = &input_report_array[INPUT_REP_MOUSE_INDEX];
    p_inp->max_len             = INPUT_REP_MOUSE_LEN;
    p_inp->rep_ref.report_id   = REPORT_ID_MOUSE;
    p_inp->rep_ref.report_type = BLE_HIDS_REP_TYPE_INPUT;
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&p_inp->security_mode.cccd_write_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&p_inp->security_mode.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&p_inp->security_mode.write_perm);

    /* Input 2: Consumer Control */
    p_inp = &input_report_array[INPUT_REP_CONSUMER_INDEX];
    p_inp->max_len             = INPUT_REP_CONSUMER_LEN;
    p_inp->rep_ref.report_id   = REPORT_ID_CONSUMER;
    p_inp->rep_ref.report_type = BLE_HIDS_REP_TYPE_INPUT;
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&p_inp->security_mode.cccd_write_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&p_inp->security_mode.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&p_inp->security_mode.write_perm);

    /* Output 0: Keyboard LEDs */
    p_outp = &output_report_array[OUTPUT_REP_KB_INDEX];
    p_outp->max_len             = OUTPUT_REP_KB_LEN;
    p_outp->rep_ref.report_id   = REPORT_ID_KEYBOARD;
    p_outp->rep_ref.report_type = BLE_HIDS_REP_TYPE_OUTPUT;
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&p_outp->security_mode.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&p_outp->security_mode.write_perm);

    memset(&hids_init_obj, 0, sizeof(hids_init_obj));
    hids_init_obj.evt_handler                    = on_hids_evt;
    hids_init_obj.error_handler                  = service_error_handler;
    hids_init_obj.is_kb                          = true;
    hids_init_obj.is_mouse                       = false;
    hids_init_obj.inp_rep_count                  = INPUT_REP_COUNT;
    hids_init_obj.p_inp_rep_array                = input_report_array;
    hids_init_obj.outp_rep_count                 = OUTPUT_REP_COUNT;
    hids_init_obj.p_outp_rep_array               = output_report_array;
    hids_init_obj.rep_map.data_len               = sizeof(report_map_data);
    hids_init_obj.rep_map.p_data                 = report_map_data;
    hids_init_obj.hid_information.bcd_hid        = BASE_USB_HID_SPEC_VERSION;
    hids_init_obj.hid_information.b_country_code = 0;
    hids_init_obj.hid_information.flags          = HID_INFO_FLAG_REMOTE_WAKE_MSK | HID_INFO_FLAG_NORMALLY_CONNECTABLE_MSK;

    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&hids_init_obj.rep_map.security_mode.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&hids_init_obj.rep_map.security_mode.write_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&hids_init_obj.hid_information.security_mode.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&hids_init_obj.hid_information.security_mode.write_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&hids_init_obj.security_mode_boot_kb_inp_rep.cccd_write_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&hids_init_obj.security_mode_boot_kb_inp_rep.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&hids_init_obj.security_mode_boot_kb_inp_rep.write_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&hids_init_obj.security_mode_boot_kb_outp_rep.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&hids_init_obj.security_mode_boot_kb_outp_rep.write_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&hids_init_obj.security_mode_protocol.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&hids_init_obj.security_mode_protocol.write_perm);
    BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&hids_init_obj.security_mode_ctrl_point.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_ENC_NO_MITM(&hids_init_obj.security_mode_ctrl_point.write_perm);

    err_code = ble_hids_init(&m_hids, &hids_init_obj);
    APP_ERROR_CHECK(err_code);
}

static void dfu_reset_prepare(void)
{
    if (m_conn_handle != BLE_CONN_HANDLE_INVALID)
    {
        (void)sd_ble_gap_disconnect(m_conn_handle, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
    }
    advertising_stop();
    (void)ble_conn_params_stop();
}

static void nus_data_handler(ble_nus_t * p_nus, uint8_t * p_data, uint16_t length)
{
    (void)p_nus;
    if (length == 0 || length > 16) return;

    /* Forward raw config frame to ATmega32U4 over UART as "~<HEX>\n" */
    static const char hex[] = "0123456789ABCDEF";
    char frame[40];
    uint8_t pos = 0;
    frame[pos++] = '~';
    for (uint16_t i = 0; i < length; i++)
    {
        frame[pos++] = hex[(p_data[i] >> 4) & 0x0F];
        frame[pos++] = hex[p_data[i] & 0x0F];
    }
    frame[pos++] = '\n';
    frame[pos]   = '\0';
    uart0_write_str(frame);
}

static void nus_service_init(void)
{
    ble_nus_init_t nus_init;
    memset(&nus_init, 0, sizeof(nus_init));
    nus_init.data_handler = nus_data_handler;
    uint32_t err_code     = ble_nus_init(&m_nus, &nus_init);
    APP_ERROR_CHECK(err_code);
}

static void dfu_service_init(void)
{
    ble_dfu_init_t dfus_init;
    memset(&dfus_init, 0, sizeof(dfus_init));
    dfus_init.evt_handler   = dfu_app_on_dfu_evt;
    dfus_init.error_handler = service_error_handler;
    dfus_init.revision      = 0x0001;
    uint32_t err_code       = ble_dfu_init(&m_dfus, &dfus_init);
    APP_ERROR_CHECK(err_code);
    dfu_app_reset_prepare_set(dfu_reset_prepare);
    dfu_app_dm_appl_instance_set(m_app_handle);
}

/* -------------------------------------------------------------------------- */
/* Device Manager & BLE Event Dispatch                                        */
/* -------------------------------------------------------------------------- */

static uint32_t device_manager_evt_handler(dm_handle_t const * p_handle,
                                           dm_event_t const  * p_event,
                                           ret_code_t          event_result)
{
    if (event_result == NRF_SUCCESS)
    {
        switch (p_event->event_id)
        {
            case DM_EVT_SECURITY_SETUP_COMPLETE:
            case DM_EVT_LINK_SECURED:
                slot_mgr_on_bonded(p_handle);
                break;
            default:
                break;
        }
    }
    return NRF_SUCCESS;
}

static void device_manager_init(void)
{
    uint32_t               err_code;
    dm_init_param_t        init_param;
    dm_application_param_t register_param;

    err_code = pstorage_init();
    APP_ERROR_CHECK(err_code);

    memset(&init_param, 0, sizeof(init_param));
    init_param.clear_persistent_data = false;
    err_code = dm_init(&init_param);
    APP_ERROR_CHECK(err_code);

    memset(&register_param.sec_param, 0, sizeof(ble_gap_sec_params_t));
    register_param.sec_param.bond         = SEC_PARAM_BOND;
    register_param.sec_param.mitm         = SEC_PARAM_MITM;
    register_param.sec_param.io_caps      = SEC_PARAM_IO_CAPABILITIES;
    register_param.sec_param.oob          = SEC_PARAM_OOB;
    register_param.sec_param.min_key_size = SEC_PARAM_MIN_KEY_SIZE;
    register_param.sec_param.max_key_size = SEC_PARAM_MAX_KEY_SIZE;
    register_param.evt_handler            = device_manager_evt_handler;
    register_param.service_type           = DM_PROTOCOL_CNTXT_GATT_SRVR_ID;

    err_code = dm_register(&m_app_handle, &register_param);
    APP_ERROR_CHECK(err_code);
}

static void on_ble_evt(ble_evt_t * p_ble_evt)
{
    switch (p_ble_evt->header.evt_id)
    {
        case BLE_GAP_EVT_CONNECTED:
            m_conn_handle = p_ble_evt->evt.gap_evt.conn_handle;
            m_is_adv      = false;
            m_pending_adv = false;
            break;

        case BLE_EVT_TX_COMPLETE:
            if (m_kb_pending)
            {
                try_send_kb_report(m_kb_pending_rpt);
            }
            break;

        case BLE_GAP_EVT_DISCONNECTED:
            m_conn_handle = BLE_CONN_HANDLE_INVALID;
            m_kb_pending  = false;
            m_pending_adv = true;
            break;

        case BLE_GATTC_EVT_TIMEOUT:
        case BLE_GATTS_EVT_TIMEOUT:
            if (m_conn_handle != BLE_CONN_HANDLE_INVALID)
            {
                (void)sd_ble_gap_disconnect(m_conn_handle, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
            }
            break;

        default:
            break;
    }
}

static void ble_evt_dispatch(ble_evt_t * p_ble_evt)
{
    dm_ble_evt_handler(p_ble_evt);
    on_ble_evt(p_ble_evt);
    ble_conn_params_on_ble_evt(p_ble_evt);
    ble_hids_on_ble_evt(&m_hids, p_ble_evt);
    ble_bas_on_ble_evt(&m_bas, p_ble_evt);
    ble_dfu_on_ble_evt(&m_dfus, p_ble_evt);
    ble_nus_on_ble_evt(&m_nus, p_ble_evt);
}

static void sys_evt_dispatch(uint32_t sys_evt)
{
    pstorage_sys_event_handler(sys_evt);
}

static void ble_stack_init(void)
{
    uint32_t err_code;
    SOFTDEVICE_HANDLER_INIT(YDKB_LFCLK_SOURCE, NULL);

    ble_enable_params_t ble_enable_params;
    memset(&ble_enable_params, 0, sizeof(ble_enable_params));
    ble_enable_params.gatts_enable_params.service_changed = 1;
    err_code = sd_ble_enable(&ble_enable_params);
    APP_ERROR_CHECK(err_code);

    err_code = softdevice_ble_evt_handler_set(ble_evt_dispatch);
    APP_ERROR_CHECK(err_code);

    err_code = softdevice_sys_evt_handler_set(sys_evt_dispatch);
    APP_ERROR_CHECK(err_code);
}

/* -------------------------------------------------------------------------- */
/* AT Parser Callbacks                                                        */
/* -------------------------------------------------------------------------- */

static void cb_send_keyboard(const uint8_t report[8])
{
    try_send_kb_report(report);
}

static void cb_send_mouse(int8_t x, int8_t y, int8_t v, int8_t h)
{
    if (m_conn_handle == BLE_CONN_HANDLE_INVALID) return;
    uint8_t rpt[INPUT_REP_MOUSE_LEN] = {
        m_mouse_buttons,
        (uint8_t)x,
        (uint8_t)y,
        (uint8_t)v,
        (uint8_t)h
    };
    (void)ble_hids_inp_rep_send(&m_hids, INPUT_REP_MOUSE_INDEX, INPUT_REP_MOUSE_LEN, rpt);
}

static void cb_send_mouse_btn(uint8_t buttons)
{
    m_mouse_buttons = buttons;
    cb_send_mouse(0, 0, 0, 0);
}

static void cb_send_consumer(uint16_t usage)
{
    if (m_conn_handle == BLE_CONN_HANDLE_INVALID) return;
    uint8_t rpt[INPUT_REP_CONSUMER_LEN] = {
        (uint8_t)(usage & 0xFF),
        (uint8_t)((usage >> 8) & 0xFF)
    };
    (void)ble_hids_inp_rep_send(&m_hids, INPUT_REP_CONSUMER_INDEX, INPUT_REP_CONSUMER_LEN, rpt);
}

static bool cb_is_connected(void)
{
    return (m_conn_handle != BLE_CONN_HANDLE_INVALID);
}

static void cb_disconnect(void)
{
    if (m_conn_handle != BLE_CONN_HANDLE_INVALID)
    {
        (void)sd_ble_gap_disconnect(m_conn_handle, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
    }
    else
    {
        m_pending_adv = true;
    }
}

static void cb_start_adv(bool discoverable)
{
    m_discoverable = discoverable;
    if (m_conn_handle == BLE_CONN_HANDLE_INVALID)
    {
        advertising_start_slot(discoverable);
    }
}

static void cb_del_bonds(void)
{
    slot_mgr_clear_all();
    cb_disconnect();
}

static void cb_set_dev_name(const char * name)
{
    if (!name || !name[0]) return;
    strncpy(m_dev_name, name, sizeof(m_dev_name) - 1);
    m_dev_name[sizeof(m_dev_name) - 1] = '\0';
    ble_gap_conn_sec_mode_t sec_mode;
    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&sec_mode);
    (void)sd_ble_gap_device_name_set(&sec_mode, (const uint8_t *)m_dev_name, strlen(m_dev_name));
}

static void cb_set_tx_power(int8_t dbm)
{
    (void)sd_ble_gap_tx_power_set(dbm);
}

static void cb_set_baudrate(uint32_t baud)
{
    nrf_delay_ms(5);
    uart0_init(baud);
}

static void cb_update_battery(uint8_t pct)
{
    if (pct > 100) pct = 100;
    (void)ble_bas_battery_level_update(&m_bas, pct);
}

static bool cb_select_slot(uint8_t slot, bool pair_mode)
{
    if (!slot_mgr_select(slot, pair_mode)) return false;
    m_discoverable = true;
    if (m_conn_handle != BLE_CONN_HANDLE_INVALID)
    {
        (void)sd_ble_gap_disconnect(m_conn_handle, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
    }
    else
    {
        m_pending_adv = true;
    }
    return true;
}

static void cb_enter_dfu(void)
{
    dfu_reset_prepare();
    (void)sd_power_gpregret_set(BOOTLOADER_DFU_START);
    nrf_delay_ms(20);
    (void)sd_nvic_SystemReset();
}

static void cb_sys_reset(void)
{
    nrf_delay_ms(20);
    (void)sd_nvic_SystemReset();
}

static void cb_send_cfg_resp(const uint8_t * data, uint8_t len)
{
    if (m_conn_handle == BLE_CONN_HANDLE_INVALID || len == 0 || len > 20) return;
    uint8_t buf[20];
    memcpy(buf, data, len);
    /* Always stamp ground-truth active BLE slot & connection state on GET_STATE (0xF0 0x01) */
    if (len >= 4 && buf[0] == 0xF0 && buf[1] == 0x01)
    {
        buf[2] = slot_mgr_active_slot();
        buf[3] = 1;
    }
    (void)ble_nus_string_send(&m_nus, buf, len);
}

/* -------------------------------------------------------------------------- */
/* Main                                                                       */
/* -------------------------------------------------------------------------- */

int main(void)
{
    APP_TIMER_INIT(APP_TIMER_PRESCALER, APP_TIMER_OP_QUEUE_SIZE, false);

    ble_stack_init();
    device_manager_init();
    slot_mgr_init(m_app_handle);
    gap_params_init();
    dis_init();
    bas_init();
    hids_init();
    nus_service_init();
    dfu_service_init();

    ble_conn_params_init_t cp_init;
    memset(&cp_init, 0, sizeof(cp_init));
    cp_init.first_conn_params_update_delay = FIRST_CONN_PARAMS_UPDATE_DELAY;
    cp_init.next_conn_params_update_delay  = NEXT_CONN_PARAMS_UPDATE_DELAY;
    cp_init.max_conn_params_update_count   = MAX_CONN_PARAMS_UPDATE_COUNT;
    cp_init.start_on_notify_cccd_handle    = BLE_GATT_HANDLE_INVALID;
    cp_init.disconnect_on_fail             = false;
    cp_init.error_handler                  = service_error_handler;
    APP_ERROR_CHECK(ble_conn_params_init(&cp_init));

    const at_callbacks_t at_cb = {
        .send_keyboard  = cb_send_keyboard,
        .send_mouse     = cb_send_mouse,
        .send_mouse_btn = cb_send_mouse_btn,
        .send_consumer  = cb_send_consumer,
        .is_connected   = cb_is_connected,
        .disconnect     = cb_disconnect,
        .start_adv      = cb_start_adv,
        .del_bonds      = cb_del_bonds,
        .set_dev_name   = cb_set_dev_name,
        .set_tx_power   = cb_set_tx_power,
        .set_baudrate   = cb_set_baudrate,
        .read_adc       = adc_read_channel,
        .update_battery = cb_update_battery,
        .select_slot    = cb_select_slot,
        .active_slot    = slot_mgr_active_slot,
        .enter_dfu      = cb_enter_dfu,
        .sys_reset      = cb_sys_reset,
        .send_cfg_resp  = cb_send_cfg_resp,
        .uart_write_str = uart0_write_str
    };
    at_parser_init(&at_cb);

    /* Boot at 76800 bps directly matching YDKB ATmega32U4 runtime baudrate */
    uart0_init(76800);
    (void)sd_ble_gap_tx_power_set(4);

    advertising_start_slot(true);

    for (;;)
    {
        /* Drain UART RX ring buffer */
        while (m_rx_tail != m_rx_head)
        {
            uint8_t c = m_rx_buf[m_rx_tail];
            m_rx_tail = (uint8_t)((m_rx_tail + 1) & (UART_RX_BUF_SIZE - 1));
            at_parser_feed_char(c);
        }

        /* Restart advertising after disconnect or slot switch */
        if (m_pending_adv && m_conn_handle == BLE_CONN_HANDLE_INVALID)
        {
            m_pending_adv = false;
            advertising_start_slot(m_discoverable);
        }

        (void)sd_app_evt_wait();
    }
}
