/*
*  Copyright 2024 Cix Technology Group Co., Ltd.
*
*  Licensed under the Apache License, Version 2.0 (the "License");
*  you may not use this file except in compliance with the License.
*  You may obtain a copy of the License at
*
*       http://www.apache.org/licenses/LICENSE-2.0
*
*  Unless required by applicable law or agreed to in writing, software
*  distributed under the License is distributed on an "AS IS" BASIS,
*  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
*  See the License for the specific language governing permissions and
*  limitations under the License.
*/
#ifndef BT_VENDOR_LOG_H
#define BT_VENDOR_LOG_H

#include <stdint.h>
#include <stdlib.h>

enum {
    MSG_ERROR, MSG_WARNING, MSG_INFO, MSG_DEBUG
};

void bt_vendor_print(int level, const char *tag, const char *fun, const char *fmt, ...);

#define HILOGD(fmt, ...) bt_vendor_print(MSG_DEBUG, LOG_TAG, __func__, fmt, ##__VA_ARGS__)
#define HILOGI(fmt, ...) bt_vendor_print(MSG_INFO, LOG_TAG, __func__, fmt, ##__VA_ARGS__)
#define HILOGW(fmt, ...) bt_vendor_print(MSG_WARNING, LOG_TAG, __func__, fmt, ##__VA_ARGS__)
#define HILOGE(fmt, ...) bt_vendor_print(MSG_ERROR, LOG_TAG, __func__, fmt, ##__VA_ARGS__)

#endif