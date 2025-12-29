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


#include <utils/Log.h>
#include <hdf_log.h>
#include <securec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


void bt_vendor_print(int level, const char *tag, const char *fun, const char *fmt, ...) {
    va_list ap;
    char str[256] = {0};

    va_start(ap, fmt);
    if (vsnprintf_s(str, sizeof(str), sizeof(str), fmt, ap) <= 0) {
        HDF_LOGE("%{public}s, vsnprintf ret failed", __func__);
        va_end(ap);
        return;
    }
    va_end(ap);

    switch(level) {
        case MSG_DEBUG:
            HDF_LOGD("%{public}s: [%{public}s] %{public}s", tag, fun, str);
            break;
        case MSG_INFO:
            HDF_LOGI("%{public}s: [%{public}s] %{public}s", tag, fun, str);
            break;
        case MSG_WARNING:
            HDF_LOGW("%{public}s: [%{public}s] %{public}s", tag, fun, str);
            break;
        case MSG_ERROR:
            HDF_LOGE("%{public}s: [%{public}s] %{public}s", tag, fun, str);
            break;
        default:
            break;
    }
}
