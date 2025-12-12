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
 *  Filename:      userial_vendor.c
 *
 *  Description:   Contains vendor-specific userial functions
 *
 ******************************************************************************/

#undef NDEBUG
#define LOG_TAG "bt_userial_vendor"

#include <utils/Log.h>
#include <termios.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <sys/eventfd.h>
#include "userial_vendor.h"
#include "rtk_parse.h"
#include "hci_h5_int.h"


/******************************************************************************
**  Constants & Macros
******************************************************************************/

#ifndef VNDUSERIAL_DBG
#define VNDUSERIAL_DBG FALSE
#endif

#if (VNDUSERIAL_DBG == TRUE)
#define VNDUSERIALDBG(param, ...) {HILOGD(param, ## __VA_ARGS__);}
#else
#define VNDUSERIALDBG(param, ...) {}
#endif

extern char rtkbt_transtype;
extern bool rtkbt_capture_fw_log;
extern bool is_fw_log;
static vnd_userial_cb_t vnd_userial;
static rtk_parse_manager_t * rtk_parse_manager = NULL;

#define VND_PORT_NAME_MAXLEN    256

uint16_t fw_event_count = 0;
uint8_t segment = 0;
uint16_t fw_event_block = 0xFFFD;
int hci_firmware_log_fd = -1;

static int packet_recv_state = RTKBT_PACKET_IDLE;
static unsigned int packet_bytes_need = 0;
static serial_data_type_t current_type = 0;
static struct rtk_object_t rtk_socket_object;
static struct rtk_object_t rtk_coex_object;
static unsigned char h4_read_buffer[2048] = {0};
static int h4_read_length = 0;

static int coex_packet_recv_state = RTKBT_PACKET_IDLE;
static int coex_packet_bytes_need = 0;
static serial_data_type_t coex_current_type = 0;
static unsigned char coex_resvered_buffer[2048] = {0};
static int coex_resvered_length = 0;

#ifdef RTK_HANDLE_EVENT
static int received_packet_state = RTKBT_PACKET_IDLE;
static unsigned int received_packet_bytes_need = 0;
static serial_data_type_t recv_packet_current_type = 0;
static unsigned char received_resvered_header[2048] = {0};
static int received_resvered_length = 0;
static rtkbt_version_t rtkbt_version;
static rtkbt_lescn_t  rtkbt_adv_con;
rtkbt_cts_info_t rtkbt_cts_info;
#endif

#define RTK_DATA_RECEIVED 1
#define RTK_DATA_SEND     0

static const uint8_t hci_preamble_sizes[] = {
    COMMAND_PREAMBLE_SIZE,
    ACL_PREAMBLE_SIZE,
    SCO_PREAMBLE_SIZE,
    EVENT_PREAMBLE_SIZE
};

void userial_vendor_init(char *bt_device_node)
{
#ifdef RTK_HANDLE_EVENT

    memset(&rtkbt_adv_con, 0, sizeof(rtkbt_lescn_t));
#endif
    memset(&vnd_userial, 0, sizeof(vnd_userial_cb_t));
    vnd_userial.fd = -1;
    char value[100];
    snprintf(vnd_userial.port_name, VND_PORT_NAME_MAXLEN, "%s", \
            bt_device_node);

    rtk_parse_manager = NULL;

    rtk_parse_manager = rtk_parse_manager_get_interface();
    rtk_parse_manager->rtk_parse_init();
    
    vnd_userial.data_order = RtbQueueInit();
    vnd_userial.recv_data = RtbQueueInit();
    vnd_userial.send_data = RtbQueueInit();

    //reset coex gloable variables
    coex_packet_recv_state = RTKBT_PACKET_IDLE;
    coex_packet_bytes_need = 0;
    coex_current_type = 0;
    coex_resvered_length = 0;

#ifdef RTK_HANDLE_EVENT
    //reset handle event gloable variables
    received_packet_state = RTKBT_PACKET_IDLE;
    received_packet_bytes_need = 0;
    recv_packet_current_type = 0;
    received_resvered_length = 0;
#endif

// #ifdef CONFIG_SCO_OVER_HCI
//     sco_cb.recv_sco_data = RtbQueueInit();
//     sco_cb.send_sco_data = RtbQueueInit();
//     pthread_mutex_init(&sco_cb.sco_recv_mutex, NULL);
//     pthread_cond_init(&sco_cb.sco_recv_cond, NULL);
//     pthread_mutex_init(&sco_cb.sco_send_mutex, NULL);
//     memset(&sco_cb.sbc_enc, 0, sizeof(sbc_t));
//     sbc_init_msbc(&sco_cb.sbc_enc, 0L);
//     sco_cb.sbc_enc.endian = SBC_LE;
//     memset(&sco_cb.sbc_dec, 0, sizeof(sbc_t));
//     sbc_init_msbc(&sco_cb.sbc_dec, 0L);
//     sco_cb.sbc_dec.endian = SBC_LE;
// #endif
}

static int rtk_find_uuid_in_adv(uint8_t * p, uint32_t len, uint8_t * p_uuid){
    uint8_t i = 0,l_ad_ele;
    do{
        l_ad_ele = *p;
        if((*(p + 1) == 0x03) && (!memcmp(p + 2,p_uuid,l_ad_ele-1)))//uuids
            return 0;
        p = p +l_ad_ele;
        p++;
        i = i + l_ad_ele + 1;
    }while(i < len);
    return -1;
}

static void userial_enqueue_coex_rawdata(unsigned char * buffer, int length, bool is_recved)
{
    RTK_BUFFER* skb_data = RtbAllocate(length, 0);
    RTK_BUFFER* skb_type = RtbAllocate(1, 0);
    memcpy(skb_data->Data, buffer, length);
    skb_data->Length = length;
    if(is_recved) {
        *skb_type->Data = RTK_DATA_RECEIVED;
        skb_type->Length = 1;
        RtbQueueTail(vnd_userial.recv_data, skb_data);
        RtbQueueTail(vnd_userial.data_order, skb_type);
    }
    else {
        *skb_type->Data = RTK_DATA_SEND;
        skb_type->Length = 1;
        RtbQueueTail(vnd_userial.send_data, skb_data);
        RtbQueueTail(vnd_userial.data_order, skb_type);
    }

    if (eventfd_write(vnd_userial.event_fd, 1) == -1) {
        HILOGE("%s unable to write for coex event fd.", __func__);
    }
}



static uint16_t h4_int_transmit_data(uint8_t *data, uint16_t total_length) {
    assert(data != NULL);
    assert(total_length > 0);

    uint16_t length = total_length;
    uint16_t transmitted_length = 0;
    while (length > 0 && vnd_userial.btdriver_state) {
        ssize_t ret = write(vnd_userial.fd, data + transmitted_length, length);
        switch (ret) {
            case -1:
            HILOGE("In %s, error writing to the uart serial port: %s", __func__, strerror(errno));
            goto done;
        case 0:
            // If we wrote nothing, don't loop more because we
            // can't go to infinity or beyond, ohterwise H5 can resend data
            HILOGE("%s, ret %zd", __func__, ret);
            goto done;
        default:
            transmitted_length += ret;
            length -= ret;
            break;
        }
    }

done:;
    return transmitted_length;
}

static void userial_send_cmd_to_controller(unsigned char * recv_buffer, int total_length)
{
    if(rtkbt_transtype & RTKBT_TRANS_H4) {
        h4_int_transmit_data(recv_buffer, total_length);
    }
    else {
        // h5_int_interface->h5_send_cmd(DATA_TYPE_COMMAND, &recv_buffer[1], (total_length - 1));
    }
    userial_enqueue_coex_rawdata(recv_buffer, total_length, false);
}

static void userial_send_sco_to_controller(unsigned char * recv_buffer, int total_length)
{
    if(rtkbt_transtype & RTKBT_TRANS_H4) {
        h4_int_transmit_data(recv_buffer, total_length);
    }
    else {
        // h5_int_interface->h5_send_sco_data(DATA_TYPE_SCO, &recv_buffer[1], (total_length - 1));
    }
    userial_enqueue_coex_rawdata(recv_buffer, total_length, false);
}

static void userial_send_acl_to_controller(unsigned char * recv_buffer, int total_length)
{
    if(rtkbt_transtype & RTKBT_TRANS_H4) {
        h4_int_transmit_data(recv_buffer, total_length);
    }
    else {
        // h5_int_interface->h5_send_acl_data(DATA_TYPE_ACL, &recv_buffer[1], (total_length - 1));
    }
    userial_enqueue_coex_rawdata(recv_buffer, total_length, false);
}

static int userial_coex_recv_data_handler(unsigned char * recv_buffer, int total_length)
{
    serial_data_type_t type = 0;
    unsigned char * p_data = recv_buffer;
    int length = total_length;
    HC_BT_HDR * p_buf;
    uint8_t boundary_flag;
    uint16_t len, handle, acl_length, l2cap_length;
    switch (coex_packet_recv_state) {
        case RTKBT_PACKET_IDLE:
            coex_packet_bytes_need = 1;
            while(length) {
                type = p_data[0];
                length--;
                p_data++;
                assert((type > DATA_TYPE_COMMAND) && (type <= DATA_TYPE_EVENT));
                if (type < DATA_TYPE_ACL || type > DATA_TYPE_EVENT) {
                    HILOGE("%s invalid data type: %d", __func__, type);
                    if(!length)
                        return total_length;

                    continue;
                }
                break;
            }
            coex_current_type = type;
            coex_packet_recv_state = RTKBT_PACKET_TYPE;
            //fall through

        case RTKBT_PACKET_TYPE:
            if(coex_current_type == DATA_TYPE_ACL) {
                coex_packet_bytes_need = 4;
            }
            else if(coex_current_type == DATA_TYPE_EVENT) {
                coex_packet_bytes_need = 2;
            }
            else {
                coex_packet_bytes_need = 3;
            }
            coex_resvered_length = 0;
            coex_packet_recv_state = RTKBT_PACKET_HEADER;
            //fall through

        case RTKBT_PACKET_HEADER:
            if(length >= coex_packet_bytes_need) {
                memcpy(&coex_resvered_buffer[coex_resvered_length], p_data, coex_packet_bytes_need);
                coex_resvered_length += coex_packet_bytes_need;
                length -= coex_packet_bytes_need;
                p_data += coex_packet_bytes_need;
            }
            else {
                memcpy(&coex_resvered_buffer[coex_resvered_length], p_data, length);
                coex_resvered_length += length;
                coex_packet_bytes_need -= length;
                length = 0;
                return total_length;
            }
            coex_packet_recv_state = RTKBT_PACKET_CONTENT;

            if(coex_current_type == DATA_TYPE_ACL) {
                coex_packet_bytes_need = *(uint16_t *)&coex_resvered_buffer[2];
            }
             else if(coex_current_type == DATA_TYPE_EVENT){
                coex_packet_bytes_need = coex_resvered_buffer[1];
            }
            else {
                coex_packet_bytes_need = coex_resvered_buffer[2];
            }
            //fall through

        case RTKBT_PACKET_CONTENT:
            if(length >= coex_packet_bytes_need) {
                memcpy(&coex_resvered_buffer[coex_resvered_length], p_data, coex_packet_bytes_need);
                length -= coex_packet_bytes_need;
                p_data += coex_packet_bytes_need;
                coex_resvered_length += coex_packet_bytes_need;
                coex_packet_bytes_need = 0;
            }
            else {
                memcpy(&coex_resvered_buffer[coex_resvered_length], p_data, length);
                coex_resvered_length += length;
                coex_packet_bytes_need -= length;
                length = 0;
                return total_length;
            }
            coex_packet_recv_state = RTKBT_PACKET_END;
            //fall through

        case RTKBT_PACKET_END:
        {
            len = BT_HC_HDR_SIZE + coex_resvered_length;
            uint8_t packet[len];
            p_buf = (HC_BT_HDR *) packet;
            p_buf->offset = 0;
            p_buf->layer_specific = 0;
            p_buf->len = coex_resvered_length;
            memcpy((uint8_t *)(p_buf + 1), coex_resvered_buffer, coex_resvered_length);
            switch (coex_current_type) {
                case DATA_TYPE_EVENT:
                    p_buf->event = MSG_HC_TO_STACK_HCI_EVT;
                    if(rtk_parse_manager)
                        rtk_parse_manager->rtk_parse_internal_event_intercept(coex_resvered_buffer);
                break;

                case DATA_TYPE_ACL:
                    p_buf->event = MSG_HC_TO_STACK_HCI_ACL;
                    handle =  *(uint16_t *)coex_resvered_buffer;
                    acl_length = *(uint16_t *)&coex_resvered_buffer[2];
                    l2cap_length = *(uint16_t *)&coex_resvered_buffer[4];
                    boundary_flag = RTK_GET_BOUNDARY_FLAG(handle);
                    if(rtk_parse_manager)
                        rtk_parse_manager->rtk_parse_l2cap_data(coex_resvered_buffer, 0);
                break;

                case DATA_TYPE_SCO:
                    p_buf->event = MSG_HC_TO_STACK_HCI_SCO;
                break;

                default:
                    p_buf->event = MSG_HC_TO_STACK_HCI_ERR;
                break;
            }
			if(!is_fw_log)
            rtk_btsnoop_capture(p_buf, true);
			else{
				is_fw_log = FALSE;
				fw_event_count++;
			  if (hci_firmware_log_fd == -1){
			     hci_firmware_log_fd = hci_open_firmware_log_file_rtk(segment);
				 segment++;
			  }
			   else if (fw_event_count > fw_event_block){
				fw_event_count = 0;
				HILOGE("%s seg = %d open new file ",__func__,segment);
				hci_close_firmware_log_file(hci_firmware_log_fd);
				hci_firmware_log_fd = hci_open_firmware_log_file_rtk(segment);
				segment++;
			   }
			    if (hci_firmware_log_fd != -1)
			      hci_log_firmware_debug_packet_rtk(hci_firmware_log_fd, p_buf);
			}
        }
        break;

        default:

        break;
    }

    coex_packet_recv_state = RTKBT_PACKET_IDLE;
    coex_packet_bytes_need = 0;
    coex_current_type = 0;
    coex_resvered_length = 0;

    return (total_length - length);
}

static int userial_handle_cmd(unsigned char * recv_buffer, int total_length)
{
    RTK_UNUSED(total_length);
    uint16_t opcode = *(uint16_t*)recv_buffer;
    uint16_t scan_int, scan_win;
    static uint16_t voice_settings;
    char prop_value[100];
    switch (opcode) {
        case HCI_BLE_WRITE_SCAN_PARAMS :  /*stack command*/
        {
            scan_int = *(uint16_t*)&recv_buffer[4];
            scan_win = *(uint16_t*)&recv_buffer[6];
            if(scan_win > 20){
                if((scan_int/scan_win) > 2) {
                  *(uint16_t*)&recv_buffer[4] = (scan_int * 20) / scan_win;
                  *(uint16_t*)&recv_buffer[6] = 20;
                }
                else {
                  *(uint16_t*)&recv_buffer[4] = 40;
                  *(uint16_t*)&recv_buffer[6] = 20;
                }
            }
            else if(scan_win == scan_int) {
              *(uint16_t*)&recv_buffer[4] = (scan_int * 5) & 0xFE;
            }
            else if((scan_int/scan_win) <= 2) {
              *(uint16_t*)&recv_buffer[4] = (scan_int * 3) & 0xFE;
            }
        }
        break;
        case HCI_LE_SET_EXTENDED_SCAN_PARAMETERS:
            scan_int = *(uint16_t*)&recv_buffer[7];
            scan_win = *(uint16_t*)&recv_buffer[9];
            if(scan_win > 20){
                if((scan_int/scan_win) > 2) {
                    *(uint16_t*)&recv_buffer[7] = (scan_int * 20) / scan_win;
                    *(uint16_t*)&recv_buffer[9] = 20;
                }
                else {
                    *(uint16_t*)&recv_buffer[7] = 40;
                    *(uint16_t*)&recv_buffer[9] = 20;
                }
            }
            else if(scan_win == scan_int) {
              *(uint16_t*)&recv_buffer[7] = (scan_int * 5) & 0xFE;
            }
            else if((scan_int/scan_win) <= 2) {
              *(uint16_t*)&recv_buffer[9] = (scan_int * 3) & 0xFE;
            }

        break;

        case HCI_WRITE_VOICE_SETTINGS :
            voice_settings = *(uint16_t*)&recv_buffer[3];
            if(rtkbt_transtype & RTKBT_TRANS_USB) {
                userial_vendor_usb_ioctl(SET_ISO_CFG, &voice_settings);
            }
        break;
        case HCI_SET_EVENT_MASK:
          HILOGE("set event mask, it should bt stack init, set coex bt on");
          if(rtk_parse_manager) {
              rtk_parse_manager->rtk_set_bt_on(1);
          }
          Heartbeat_init();
        break;

        case HCI_ACCEPT_CONNECTION_REQUEST:
        //   property_get("persist.vendor.bluetooth.prefferedrole", prop_value, "none");
            strcpy(prop_value, "master");
          if(strcmp(prop_value, "none") != 0) {
              int role = recv_buffer[9];
              if(role == 0x01 && (strcmp(prop_value, "master") == 0))
                recv_buffer[9] = 0x00;
              else if(role == 0x00 && (strcmp(prop_value, "slave") == 0))
                recv_buffer[9] = 0x01;
          }
        break;

        case HCI_BLE_WRITE_ADV_PARAMS:
        {
            if(rtkbt_version.hci_version> HCI_PROTO_VERSION_4_2) {
                break;
            }
            rtkbt_adv_con.adverting_type = recv_buffer[7];
            // property_get("persist.vendor.rtkbtadvdisable", prop_value, "false");
            strcpy(prop_value, "false");
            if(rtkbt_adv_con.adverting_type == 0x00 && (strcmp(prop_value, "true") == 0)) {
                recv_buffer[7] = 0x03;
                rtkbt_adv_con.adverting_type = 0x03;
            }
        }
        break;
        case HCI_BLE_WRITE_ADV_ENABLE:
        {
            if(rtkbt_version.hci_version > HCI_PROTO_VERSION_4_2) {
                break;
            }
            if(recv_buffer[3] == 0x01) {
                rtkbt_adv_con.adverting_start = TRUE;
            }
            else if(recv_buffer[3] == 0x00) {
                rtkbt_adv_con.adverting_type = 0;
                rtkbt_adv_con.adverting_enable = FALSE;
                rtkbt_adv_con.adverting_start = FALSE;
            }
        }
        break;
        case HCI_BLE_CREATE_LL_CONN:
          if(rtkbt_version.hci_version > HCI_PROTO_VERSION_4_2) {
              break;
          }
          if(rtkbt_adv_con.adverting_enable &&
            ((rtkbt_adv_con.adverting_type == 0x00) ||
            (rtkbt_adv_con.adverting_type == 0x01) ||
            (rtkbt_adv_con.adverting_type == 0x04))) {
              uint8_t disable_adv_cmd[5] = {0x01, 0x0A, 0x20, 0x01, 0x00};
              rtkbt_adv_con.adverting_enable = FALSE;
              userial_send_cmd_to_controller(disable_adv_cmd, 5);
          }
        break;
        default:
        break;
    }

    return 0;
}

//This recv data from bt process. The data type only have ACL/SCO/COMMAND
// direction  BT HOST ----> CONTROLLER
static void userial_recv_H4_rawdata(void *context)
{
    RTK_UNUSED(context);
    serial_data_type_t type = 0;
    ssize_t bytes_read;
    uint16_t opcode;
    uint16_t transmitted_length = 0;
#ifdef VENDOR_MESH_RTK
    int ret = 0;
#endif
    //unsigned char *buffer = NULL;

    switch (packet_recv_state) {
        case RTKBT_PACKET_IDLE:
            packet_bytes_need = 1;
            do {
                RTK_NO_INTR(bytes_read = read(vnd_userial.hardware_fd[1], &type, 1));
                if(bytes_read == -1) {
                    HILOGE("%s, state = %d, read error %s", __func__, packet_recv_state, strerror(errno));
                    return;
                }
                if(!bytes_read && packet_bytes_need) {
                    HILOGE("%s, state = %d, bytes_read 0", __func__, packet_recv_state);
                    return;
                }

                if (type < DATA_TYPE_COMMAND || type > DATA_TYPE_SCO) {
                    HILOGE("%s invalid data type: %d", __func__, type);
                    assert((type >= DATA_TYPE_COMMAND) && (type <= DATA_TYPE_SCO));
                }
                else {
                    packet_bytes_need -= bytes_read;
                    packet_recv_state = RTKBT_PACKET_TYPE;
                    current_type = type;
                    h4_read_buffer[0] = type;
                }
            }while(packet_bytes_need);
            //fall through

        case RTKBT_PACKET_TYPE:
            packet_bytes_need = hci_preamble_sizes[HCI_PACKET_TYPE_TO_INDEX(current_type)];
            h4_read_length = 0;
            packet_recv_state = RTKBT_PACKET_HEADER;
            //fall through

        case RTKBT_PACKET_HEADER:
            do {
                RTK_NO_INTR(bytes_read = read(vnd_userial.hardware_fd[1], &h4_read_buffer[h4_read_length + 1], packet_bytes_need));
                if(bytes_read == -1) {
                    HILOGE("%s, state = %d, read error %s", __func__, packet_recv_state, strerror(errno));
                    return;
                }
                if(!bytes_read && packet_bytes_need) {
                    HILOGE("%s, state = %d, bytes_read 0, type : %d", __func__, packet_recv_state, current_type);
                    return;
                }
                packet_bytes_need -= bytes_read;
                h4_read_length += bytes_read;
            }while(packet_bytes_need);
            packet_recv_state = RTKBT_PACKET_CONTENT;

            if(current_type == DATA_TYPE_ACL) {
                packet_bytes_need = *(uint16_t *)&h4_read_buffer[COMMON_DATA_LENGTH_INDEX];
            } else if(current_type == DATA_TYPE_EVENT) {
                packet_bytes_need = h4_read_buffer[EVENT_DATA_LENGTH_INDEX];
            } else {
                packet_bytes_need = h4_read_buffer[COMMON_DATA_LENGTH_INDEX];
            }
            //fall through

        case RTKBT_PACKET_CONTENT:
            while(packet_bytes_need) {
                RTK_NO_INTR(bytes_read = read(vnd_userial.hardware_fd[1], &h4_read_buffer[h4_read_length + 1], packet_bytes_need));
                if(bytes_read == -1) {
                    HILOGE("%s, state = %d, read error %s", __func__, packet_recv_state, strerror(errno));
                    return;
                }
                if(!bytes_read) {
                    HILOGE("%s, state = %d, bytes_read 0", __func__, packet_recv_state);
                    return;
                }

                packet_bytes_need -= bytes_read;
                h4_read_length += bytes_read;
            }
            packet_recv_state = RTKBT_PACKET_END;
            //fall through

        case RTKBT_PACKET_END:
            switch (current_type) {
                case DATA_TYPE_COMMAND:
                    userial_handle_cmd(&h4_read_buffer[1], h4_read_length);
                    if(rtkbt_transtype & RTKBT_TRANS_H4) {
                        h4_int_transmit_data(h4_read_buffer, (h4_read_length + 1));
                    }
                    userial_enqueue_coex_rawdata(h4_read_buffer,(h4_read_length + 1), false);
                break;

                case DATA_TYPE_ACL:
                    userial_send_acl_to_controller(h4_read_buffer, (h4_read_length + 1));
                break;

                case DATA_TYPE_SCO:
                    userial_send_sco_to_controller(h4_read_buffer, (h4_read_length + 1));
                break;
                default:
                    HILOGE("%s invalid data type: %d", __func__, current_type);
                    userial_enqueue_coex_rawdata(h4_read_buffer,(h4_read_length + 1), false);
                break;
            }
        break;

        default:

        break;
    }

    packet_recv_state = RTKBT_PACKET_IDLE;
    packet_bytes_need = 0;
    current_type = 0;
    h4_read_length = 0;
}

static void userial_coex_send_data_handler(unsigned char * send_buffer, int total_length)
{
    serial_data_type_t type = 0;
    type = send_buffer[0];
    int length = total_length;
    HC_BT_HDR * p_buf;
    uint8_t boundary_flag;
    uint16_t len, handle, acl_length, l2cap_length;

    len = BT_HC_HDR_SIZE + (length - 1);
    uint8_t packet[len];
    p_buf = (HC_BT_HDR *) packet;
    p_buf->offset = 0;
    p_buf->layer_specific = 0;
    p_buf->len = total_length -1;
    memcpy((uint8_t *)(p_buf + 1), &send_buffer[1], length - 1);

    switch (type) {
        case DATA_TYPE_COMMAND:
            p_buf->event = MSG_STACK_TO_HC_HCI_CMD;
            if(rtk_parse_manager)
                rtk_parse_manager->rtk_parse_command(&send_buffer[1]);
        break;

        case DATA_TYPE_ACL:
            p_buf->event = MSG_STACK_TO_HC_HCI_ACL;
            handle =  *(uint16_t *)&send_buffer[1];
            acl_length = *(uint16_t *)&send_buffer[3];
            l2cap_length = *(uint16_t *)&send_buffer[5];
            boundary_flag = RTK_GET_BOUNDARY_FLAG(handle);
            if(rtk_parse_manager)
                rtk_parse_manager->rtk_parse_l2cap_data(&send_buffer[1], 1);

        break;

        case DATA_TYPE_SCO:
            p_buf->event = MSG_STACK_TO_HC_HCI_SCO;
        break;
        default:
            p_buf->event = 0;
            HILOGE("%s invalid data type: %d", __func__, type);
        break;
    }
    rtk_btsnoop_capture(p_buf, false);
}


static void userial_coex_handler(void *context)
{
    RTK_UNUSED(context);
    RTK_BUFFER* skb_data;
    RTK_BUFFER* skb_type;
    eventfd_t value;
    unsigned int read_length = 0;
    eventfd_read(vnd_userial.event_fd, &value);
    if(!value && !vnd_userial.thread_running) {
        return;
    }

    while(!RtbQueueIsEmpty(vnd_userial.data_order)) {
        read_length = 0;
        skb_type = RtbDequeueHead(vnd_userial.data_order);
        if(skb_type) {
            if(*(skb_type->Data) == RTK_DATA_RECEIVED) {
                skb_data = RtbDequeueHead(vnd_userial.recv_data);
                if(skb_data) {
                    do {
                        read_length += userial_coex_recv_data_handler((skb_data->Data + read_length), (skb_data->Length - read_length));
                    }while(read_length < skb_data->Length);
                    RtbFree(skb_data);
                }
            }
            else {
                skb_data = RtbDequeueHead(vnd_userial.send_data);
                if(skb_data) {
                    userial_coex_send_data_handler(skb_data->Data, skb_data->Length);
                    RtbFree(skb_data);
                }

            }

            RtbFree(skb_type);
        }
    }
}

void userial_recv_rawdata_hook(unsigned char *buffer, unsigned int total_length)
{
      uint16_t transmitted_length = 0;
      unsigned int real_length = total_length;

      while (vnd_userial.thread_running && (total_length > 0)) {
          ssize_t ret;
          RTK_NO_INTR(ret = write(vnd_userial.hardware_fd[1], buffer + transmitted_length, total_length));
          switch (ret) {
          case -1:
              HILOGE("In %s, error writing to the uart serial port: %s", __func__, strerror(errno));
              goto done;
          case 0:
              // If we wrote nothing, don't loop more because we
              // can't go to infinity or beyond
              goto done;
          default:
              transmitted_length += ret;
              total_length -= ret;
              break;
          }
      }
  done:;
      if(real_length && vnd_userial.thread_running)
          userial_enqueue_coex_rawdata(buffer, real_length, true);
      return;

}

/*****************************************************************************
**   Userial Vendor API Functions
*****************************************************************************/
static void userial_send_hw_error()
{
    unsigned char p_buf[100];
    int length;
    p_buf[0] = HCIT_TYPE_EVENT;//event
    p_buf[1] = HCI_VSE_SUBCODE_DEBUG_INFO_SUB_EVT;//firmwre event log
    p_buf[3] = 0x01;// host log opcode
    length = sprintf((char *)&p_buf[4], "host stack: userial error \n");
    p_buf[2] = length + 2;//len
    length = length + 1 + 4;
    userial_recv_rawdata_hook(p_buf,length);

    length = 4;
    p_buf[0] = HCIT_TYPE_EVENT;//event
    p_buf[1] = HCI_HARDWARE_ERROR_EVT;//hardware error
    p_buf[2] = 0x01;//len
    p_buf[3] = USERIAL_HWERR_CODE_RTK;//userial error code
    userial_recv_rawdata_hook(p_buf,length);
}

static void* userial_recv_socket_thread(void *arg)
{
    RTK_UNUSED(arg);
    struct epoll_event events[64] = {{0}};
    int j;
    HILOGE("%s enter!", __func__);
    while(vnd_userial.thread_running) {
        int ret;
        do{
            ret = epoll_wait(vnd_userial.epoll_fd, events, 32, 500);
        }while(vnd_userial.thread_running && ret == -1 && errno == EINTR);

        if (ret == -1) {
            HILOGE("%s error in epoll_wait: %s", __func__, strerror(errno));
        }
        for (j = 0; j < ret; ++j) {
            struct rtk_object_t *object = (struct rtk_object_t *)events[j].data.ptr;
            if (events[j].data.ptr == NULL)
                continue;
            else {
                if (events[j].events & (EPOLLIN | EPOLLHUP | EPOLLRDHUP | EPOLLERR) && object->read_ready)
                    object->read_ready(object->context);
                if (events[j].events & EPOLLOUT && object->write_ready)
                    object->write_ready(object->context);
            }
        }
    }
    //vnd_userial.thread_socket_id = -1;
    HILOGD("%s exit", __func__);
    return NULL;
}


static int userial_handle_event(unsigned char * recv_buffer, int total_length)
{
    RTK_UNUSED(total_length);
    uint8_t event;
    uint8_t *p_data = recv_buffer;
    event = p_data[0];
    switch (event) {
    case HCI_COMMAND_COMPLETE_EVT:
    {
        uint16_t opcode = *((uint16_t*)&p_data[3]);
        uint8_t* stream = &p_data[6];
        if(opcode == HCI_READ_LOCAL_VERSION_INFO) {
            STREAM_TO_UINT8(rtkbt_version.hci_version, stream);
            STREAM_TO_UINT16(rtkbt_version.hci_revision, stream);
            STREAM_TO_UINT8(rtkbt_version.lmp_version, stream);
            STREAM_TO_UINT16(rtkbt_version.manufacturer, stream);
            STREAM_TO_UINT16(rtkbt_version.lmp_subversion, stream);
        }
        else if(opcode == HCI_BLE_WRITE_ADV_ENABLE){
            if(rtkbt_version.hci_version > HCI_PROTO_VERSION_4_2) {
                break;
            }
            if(rtkbt_adv_con.adverting_start &&(p_data[5] == HCI_SUCCESS)) {
                rtkbt_adv_con.adverting_enable = TRUE;
                rtkbt_adv_con.adverting_start = FALSE;
            }
        }
    }
    break;

    case HCI_LE_META_EVT:{
        uint8_t r_cn,i,rl,uuid[128] = {0},tmp[10];
        int ret = 0;
        memcpy(uuid,"33",2);
        if ((*(uint8_t *)&p_data[2]) == 0x02)//subcode --hci le adversing rpt
        {
            r_cn = *(uint8_t *)&p_data[3];//Num_Reports
            p_data = p_data + 4;//reports data
            for (i = 0; i < r_cn ;i++){
                memcpy(tmp,p_data + 2,6);
                rl = *(p_data + 8);//length_data
                ret = rtk_find_uuid_in_adv(p_data + 9,rl,uuid);
                if(ret){
                    p_data = p_data + rl + 9;
                    continue;
                }
                else{
                    memcpy(rtkbt_cts_info.addr,tmp,6);
                    break;
                }
            }
        }
        else if((*(uint8_t *)&p_data[2]) == 0x0d){ // subcode--hci le extended adver report
            r_cn = *(uint8_t *)&p_data[3];//Num_Reports
            p_data = p_data + 4;//reports data
            for (i = 0; i < r_cn ;i++){
                memcpy(tmp,p_data + 3,6);
                rl = *(p_data + 23);//length_data
                ret = rtk_find_uuid_in_adv(p_data + 24,rl,uuid);
                if(ret){
                    p_data = p_data + rl + 24;
                    continue;
                }
                else{
                    memcpy(rtkbt_cts_info.addr,tmp,6);
                    break;
                }
            }
        }
        else if(((*(uint8_t *)&p_data[2]) == 0x0a) || ((*(uint8_t *)&p_data[2]) == 0x01)){//subcode--hci le enhance connection complete and hci le connection complete
            if(!memcmp(rtkbt_cts_info.addr,p_data + 8,6)){
                    rtkbt_cts_info.finded = true;
                    // ret = property_set("vendor.realtek.bluetooth.en","true");
                    if(ret)
                        HILOGE("property_set vendor.realtek.bluetooth.en failed ret = %d  error:%s",ret,strerror(errno));
                }
        }
    }
    break;
    default :
    break;
  }

  return 0;
}


static int userial_handle_recv_data(unsigned char * recv_buffer, unsigned int total_length)
{
    serial_data_type_t type = 0;
    unsigned char * p_data = recv_buffer;
    unsigned int length = total_length;
    uint8_t event;

    if(!length){
        HILOGE("%s, length is 0, return immediately", __func__);
        return total_length;
    }
    switch (received_packet_state) {
        case RTKBT_PACKET_IDLE:
            received_packet_bytes_need = 1;

            while(length) {
                type = p_data[0];
                length--;
                p_data++;
                if (type < DATA_TYPE_ACL || type > DATA_TYPE_EVENT) {
                    HILOGE("%s invalid data type: %d", __func__, type);
                    assert((type > DATA_TYPE_COMMAND) && (type <= DATA_TYPE_EVENT));
                    if(!length)
                        return total_length;

                    continue;
                }
                break;
            }
            recv_packet_current_type = type;

            received_packet_state = RTKBT_PACKET_TYPE;
            //fall through

        case RTKBT_PACKET_TYPE:
            received_packet_bytes_need = hci_preamble_sizes[HCI_PACKET_TYPE_TO_INDEX(recv_packet_current_type)];
            received_resvered_length = 0;
            received_packet_state = RTKBT_PACKET_HEADER;
            //fall through

        case RTKBT_PACKET_HEADER:
            if(length >= received_packet_bytes_need) {
                memcpy(&received_resvered_header[received_resvered_length], p_data, received_packet_bytes_need);
                received_resvered_length += received_packet_bytes_need;
                length -= received_packet_bytes_need;
                p_data += received_packet_bytes_need;
            }
            else {
                memcpy(&received_resvered_header[received_resvered_length], p_data, length);
                received_resvered_length += length;
                received_packet_bytes_need -= length;
                length = 0;
                return total_length;
            }
            received_packet_state = RTKBT_PACKET_CONTENT;

            if(recv_packet_current_type == DATA_TYPE_ACL) {
                received_packet_bytes_need = *(uint16_t *)&received_resvered_header[2];
            }
             else if(recv_packet_current_type == DATA_TYPE_EVENT){
                received_packet_bytes_need = received_resvered_header[1];
            }
            else {
                received_packet_bytes_need = received_resvered_header[2];
            }
            //fall through

        case RTKBT_PACKET_CONTENT:
            if(recv_packet_current_type == DATA_TYPE_EVENT) {
                event = received_resvered_header[0];

                if(event == HCI_COMMAND_COMPLETE_EVT) {
                    if(received_resvered_length == 2) {
                      if(length >= 1) {
                          *p_data = 1;
                      }
                    }
                }
                else if(event == HCI_COMMAND_STATUS_EVT) {
                    if(received_resvered_length < 4) {
                      unsigned int act_len = 4 - received_resvered_length;
                      if(length >= act_len) {
                          *(p_data + act_len -1) = 1;
                      }
                    }
                }
            }
            if(length >= received_packet_bytes_need) {
                memcpy(&received_resvered_header[received_resvered_length], p_data, received_packet_bytes_need);
                length -= received_packet_bytes_need;
                p_data += received_packet_bytes_need;
                received_resvered_length += received_packet_bytes_need;
                received_packet_bytes_need = 0;
            }
            else {
                memcpy(&received_resvered_header[received_resvered_length], p_data, length);
                received_resvered_length += length;
                received_packet_bytes_need -= length;
                length = 0;
                return total_length;
            }
            received_packet_state = RTKBT_PACKET_END;
            //fall through

        case RTKBT_PACKET_END:
            switch (recv_packet_current_type) {
                case DATA_TYPE_EVENT :
                    userial_handle_event(received_resvered_header, received_resvered_length);
                break;
#ifdef CONFIG_SCO_OVER_HCI
                case DATA_TYPE_SCO :
                    userial_enqueue_recv_sco_data(received_resvered_header, received_resvered_length);
                break;
#endif
                default :

                break;
            }
        break;

        default:

        break;
    }

    received_packet_state = RTKBT_PACKET_IDLE;
    received_packet_bytes_need = 0;
    recv_packet_current_type = 0;
    received_resvered_length = 0;

    return (total_length - length);
}

//This recv data from driver which is sent or recv by the controller. The data type have ACL/SCO/EVENT
// direction CONTROLLER -----> BT HOST
static void userial_recv_hardware_rawdata(unsigned char *buffer, unsigned int total_length)
{
#ifndef VENDOR_MESH_RTK
    unsigned int length = total_length;
    uint16_t transmitted_length = 0;
#endif

    unsigned int read_length = 0;
    do {
        read_length += userial_handle_recv_data(buffer + read_length, total_length - read_length);
    }while(read_length < total_length);

#ifndef VENDOR_MESH_RTK
    while (length > 0 && vnd_userial.thread_running) {
        ssize_t ret;
        if((buffer[0] == 0x02) && (length == 5))
            goto done;
        RTK_NO_INTR(ret = write(vnd_userial.hardware_fd[1], buffer + transmitted_length, length));
        switch (ret) {
        case -1:
            HILOGE("In %s, error writing to the uart serial port: %s", __func__, strerror(errno));
            goto done;
        case 0:
            // If we wrote nothing, don't loop more because we
            // can't go to infinity or beyond
            goto done;
        default:
            transmitted_length += ret;
            length -= ret;
            break;
        }
    }
done:;
#endif
    if(total_length)
        userial_enqueue_coex_rawdata(buffer, total_length, true);
    return;
}

static void* userial_recv_hardware_thread(void *arg)
{
    RTK_UNUSED(arg);
    struct pollfd pfd[2] = {0};
    pfd[0].events = POLLIN|POLLHUP|POLLERR|POLLRDHUP;
    pfd[0].fd = vnd_userial.signal_fd[1];
    pfd[1].events = POLLIN|POLLHUP|POLLERR|POLLRDHUP;
    pfd[1].fd = vnd_userial.fd;
    int ret;
    unsigned char read_buffer[2056] = {0};
    ssize_t bytes_read;
    HILOGE("%s enter!", __func__);
    while(vnd_userial.thread_running) {
        do{
            ret = poll(pfd, 2, 500);
        }while(ret == -1 && errno == EINTR && vnd_userial.thread_running);

        //exit signal is always at first index
        if(pfd[0].revents && !vnd_userial.thread_running) {
            HILOGE("receive exit signal and stop thread ");
            return NULL;
        }

        if (pfd[1].revents & POLLIN) {
            RTK_NO_INTR(bytes_read = read(vnd_userial.fd, read_buffer, sizeof(read_buffer)));
            if(!bytes_read)
                continue;
            if(bytes_read < 0) {
                HILOGE("%s, read fail, error : %s", __func__, strerror(errno));
                continue;
            }

            if(rtkbt_transtype & RTKBT_TRANS_H5) {
                // h5_int_interface->h5_recv_msg(read_buffer, bytes_read);
            }
            else {
                userial_recv_hardware_rawdata(read_buffer, bytes_read);
            }
        }

        if (pfd[1].revents & (POLLERR|POLLHUP)) {
            HILOGE("%s poll error, fd : %d", __func__, vnd_userial.fd);
            vnd_userial.btdriver_state = false;
            close(vnd_userial.fd);
            userial_send_hw_error();
            return NULL;
        }
        if (ret < 0)
        {
            HILOGE("%s : error (%d)", __func__, ret);
            continue;
        }
    }
    vnd_userial.thread_hardware_id = NULL;
    HILOGD("%s exit", __func__);
    return NULL;
}

static void* userial_coex_thread(void *arg)
{
    RTK_UNUSED(arg);
    struct epoll_event events[64] = {{0}};
    int j;
    HILOGE("%s enter!", __func__);
    while(vnd_userial.thread_running) {
        int ret;
        do{
            ret = epoll_wait(vnd_userial.cpoll_fd, events, 64, 500);
        }while(ret == -1 && errno == EINTR && vnd_userial.thread_running);
        if (ret == -1) {
            HILOGE("%s error in epoll_wait: %s", __func__, strerror(errno));
        }
        for (j = 0; j < ret; ++j) {
            struct rtk_object_t *object = (struct rtk_object_t *)events[j].data.ptr;
            if (events[j].data.ptr == NULL)
                continue;
            else {
                if (events[j].events & (EPOLLIN | EPOLLHUP | EPOLLRDHUP | EPOLLERR) && object->read_ready)
                    object->read_ready(object->context);
                if (events[j].events & EPOLLOUT && object->write_ready)
                    object->write_ready(object->context);
            }
        }
    }
   // vnd_userial.thread_coex_id = -1;
    HILOGD("%s exit", __func__);
    return NULL;
}

int userial_vendor_usb_ioctl(int operation, void* param)
{
    int retval;
    retval = ioctl(vnd_userial.fd, operation, param);
    if(retval == -1)
      HILOGE("%s: error: %d : %s", __func__,errno, strerror(errno));
    return retval;
}


int userial_vendor_usb_open(void)
{
    if ((vnd_userial.fd = open(vnd_userial.port_name, O_RDWR)) == -1)
    {
        HILOGE("%s: unable to open %s: %s", __func__, vnd_userial.port_name, strerror(errno));
        return -1;
    }

    vnd_userial.btdriver_state = true;
    HILOGI("device fd = %d open", vnd_userial.fd);

    return vnd_userial.fd;
}

int userial_socket_open()
{
    int ret = 0;
    struct epoll_event event;
    if((ret = socketpair(AF_UNIX, SOCK_STREAM, 0, vnd_userial.hardware_fd)) < 0) {
        HILOGE("%s, errno : %s", __func__, strerror(errno));
        return ret;
    }

    if((ret = socketpair(AF_UNIX, SOCK_STREAM, 0, vnd_userial.signal_fd)) < 0) {
        HILOGE("%s, errno : %s", __func__, strerror(errno));
        return ret;
    }

    vnd_userial.epoll_fd = epoll_create(64);
    if (vnd_userial.epoll_fd == -1) {
        HILOGE("%s unable to create epoll instance: %s", __func__, strerror(errno));
        return -1;
    }

    rtk_socket_object.fd = vnd_userial.hardware_fd[1];
    rtk_socket_object.read_ready = userial_recv_H4_rawdata;
    memset(&event, 0, sizeof(event));
    event.events |= EPOLLIN | EPOLLHUP | EPOLLRDHUP | EPOLLERR;
    event.data.ptr = (void *)&rtk_socket_object;
    if (epoll_ctl(vnd_userial.epoll_fd, EPOLL_CTL_ADD, vnd_userial.hardware_fd[1], &event) == -1) {
        HILOGE("%s unable to register fd %d to epoll set: %s", __func__, vnd_userial.hardware_fd[1], strerror(errno));
        close(vnd_userial.epoll_fd);
        vnd_userial.epoll_fd = -1;
        return -1;
    }

    event.data.ptr = NULL;
    if (epoll_ctl(vnd_userial.epoll_fd, EPOLL_CTL_ADD, vnd_userial.signal_fd[1], &event) == -1) {
        HILOGE("%s unable to register signal fd %d to epoll set: %s", __func__, vnd_userial.signal_fd[1], strerror(errno));
        close(vnd_userial.epoll_fd);
        vnd_userial.epoll_fd = -1;
        return -1;
    }
    pthread_attr_t thread_attr;
    pthread_attr_init(&thread_attr);
    pthread_attr_setdetachstate(&thread_attr, PTHREAD_CREATE_JOINABLE);
    vnd_userial.thread_running = true;
    if (pthread_create(&vnd_userial.thread_socket_id, &thread_attr, userial_recv_socket_thread, NULL)!=0 )
    {
        HILOGE("pthread_create : %s", strerror(errno));
        close(vnd_userial.epoll_fd);
        vnd_userial.epoll_fd = -1;
        vnd_userial.thread_socket_id = NULL;
        return -1;
    }


    if (pthread_create(&vnd_userial.thread_hardware_id, &thread_attr, userial_recv_hardware_thread, NULL)!=0 )
    {
        HILOGE("pthread_create : %s", strerror(errno));
        close(vnd_userial.epoll_fd);
        vnd_userial.thread_running = false;
        pthread_join(vnd_userial.thread_socket_id, NULL);
        vnd_userial.thread_socket_id = NULL;
        return -1;
    }

    vnd_userial.cpoll_fd = epoll_create(64);
    assert (vnd_userial.cpoll_fd != -1);

    vnd_userial.event_fd = eventfd(10, EFD_NONBLOCK);
    assert(vnd_userial.event_fd != -1);
    if(vnd_userial.event_fd != -1) {
        rtk_coex_object.fd = vnd_userial.event_fd;
        rtk_coex_object.read_ready = userial_coex_handler;
        memset(&event, 0, sizeof(event));
        event.events |= EPOLLIN | EPOLLHUP | EPOLLRDHUP | EPOLLERR;
        event.data.ptr = (void *)&rtk_coex_object;
        if (epoll_ctl(vnd_userial.cpoll_fd, EPOLL_CTL_ADD, vnd_userial.event_fd, &event) == -1) {
            HILOGE("%s unable to register fd %d to cpoll set: %s", __func__, vnd_userial.event_fd, strerror(errno));
            assert(false);
        }

        event.data.ptr = NULL;
        if (epoll_ctl(vnd_userial.cpoll_fd, EPOLL_CTL_ADD, vnd_userial.signal_fd[1], &event) == -1) {
            HILOGE("%s unable to register fd %d to cpoll set: %s", __func__, vnd_userial.signal_fd[1], strerror(errno));
            assert(false);
        }

        if (pthread_create(&vnd_userial.thread_coex_id, &thread_attr, userial_coex_thread, NULL) !=0 )
        {
            HILOGE("pthread create  coex : %s", strerror(errno));
            vnd_userial.thread_coex_id = NULL;
            assert(false);
        }
    }

    RTK_btservice_init();
    ret = vnd_userial.hardware_fd[0];
    return ret;
}

void userial_send_close_signal(void)
{
    unsigned char close_signal = 1;
    ssize_t ret;
    RTK_NO_INTR(ret = write(vnd_userial.signal_fd[0], &close_signal, 1));
}

static void userial_hardware_close(void)
{
    int result;
    if ((vnd_userial.fd > 0) && (result = close(vnd_userial.fd)) < 0)
        HILOGE( "%s (fd:%d) FAILED result:%d", __func__, vnd_userial.fd, result);
    if(rtkbt_transtype & RTKBT_TRANS_H45)
        return;
    if(vnd_userial.thread_hardware_id != NULL)
      pthread_join(vnd_userial.thread_hardware_id, NULL);
}

static void userial_coex_close(void)
{
    int result;

    if (epoll_ctl(vnd_userial.cpoll_fd, EPOLL_CTL_DEL, vnd_userial.event_fd, NULL) == -1)
      HILOGE("%s unable to unregister fd %d from cpoll set: %s", __func__, vnd_userial.event_fd, strerror(errno));

    if (epoll_ctl(vnd_userial.cpoll_fd, EPOLL_CTL_DEL, vnd_userial.signal_fd[1], NULL) == -1)
      HILOGE("%s unable to unregister fd %d from cpoll set: %s", __func__, vnd_userial.signal_fd[1], strerror(errno));

    if ((result = close(vnd_userial.event_fd)) < 0)
        HILOGE( "%s (fd:%d) FAILED result:%d", __func__, vnd_userial.event_fd, result);

    close(vnd_userial.cpoll_fd);
    if(vnd_userial.thread_coex_id != NULL){
        if(pthread_join(vnd_userial.thread_coex_id, NULL) != 0){
            HILOGE( "%s vnd_userial.thread_coex_id  pthread_join_failed", __func__);
        }else{
            vnd_userial.thread_coex_id = NULL;
            HILOGE( "%s vnd_userial.thread_coex_id  pthread_join_success", __func__);
        }
    }
    vnd_userial.cpoll_fd = -1;
    vnd_userial.event_fd = -1;
}

static void userial_socket_close(void)
{
    int result;

    if ((vnd_userial.hardware_fd[0] > 0) && (result = close(vnd_userial.hardware_fd[0])) < 0)
        HILOGE( "%s (fd:%d) FAILED result:%d", __func__, vnd_userial.hardware_fd[0], result);

    if (epoll_ctl(vnd_userial.epoll_fd, EPOLL_CTL_DEL, vnd_userial.hardware_fd[1], NULL) == -1)
      HILOGE("%s unable to unregister fd %d from epoll set: %s", __func__, vnd_userial.hardware_fd[1], strerror(errno));

    if (epoll_ctl(vnd_userial.epoll_fd, EPOLL_CTL_DEL, vnd_userial.signal_fd[1], NULL) == -1)
      HILOGE("%s unable to unregister signal fd %d from epoll set: %s", __func__, vnd_userial.signal_fd[1], strerror(errno));

    if ((vnd_userial.hardware_fd[1] > 0) && (result = close(vnd_userial.hardware_fd[1])) < 0)
        HILOGE( "%s (fd:%d) FAILED result:%d", __func__, vnd_userial.hardware_fd[1], result);

    if(vnd_userial.thread_socket_id != NULL){
        if ((result = pthread_join(vnd_userial.thread_socket_id, NULL)) < 0)
            HILOGE( "data thread pthread_join()  vnd_userial.thread_socket_id failed result:%d", result);
        else{
            vnd_userial.thread_socket_id = NULL;
            HILOGE( "data thread pthread_join() vnd_userial.thread_socket_id pthread_join_success result:%d", result);
            }
    }
    if(vnd_userial.epoll_fd > 0)
        close(vnd_userial.epoll_fd);

    if ((vnd_userial.signal_fd[0] > 0) && (result = close(vnd_userial.signal_fd[0])) < 0)
        HILOGE( "%s (signal fd[0]:%d) FAILED result:%d", __func__, vnd_userial.signal_fd[0], result);
    if ((vnd_userial.signal_fd[1] > 0) && (result = close(vnd_userial.signal_fd[1])) < 0)
        HILOGE( "%s (signal fd[1]:%d) FAILED result:%d", __func__, vnd_userial.signal_fd[1], result);

    vnd_userial.epoll_fd = -1;
    vnd_userial.hardware_fd[0] = -1;
    vnd_userial.hardware_fd[1] = -1;
    vnd_userial.signal_fd[0] = -1;
    vnd_userial.signal_fd[1] = -1;
}

void userial_quene_close(void)
{
    RtbQueueFree(vnd_userial.data_order);
    RtbQueueFree(vnd_userial.recv_data);
    RtbQueueFree(vnd_userial.send_data);
}

/*******************************************************************************
**
** Function        userial_vendor_close
**
** Description     Conduct vendor-specific close work
**
** Returns         None
**
*******************************************************************************/
void userial_vendor_close(void)
{
    if (vnd_userial.fd == -1)
        return;


    vnd_userial.thread_running = false;

    Heartbeat_cleanup();
    RTK_btservice_destroyed();
    userial_send_close_signal();
    userial_hardware_close();
    userial_coex_close();
    userial_socket_close();
    userial_quene_close();


    vnd_userial.fd = -1;
    vnd_userial.btdriver_state = false;
    if(rtk_parse_manager) {
        rtk_parse_manager->rtk_parse_cleanup();
    }
    rtk_parse_manager = NULL;

    HILOGD( "%s finish", __func__);
}

void userial_vendor_ioctl(userial_vendor_ioctl_op_t op, void *p_data)
{
    switch(op)
    {
#if (BT_WAKE_VIA_USERIAL_IOCTL==TRUE)
        case USERIAL_OP_ASSERT_BT_WAKE:
            VNDUSERIALDBG("## userial_vendor_ioctl: Asserting BT_Wake ##");
            ioctl(vnd_userial.fd, USERIAL_IOCTL_BT_WAKE_ASSERT, NULL);
            break;

        case USERIAL_OP_DEASSERT_BT_WAKE:
            VNDUSERIALDBG("## userial_vendor_ioctl: De-asserting BT_Wake ##");
            ioctl(vnd_userial.fd, USERIAL_IOCTL_BT_WAKE_DEASSERT, NULL);
            break;

        case USERIAL_OP_GET_BT_WAKE_STATE:
            ioctl(vnd_userial.fd, USERIAL_IOCTL_BT_WAKE_GET_ST, p_data);
            break;
#endif  //  (BT_WAKE_VIA_USERIAL_IOCTL==TRUE)

        default:
            break;
    }
}

void userial_set_bt_interface_state(int bt_on)
{
  if(rtk_parse_manager) {
      rtk_parse_manager->rtk_set_bt_on(bt_on);
  }
}