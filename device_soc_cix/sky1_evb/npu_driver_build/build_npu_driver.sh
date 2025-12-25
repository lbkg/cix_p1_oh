#! /bin/bash
#
#  Copyright 2025 Cix Technology Group Co., Ltd.
#
#  Licensed under the Apache License, Version 2.0 (the "License");
#  you may not use this file except in compliance with the License.
#  You may obtain a copy of the License at
#
#       http://www.apache.org/licenses/LICENSE-2.0
#
#  Unless required by applicable law or agreed to in writing, software
#  distributed under the License is distributed on an "AS IS" BASIS,
#  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#  See the License for the specific language governing permissions and
#  limitations under the License.
#

set -e

PATH_ROOT=${1}
PATH_NPU_DRIVER=${2}
PATH_LINUX=${3}


export KSRC=${PATH_LINUX}
export ARCH="arm64"
export CROSS_COMPILE="aarch64-linux-gnu-"

export COMPASS_DRV_BTENVAR_KMD_DIR=driver
export COMPASS_DRV_BTENVAR_KMD_VERSION=5.10.0
export COMPASS_DRV_BTENVAR_KPATH=${PATH_LINUX}
export BUILD_AIPU_VERSION_KMD=BUILD_ZHOUYI_V3
export BUILD_TARGET_PLATFORM_KMD=BUILD_PLATFORM_SKY1
export BUILD_NPU_DEVFREQ=y


export PATH=${PATH_ROOT}/prebuilts/clang/ohos/linux-x86_64/llvm/bin/:${PATH_ROOT}/prebuilts/develop_tools/pahole/bin/:$PATH
MAKE="make LLVM=1 LLVM_IAS=1 CROSS_COMPILE=aarch64-linux-gnu-"
pushd ${PATH_ROOT}/component/cix_open/npu_driver/driver

ARCH=arm64 ${MAKE} -j${PARALLELISM}

popd
