#!/usr/bin/env bash

#  Copyright 2022 Cix Technology (Shanghai) Co., Ltd.
#  All Rights Reserved.
#
#  The following programs are the sole property of Cix Technology (Shanghai) Co., Ltd.,
#  and contain its proprietary and confidential information.
#

CURRENT_DIR=$(cd $(dirname $0);pwd)
IMAGE_DIR=${CURRENT_DIR}/../../../out/images
fastboot flash gpt ${IMAGE_DIR}/partition-table.img
fastboot flash boot ${IMAGE_DIR}/boot.img
fastboot flash system ${IMAGE_DIR}/system_sparse.img
fastboot flash userdata ${IMAGE_DIR}/userdata_sparse.img
fastboot flash vendor ${IMAGE_DIR}/vendor_sparse.img
fastboot flash sys_prod ${IMAGE_DIR}/sys_prod_sparse.img
fastboot flash chip_prod ${IMAGE_DIR}/chip_prod_sparse.img
fastboot flash chip_ckm ${IMAGE_DIR}/chip_ckm_sparse.img