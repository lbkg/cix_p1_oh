#! /bin/bash
#
# Copyright (c) 2021-2023 HiHope Open Source Organization .
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

set -e

pushd ${1}
ROOT_DIR=${5}
export PRODUCT_PATH=${4}
export DEVICE_COMPANY=${6}
export DEVICE_NAME=${7}
export PRODUCT_COMPANY=${8}
KERNEL_VERSION=${9}
KERNEL_FORM=${10}
KERNEL_PROD=${11}
ENABLE_LTO_O0=${12}

KERNEL_SRC_TMP_PATH=${ROOT_DIR}/out/kernel/src_tmp/${KERNEL_VERSION}
KERNEL_OBJ_TMP_PATH=${ROOT_DIR}/out/kernel/OBJ/${KERNEL_VERSION}
KERNEL_SOURCE=${ROOT_DIR}/kernel/linux/${KERNEL_VERSION}
KERNEL_PATCH_PATH=${ROOT_DIR}/kernel/linux/patches/${KERNEL_VERSION}
KERNEL_PATCH=${ROOT_DIR}/kernel/linux/patches/${KERNEL_VERSION}/${DEVICE_NAME}_patch/kernel.patch
BUILD_SCRIPT_PATH=${3}
NEWIP_PATCH_FILE=${ROOT_DIR}/kernel/linux/common_modules/newip/apply_newip.sh
TZDRIVER_PATCH_FILE=${ROOT_DIR}/kernel/linux/common_modules/tzdriver/apply_tzdriver.sh
XPM_PATCH_FILE=${ROOT_DIR}/kernel/linux/common_modules/xpm/apply_xpm.sh
CED_PATCH_FILE=${ROOT_DIR}/kernel/linux/common_modules/container_escape_detection/apply_ced.sh
HIDEADDR_PATCH_FILE=${ROOT_DIR}/kernel/linux/common_modules/memory_security/apply_hideaddr.sh
QOS_AUTH_PATCH_FILE=${ROOT_DIR}/kernel/linux/common_modules/qos_auth/apply_qos_auth.sh
UNIFIED_COLLECTION_PATCH_FILE=${ROOT_DIR}/kernel/linux/common_modules/ucollection/apply_ucollection.sh
CODE_SIGN_PATCH_FILE=${ROOT_DIR}/kernel/linux/common_modules/code_sign/apply_code_sign.sh

# 标准系统提供的oh启动必须的内核配置项
HARMONY_CONFIG_PATH=${ROOT_DIR}/kernel/linux/config/${KERNEL_VERSION}
DEVICE_CONFIG_PATH=${ROOT_DIR}/kernel/linux/config/${KERNEL_VERSION}/${DEVICE_NAME}
DEFCONFIG_BASE_FILE=${HARMONY_CONFIG_PATH}/base_defconfig
DEFCONFIG_TYPE_FILE=${HARMONY_CONFIG_PATH}/type/standard_defconfig
DEFCONFIG_FORM_FILE=${HARMONY_CONFIG_PATH}/form/${KERNEL_FORM}_defconfig

# cix自己的内核配置
# CIXCONFIG_FILE=${ROOT_DIR}/kernel/linux/linux-6.6/arch/arm64/configs/cix.config
# CIXDEFCONFIG_FILE=${ROOT_DIR}/kernel/linux/linux-6.6/arch/arm64/configs/defconfig
CIXCONFIG_FILE=${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cfg/cix.config
CIXDEFCONFIG_FILE=${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cfg/defconfig
CIXOHCONFIG_FILE=${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cfg/cix_oh.config

RAMDISK_ARG="disable_ramdisk"
MAKE_OHOS_ENV="GPUDRIVER=mali"
export KBUILD_OUTPUT=${KERNEL_OBJ_TMP_PATH}

source ${BUILD_SCRIPT_PATH}/kernel/kernel_source_checker.sh

for i in "$@"; do
    echo $i
    case $i in
    enable_ramdisk)
        RAMDISK_ARG=enable_ramdisk
        ;;
    enable_mesa3d)
        MAKE_OHOS_ENV="GPUDRIVER=mesa3d"
        ;;
    esac
done

function copy_and_patch_kernel_source() {
    rm -rf ${KERNEL_SRC_TMP_PATH}
    mkdir -p ${KERNEL_SRC_TMP_PATH}

    rm -rf ${KERNEL_OBJ_TMP_PATH}
    mkdir -p ${KERNEL_OBJ_TMP_PATH}

    cp -arf ${KERNEL_SOURCE}/* ${KERNEL_SRC_TMP_PATH}/

    cd ${KERNEL_SRC_TMP_PATH}

    #HDF patch
    bash ${ROOT_DIR}/drivers/hdf_core/adapter/khdf/linux/patch_hdf.sh ${ROOT_DIR} ${KERNEL_SRC_TMP_PATH} ${KERNEL_PATCH_PATH} ${DEVICE_NAME}

    # 编译hdf驱动需要，不编译hdf驱动话需要注释
    #update linux-6.6 kernel stdarg.h path to linux/stdarg.h
    if [ ${KERNEL_VERSION} == "linux-6.6" ]; then
        sed -i 's/<stdarg.h>/<linux\/stdarg.h>/' ${KERNEL_SRC_TMP_PATH}/bounds_checking_function/include/securec.h
    fi

    #kernel patch
    #cix_p1芯片相关内核代码
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/cix.patch
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/cix_scripts.patch
    #修复cix oh社区内核6.6.89升级成6.6.101的补丁冲突
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/cix_kernel_6.6.101_fix_error_patch/1_fix.patch
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/cix_kernel_6.6.101_fix_error_patch/2_fix.patch
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/cix_kernel_6.6.101_fix_error_patch/3_fix.patch
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/cix_kernel_6.6.101_fix_error_patch/4_fix.patch
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/cix_kernel_6.6.101_fix_error_patch/5_fix.patch
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/cix_kernel_6.6.101_fix_error_patch/6_fix.patch
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/cix_kernel_6.6.101_fix_error_patch/7_fix.patch
    
    # 修复编译报错
    # 从3568补丁里面提取的缺少的头文件，d佬整理的，感谢D佬，d佬万岁！！！
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/0001-fix-.h.patch
    # 从3568补丁里面提取的，d佬整理的，感谢D佬，d佬万岁！！！
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/0001-fix-build.patch
    # 从3568补丁里面提取的ashmem驱动，d佬整理的，感谢D佬，d佬万岁！！！
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/0001-ashmem.patch
    # 从3568补丁里面提取，d佬整理的，感谢D佬，d佬万岁！！！
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/0001-fix-kconfig.patch
    # 从3568补丁里面提取，d佬整理的，感谢D佬，d佬万岁！！！
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/0001-fix-scripts.patch
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/0002-fix-watchdog.patch
    # 修复hungtask_base驱动接口报错
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/0001-fix-hungtask_base.patch 
    # 修复hdf编译报错
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/0003-fix-hdf.patch
    # 修复code_sign编译报错
    patch -p1 < ${ROOT_DIR}/device/board/cix/sky1_evb/kernel/cix_p1_patch/0004-fix-code_sign.pacth

    #newip
    if [ -f $NEWIP_PATCH_FILE ]; then
        bash $NEWIP_PATCH_FILE ${ROOT_DIR} ${KERNEL_SRC_TMP_PATH} ${DEVICE_NAME} ${KERNEL_VERSION}
    fi

    #tzdriver
    if [ -f $TZDRIVER_PATCH_FILE ]; then
        bash $TZDRIVER_PATCH_FILE ${ROOT_DIR} ${KERNEL_SRC_TMP_PATH} ${DEVICE_NAME} ${KERNEL_VERSION}
    fi

    #xpm
    if [ -f $XPM_PATCH_FILE ]; then
        bash $XPM_PATCH_FILE ${ROOT_DIR} ${KERNEL_SRC_TMP_PATH} ${DEVICE_NAME} ${KERNEL_VERSION}
    fi

    #ced
    if [ -f $CED_PATCH_FILE ]; then
        bash $CED_PATCH_FILE ${ROOT_DIR} ${KERNEL_SRC_TMP_PATH} ${DEVICE_NAME} ${KERNEL_VERSION}
    fi

    #qos_auth
    if [ -f $QOS_AUTH_PATCH_FILE ]; then
        bash $QOS_AUTH_PATCH_FILE ${ROOT_DIR} ${KERNEL_SRC_TMP_PATH} ${DEVICE_NAME} ${KERNEL_VERSION}
    fi

    #hideaddr
    if [ -f $HIDEADDR_PATCH_FILE ]; then
        bash $HIDEADDR_PATCH_FILE ${ROOT_DIR} ${KERNEL_SRC_TMP_PATH} ${DEVICE_NAME} ${KERNEL_VERSION}
    fi

    #ucollection
    if [ -f $UNIFIED_COLLECTION_PATCH_FILE ]; then
        bash $UNIFIED_COLLECTION_PATCH_FILE ${ROOT_DIR} ${KERNEL_SRC_TMP_PATH} ${DEVICE_NAME} ${KERNEL_VERSION}
    fi

    #code_sign
    if [ -f $CODE_SIGN_PATCH_FILE ]; then
        bash $CODE_SIGN_PATCH_FILE ${ROOT_DIR} ${KERNEL_SRC_TMP_PATH} ${DEVICE_NAME} ${KERNEL_VERSION}
    fi

    #config
    if [ ! -f "$DEFCONFIG_FORM_FILE" ]; then
        DEFCONFIG_FORM_FILE=
        echo "warning no form config file $(DEFCONFIG_FORM_FILE)"
    fi
    if [ ! -f "$DEFCONFIG_PROC_FILE" ]; then
        DEFCONFIG_PROC_FILE=
        echo "warning no prod config file $(DEFCONFIG_PROC_FILE)"
    fi
    bash ${ROOT_DIR}/kernel/linux/${KERNEL_VERSION}/scripts/kconfig/merge_config.sh -O ${KERNEL_SRC_TMP_PATH}/arch/arm64/configs/ -m ${CIXDEFCONFIG_FILE} ${DEFCONFIG_TYPE_FILE} ${DEFCONFIG_FORM_FILE} ${DEFCONFIG_ARCH_FILE} ${DEFCONFIG_PROC_FILE} ${DEFCONFIG_BASE_FILE} ${CIXCONFIG_FILE} ${CIXOHCONFIG_FILE}
    cp ${KERNEL_SRC_TMP_PATH}/arch/arm64/configs/.config ${KERNEL_SRC_TMP_PATH}/arch/arm64/configs/sky1_evb_linux_defconfig

    #selinux config patch
    for arg in "$@"; do
        if [ "$arg" = "is_release" ]; then
            echo "close selinux kernel config CONFIG_SECURITY_SELINUX_DEVELOP in release version"
            ${KERNEL_SOURCE}/scripts/config --file ${KERNEL_SRC_TMP_PATH}/arch/arm64/configs/sky1_evb_linux_defconfig -d SECURITY_SELINUX_DEVELOP
        fi
    done

    cp ${BUILD_SCRIPT_PATH}/kernel/make-ohos.sh ${KERNEL_SRC_TMP_PATH}/

}

set +e
is_kernel_change ${ROOT_DIR}
KERNEL_SOURCE_CHANGED=$?
set -e
if [ ${KERNEL_SOURCE_CHANGED} -ne 0 ]; then
    echo "kernel or it's deps changed, start source update."
    copy_and_patch_kernel_source
else
    echo "no changes to kernel, skip source copy."
fi

if [ ${KERNEL_VERSION} == "linux-6.6" ]; then
sed -i 's/"stdarg.h"/"linux\/stdarg.h"/' ${ROOT_DIR}/drivers/hdf_core/framework/support/platform/src/fwk/platform_device.c
fi

cd ${KERNEL_SRC_TMP_PATH}

eval $MAKE_OHOS_ENV ./make-ohos.sh sky1_evb $RAMDISK_ARG ${ENABLE_LTO_O0}

# revert linux-6.6 hdf stdarg.h path
if [ ${KERNEL_VERSION} == "linux-6.6" ]; then
    sed -i 's/"linux\/stdarg.h"/"stdarg.h"/' ${ROOT_DIR}/drivers/hdf_core/framework/support/platform/src/fwk/platform_device.c
fi

popd