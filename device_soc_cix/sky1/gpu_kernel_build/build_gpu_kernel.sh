#! /bin/bash
#
#  Copyright 2024 Cix Technology Group Co., Ltd.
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
PATH_GPU_DRIVER=${2}
PATH_LINUX=${3}

echo "build gpu kernel" ${PATH_ROOT} ${PATH_GPU_DRIVER} ${PATH_LINUX}

export KDIR=${PATH_LINUX}

export CONFIG_MALI_BASE_MODULES=y
export CONFIG_MALI_MEMORY_GROUP_MANAGER=y
export CONFIG_MALI_PROTECTED_MEMORY_ALLOCATOR=y
export CONFIG_MALI_PLATFORM_NAME="sky1"
export CONFIG_MALI_CSF_SUPPORT=y
export CONFIG_MALI_CIX_POWER_MODEL=y

export PATH=${PATH_ROOT}/prebuilts/clang/ohos/linux-x86_64/llvm/bin/:${PATH_ROOT}/prebuilts/develop_tools/pahole/bin/:$PATH
MAKE="make LLVM=1 LLVM_IAS=1 CROSS_COMPILE=aarch64-linux-gnu-"

ARCH=arm64 ${MAKE} -j${PARALLELISM} -C ${PATH_GPU_DRIVER}/drivers/base/arm/
ARCH=arm64 ${MAKE} -j${PARALLELISM} -C ${PATH_GPU_DRIVER}/drivers/gpu/arm/