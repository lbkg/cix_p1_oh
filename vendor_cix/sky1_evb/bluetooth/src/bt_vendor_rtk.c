/******************************************************************************
 *
 *  Copyright (C) 2009-2018 Realtek Corporation
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at:
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *
 ******************************************************************************/

/******************************************************************************
 *
 *  Filename:      bt_vendor_rtk.c
 *
 *  Description:   Realtek vendor specific library implementation
 *
 ******************************************************************************/

#undef NDEBUG
#define LOG_TAG "libbt_vendor"
#define RTKBT_RELEASE_NAME "20220111_BT_ANDROID_11.0"
#include <utils/Log.h>
#include "bt_vendor_rtk.h"
#include "upio.h"
#include "userial_vendor.h"
#include "hci_h5_int.h"
bt_vendor_callbacks_t *bt_vendor_cbacks = NULL;
uint8_t vnd_local_bd_addr[6]={0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

#define DEVICE_NODE_MAX_LEN     512

extern unsigned int rtkbt_h5logfilter;
unsigned int h5_log_enable = 0;
extern bool rtk_btsnoop_dump;
extern bool rtk_btsnoop_net_dump;
extern bool rtk_btsnoop_save_log;
extern char rtk_btsnoop_path[256];
extern uint8_t coex_log_enable;
extern int hci_firmware_log_fd;
bool rtkbt_auto_restart = false;
bool rtkbt_capture_fw_log = false;

static char rtkbt_device_node[DEVICE_NODE_MAX_LEN] = {0};
char rtkbt_transtype = 0;

static void load_rtkbt_conf()
{
    char *split;
    memset(rtkbt_device_node, 0, sizeof(rtkbt_device_node));

    strcpy(rtkbt_device_node,"/dev/rtkbt_dev");

    rtkbt_transtype |= RTKBT_TRANS_USB;
    rtkbt_transtype |= RTKBT_TRANS_H4;
}    

static void rtkbt_stack_conf_cleanup()
{
    rtkbt_h5logfilter = 0;
    h5_log_enable = 0;
    rtk_btsnoop_dump = false;
    rtk_btsnoop_net_dump = false;
}

static void load_rtkbt_stack_conf()
{
    rtkbt_h5logfilter = 1;
    h5_log_enable = 0;
    rtk_btsnoop_net_dump = false;
    rtk_btsnoop_dump = false;
    sprintf(rtk_btsnoop_path, "%s", "/data/vendor/bluetooth/btsnoop_hci_rtk.cfa");
    coex_log_enable = 0;
    rtkbt_auto_restart = true;
    rtkbt_capture_fw_log = false;
}

static void byte_reverse(unsigned char* data, int len)
{
    int i;
    int tmp;

    for(i = 0; i < len/2; i++) {
        tmp = len - i - 1;
        data[i] ^= data[tmp];
        data[tmp] ^= data[i];
        data[i] ^= data[tmp];
    }
}

static int init(const bt_vendor_callbacks_t *p_cb, unsigned char *local_bdaddr)
{
    char value[100];

    HILOGI("init, bdaddr:%02x%02x:%02x%02x:%02x%02x", local_bdaddr[0], local_bdaddr[1], local_bdaddr[2],
        local_bdaddr[3], local_bdaddr[4], local_bdaddr[5]);

    if (p_cb == NULL) {
        HILOGE("init failed with no user callbacks!");
        return -1;
    }

    load_rtkbt_conf();
    load_rtkbt_stack_conf();
    userial_vendor_init(rtkbt_device_node);

    /* store reference to user callbacks */
    bt_vendor_cbacks = (bt_vendor_callbacks_t *) p_cb;

    /* This is handed over from the stack */
    memcpy(vnd_local_bd_addr, local_bdaddr, 6);
    byte_reverse(vnd_local_bd_addr, 6);

    /* This is handed over from the stack */
    if(rtk_btsnoop_dump)
        rtk_btsnoop_open();
    if(rtk_btsnoop_net_dump)
        rtk_btsnoop_net_open();
    return 0;
}

/** Requested operations */
static int op(bt_opcode_t opcode, void *param)
{
    int retval = 0;
    HILOGE("USB op for %d", opcode);
    switch (opcode) {
        case BT_OP_POWER_ON: // BT_VND_OP_POWER_CTRL
            upio_set_bluetooth_power(UPIO_BT_POWER_OFF);
            usleep(200000);
            upio_set_bluetooth_power(UPIO_BT_POWER_ON);
            break;

        case BT_OP_POWER_OFF: // BT_VND_OP_POWER_CTRL
            upio_set_bluetooth_power(UPIO_BT_POWER_OFF);
            usleep(200000);
            // hw_lpm_set_wake_state(false);
            break;

        case BT_OP_HCI_CHANNEL_OPEN: { // BT_VND_OP_USERIAL_OPEN
            int fd, idx = 0;
            int (*fd_array)[] = (int (*)[]) param;
            for(idx = 0; idx < 10; idx++) {
                if(userial_vendor_usb_open() != -1){
                    retval = 1;
                    break;
                }
                usleep(100000);
            }
            fd = userial_socket_open();
            if (fd != -1)
            {
                for (idx = 0; idx < CH_MAX; idx++)
                    (*fd_array)[idx] = fd;
            }
            else
                retval = 0;
            
            /* retval contains numbers of open fd of HCI channels */
            break;
        }
        case BT_OP_HCI_CHANNEL_CLOSE: // BT_VND_OP_USERIAL_CLOSE
            userial_vendor_close();
            break;

        case BT_OP_INIT: // BT_VND_OP_FW_CFG
        {
            int usb_info = 0;
            retval = userial_vendor_usb_ioctl(GET_USB_INFO, &usb_info);
            if(retval == -1) {
                HILOGE("get usb info fail");
                if (bt_vendor_cbacks) {
                    bt_vendor_cbacks->init_cb(BTC_OP_RESULT_FAIL);
                }
                return retval;
            }
            else {
                HILOGE("get usb info success");
                hw_usb_config_start(RTKBT_TRANS_H4, usb_info);
            }
        }
        case BT_OP_GET_LPM_TIMER: { // BT_VND_OP_GET_LPM_IDLE_TIMEOUT
            // uint32_t *timeout_ms = (uint32_t *)param;
            // *timeout_ms = hw_lpm_get_idle_timeout();
            break;
        }

        case BT_OP_LPM_ENABLE:
            // retval = hw_lpm_enable(BT_VND_LPM_ENABLE);
            break;

        case BT_OP_LPM_DISABLE:
            // retval = hw_lpm_enable(BT_VND_LPM_DISABLE);
            break;

        case BT_OP_WAKEUP_LOCK:
            // hw_lpm_set_wake_state(TRUE);
            break;
        case BT_OP_WAKEUP_UNLOCK:
            // hw_lpm_set_wake_state(FALSE);
            break;
        case BT_OP_EVENT_CALLBACK:
            hw_usb_config_cback((HC_BT_HDR *)param);
            break;
    }

    return retval;
}

/** Closes the interface */
static void cleanup( void )
{
    BTVNDDBG("cleanup");
    upio_cleanup();

    bt_vendor_cbacks = NULL;

    if(rtk_btsnoop_dump) {
        rtk_btsnoop_close();
    }
       
    if(rtk_btsnoop_net_dump) {
        rtk_btsnoop_net_close();
    }
        
	if(rtkbt_capture_fw_log){
		hci_close_firmware_log_file(hci_firmware_log_fd);
	}

    rtkbt_stack_conf_cleanup();
}


// Entry point of DLib
const bt_vendor_interface_t BLUETOOTH_VENDOR_LIB_INTERFACE = {
    sizeof(bt_vendor_interface_t),
    init,
    op,
    cleanup
};