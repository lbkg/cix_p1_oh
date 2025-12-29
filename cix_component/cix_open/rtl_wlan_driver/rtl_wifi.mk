#  Copyright 2024 Cix Technology Group Co., Ltd.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# Description: build RTL WLAN OOT kernel module for cix Android product
# Author: Lihua Liu
# Date: 2022-12-15
# Revision: original v1.0
#

KERNEL_DIR := $(TARGET_OUT_INTERMEDIATES)/KERNEL_OBJ
TARGET_ARCH := $(TARGET_KERNEL_ARCH)
RTL_WIFI_CROSS_COMPILE := aarch64-linux-gnu-

RTL_WIFI_SRC_PATH := $(RTL_WLAN_PATH)
RTL_WIFI_OUT := $(TARGET_OUT_INTERMEDIATES)/RTL_WIFI_OBJ

KERNEL_CFLAGS ?= KCFLAGS=-mno-android
ARCH ?= $(TARGET_ARCH)

RTL_WIFI_KERNELENVSH := $(RTL_WIFI_OUT)/kernelenv.sh
$(RTL_WIFI_KERNELENVSH):
	mkdir -p $(RTL_WIFI_OUT)
	echo 'export KSRC=$(KERNEL_DIR)' > $(RTL_WIFI_KERNELENVSH)
	echo 'export CROSS_COMPILE=$(RTL_WIFI_CROSS_COMPILE)' >> $(RTL_WIFI_KERNELENVSH)
	echo 'export ARCH=$(ARCH)' >> $(RTL_WIFI_KERNELENVSH)

rtlwifi: $(RTL_WIFI_KERNELENVSH) $(RTL_WIFI_SRC_PATH)
	$(hide) if [ ${clean_build} = 1 ]; then \
		PATH=$$PATH $(MAKE)  -C $(RTL_WIFI_SRC_PATH) ANDROID=yes clean; \
	fi
	@ . $(RTL_WIFI_KERNELENVSH); $(kernel_build_shell_env) \
	$(MAKE)  -C $(RTL_WIFI_SRC_PATH) ANDROID=yes \
		$(CLANG_TO_COMPILE) \
		$(KERNEL_CFLAGS) \
		ARCH=$(ARCH) \
		DEBUG=$(DEBUG);
	cp $(RTL_WIFI_SRC_PATH)/rtl_wlan.ko $(RTL_WIFI_OUT);
