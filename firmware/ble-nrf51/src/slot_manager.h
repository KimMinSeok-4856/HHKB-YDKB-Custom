#ifndef SLOT_MANAGER_H__
#define SLOT_MANAGER_H__

#include <stdbool.h>
#include <stdint.h>
#include "ble_gap.h"
#include "device_manager.h"

void     slot_mgr_init(dm_application_instance_t app_handle);
uint8_t  slot_mgr_active_slot(void); /* returns 1..4 */
bool     slot_mgr_is_pairing(void);
bool     slot_mgr_has_bond(uint8_t slot_1_to_4);

/* Switch active slot (1..4). If pair_mode is true, clears only that slot's bond and opens pairing. */
bool     slot_mgr_select(uint8_t slot_1_to_4, bool pair_mode);

/* Apply current slot's unique Static Random MAC address (must be called while disconnected & not advertising). */
void     slot_mgr_apply_mac(void);

/* Build whitelist containing only the active slot's bonded peer (returns true if whitelist has >=1 entry). */
bool     slot_mgr_fill_whitelist(ble_gap_whitelist_t * p_wl,
                                 ble_gap_addr_t ** pp_addrs,
                                 ble_gap_irk_t  ** pp_irks);

/* Callbacks from Device Manager */
void     slot_mgr_on_bonded(const dm_handle_t * p_handle);
void     slot_mgr_clear_all(void);

#endif // SLOT_MANAGER_H__
