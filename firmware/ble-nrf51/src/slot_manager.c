#include "slot_manager.h"
#include "board_ydkb.h"
#include "pstorage.h"
#include "app_error.h"
#include <string.h>

#define SLOT_STORE_MAGIC 0x484B3453UL /* "HK4S" */

typedef struct __attribute__((aligned(4)))
{
    uint32_t magic;
    uint8_t  active_slot;                  /* 0..3 */
    uint8_t  dm_device_id[BLE_SLOT_COUNT]; /* DM_INVALID_ID (0xFF) if empty */
    uint8_t  reserved[3];
} slot_persist_t;

static dm_application_instance_t m_app_handle;
static pstorage_handle_t         m_pstorage_handle;
static bool                      m_pstorage_ready = false;
static ble_gap_addr_t            m_base_addr;
static bool                      m_pairing_mode = false;
static slot_persist_t            m_state;

/* Static storage for single-peer whitelist */
static ble_gap_addr_t m_wl_addr_buf;
static ble_gap_irk_t  m_wl_irk_buf;

static void slot_pstorage_cb(pstorage_handle_t * p_handle,
                             uint8_t             op_code,
                             uint32_t            result,
                             uint8_t           * p_data,
                             uint32_t            data_len)
{
    (void)p_handle;
    (void)op_code;
    (void)result;
    (void)p_data;
    (void)data_len;
}

static void slot_save(void)
{
    if (!m_pstorage_ready) return;
    pstorage_handle_t block;
    if (pstorage_block_identifier_get(&m_pstorage_handle, 0, &block) == NRF_SUCCESS)
    {
        (void)pstorage_update(&block, (uint8_t *)&m_state, sizeof(m_state), 0);
    }
}

void slot_mgr_init(dm_application_instance_t app_handle)
{
    m_app_handle = app_handle;
    memset(&m_base_addr, 0, sizeof(m_base_addr));
    (void)sd_ble_gap_address_get(&m_base_addr);

    pstorage_module_param_t param;
    param.block_size  = sizeof(slot_persist_t);
    param.block_count = 1;
    param.cb          = slot_pstorage_cb;

    if (pstorage_register(&param, &m_pstorage_handle) == NRF_SUCCESS)
    {
        m_pstorage_ready = true;
        pstorage_handle_t block;
        if (pstorage_block_identifier_get(&m_pstorage_handle, 0, &block) == NRF_SUCCESS)
        {
            (void)pstorage_load((uint8_t *)&m_state, &block, sizeof(m_state), 0);
        }
    }

    if (m_state.magic != SLOT_STORE_MAGIC || m_state.active_slot >= BLE_SLOT_COUNT)
    {
        m_state.magic       = SLOT_STORE_MAGIC;
        m_state.active_slot = 0;
        for (uint8_t i = 0; i < BLE_SLOT_COUNT; i++)
        {
            m_state.dm_device_id[i] = DM_INVALID_ID;
        }
        memset(m_state.reserved, 0, sizeof(m_state.reserved));
        slot_save();
    }

    m_pairing_mode = (m_state.dm_device_id[m_state.active_slot] == DM_INVALID_ID);
    slot_mgr_apply_mac();
}

uint8_t slot_mgr_active_slot(void)
{
    return (uint8_t)(m_state.active_slot + 1);
}

bool slot_mgr_is_pairing(void)
{
    return m_pairing_mode || (m_state.dm_device_id[m_state.active_slot] == DM_INVALID_ID);
}

bool slot_mgr_has_bond(uint8_t slot_1_to_4)
{
    if (slot_1_to_4 < 1 || slot_1_to_4 > BLE_SLOT_COUNT) return false;
    return m_state.dm_device_id[slot_1_to_4 - 1] != DM_INVALID_ID;
}

void slot_mgr_apply_mac(void)
{
    ble_gap_addr_t addr = m_base_addr;
    addr.addr_type      = BLE_GAP_ADDR_TYPE_RANDOM_STATIC;
    addr.addr[5]       |= 0xC0; /* Required by BLE spec for Static Random Address */
    addr.addr[0]        = (uint8_t)(m_base_addr.addr[0] + m_state.active_slot);
    (void)sd_ble_gap_address_set(BLE_GAP_ADDR_CYCLE_MODE_NONE, &addr);
}

bool slot_mgr_select(uint8_t slot_1_to_4, bool pair_mode)
{
    if (slot_1_to_4 < 1 || slot_1_to_4 > BLE_SLOT_COUNT) return false;

    uint8_t idx = (uint8_t)(slot_1_to_4 - 1);
    m_state.active_slot = idx;

    if (pair_mode)
    {
        if (m_state.dm_device_id[idx] != DM_INVALID_ID)
        {
            dm_handle_t handle;
            dm_handle_initialize(&handle);
            handle.appl_id   = m_app_handle;
            handle.device_id = m_state.dm_device_id[idx];
            (void)dm_device_delete(&handle);
            m_state.dm_device_id[idx] = DM_INVALID_ID;
        }
        m_pairing_mode = true;
    }
    else
    {
        m_pairing_mode = (m_state.dm_device_id[idx] == DM_INVALID_ID);
    }

    slot_save();
    return true;
}

bool slot_mgr_fill_whitelist(ble_gap_whitelist_t * p_wl,
                             ble_gap_addr_t ** pp_addrs,
                             ble_gap_irk_t  ** pp_irks)
{
    uint8_t dev_id = m_state.dm_device_id[m_state.active_slot];
    if (m_pairing_mode || dev_id == DM_INVALID_ID)
    {
        p_wl->addr_count = 0;
        p_wl->irk_count  = 0;
        return false;
    }

    dm_handle_t handle;
    dm_handle_initialize(&handle);
    handle.appl_id   = m_app_handle;
    handle.device_id = dev_id;

    /* Prefer peer address from DM for exact 1-slot whitelist filtering.
     * Note: macOS/iOS use Resolvable Private Addresses (IRK), so we fall back to
     * DM whitelist creation filtered to keep the slot's peer reachable. */
    memset(&m_wl_addr_buf, 0, sizeof(m_wl_addr_buf));
    if (dm_peer_addr_get(&handle, &m_wl_addr_buf) == NRF_SUCCESS)
    {
        /* If peer uses Random Static or Public address, direct 1-addr whitelist works cleanly. */
        if (m_wl_addr_buf.addr_type == BLE_GAP_ADDR_TYPE_PUBLIC ||
            m_wl_addr_buf.addr_type == BLE_GAP_ADDR_TYPE_RANDOM_STATIC)
        {
            pp_addrs[0]      = &m_wl_addr_buf;
            p_wl->pp_addrs   = pp_addrs;
            p_wl->addr_count = 1;
            p_wl->pp_irks    = pp_irks;
            p_wl->irk_count  = 0;
            return true;
        }
    }

    /* For RPA peers (iOS/macOS), use DM whitelist (Per-Slot Static Random MAC already isolates other hosts!). */
    p_wl->addr_count = BLE_GAP_WHITELIST_ADDR_MAX_COUNT;
    p_wl->irk_count  = BLE_GAP_WHITELIST_IRK_MAX_COUNT;
    p_wl->pp_addrs   = pp_addrs;
    p_wl->pp_irks    = pp_irks;
    (void)m_wl_irk_buf;

    if (dm_whitelist_create(&m_app_handle, p_wl) == NRF_SUCCESS &&
        (p_wl->addr_count > 0 || p_wl->irk_count > 0))
    {
        return true;
    }

    p_wl->addr_count = 0;
    p_wl->irk_count  = 0;
    return false;
}

void slot_mgr_on_bonded(const dm_handle_t * p_handle)
{
    if (p_handle == NULL || p_handle->device_id == DM_INVALID_ID) return;

    uint8_t idx = m_state.active_slot;
    /* Replace old bond in the same slot if a new device_id was allocated */
    if (m_state.dm_device_id[idx] != DM_INVALID_ID &&
        m_state.dm_device_id[idx] != p_handle->device_id)
    {
        dm_handle_t old_h;
        dm_handle_initialize(&old_h);
        old_h.appl_id   = m_app_handle;
        old_h.device_id = m_state.dm_device_id[idx];
        (void)dm_device_delete(&old_h);
    }

    m_state.dm_device_id[idx] = p_handle->device_id;
    m_pairing_mode = false;
    slot_save();
}

void slot_mgr_clear_all(void)
{
    (void)dm_device_delete_all(&m_app_handle);
    for (uint8_t i = 0; i < BLE_SLOT_COUNT; i++)
    {
        m_state.dm_device_id[i] = DM_INVALID_ID;
    }
    m_state.active_slot = 0;
    m_pairing_mode = true;
    slot_save();
}
