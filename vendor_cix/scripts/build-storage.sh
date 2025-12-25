#!/usr/bin/env bash

#  Copyright 2022 Cix Technology (Shanghai) Co., Ltd.
#  All Rights Reserved.
#
#  The following programs are the sole property of Cix Technology (Shanghai) Co., Ltd.,
#  and contain its proprietary and confidential information.
#
set -e
isUEFI="1"
boot_size=314572800
CURRENT_DIR=$(cd $(dirname $0);pwd)
OUT_ROOT_DIR=${CURRENT_DIR}/../../../out
OPENHARMONY_IMAGE_DIR=${OUT_ROOT_DIR}/sky1_evb/packages/phone/images

KERNEL_PATH_OUT=${OUT_ROOT_DIR}/kernel/OBJ/linux-6.6
PATH_OUT=${OUT_ROOT_DIR}/images

echo ${KERNEL_PATH_OUT}

mkdir -p "${PATH_OUT}"

./tools/bpttool make_table --input ./partition.bpt --output_gpt "${PATH_OUT}/partition-table.img" --output_json "${PATH_OUT}/partition-table.json"
./tools/bpttool make_table --disk_vector_size 4096 --input ./partition.bpt --output_gpt "${PATH_OUT}/partition-table-4096.img" --output_json "${PATH_OUT}/partition-table-4096.json"


dtbs=($(find "${KERNEL_PATH_OUT}/arch/arm64/boot/dts/cix/" -maxdepth 1 -name "*.dtb" | xargs echo))
count=${#dtbs[@]}
all_dtb=""
for ((i = 0; i < $count; i++)); do
    dtb=${dtbs[$i]##*/}
    all_dtb="${all_dtb} ${PATH_OUT}/${dtb} /${dtb}"
done

if [[ -e ${OPENHARMONY_IMAGE_DIR}/system.img ]]; then
    img2simg ${OPENHARMONY_IMAGE_DIR}/system.img "${PATH_OUT}/system_sparse.img" 1048576
fi
if [[ -e ${OPENHARMONY_IMAGE_DIR}/vendor.img ]]; then
    img2simg ${OPENHARMONY_IMAGE_DIR}/vendor.img "${PATH_OUT}/vendor_sparse.img" 1048576
fi
if [[ -e ${OPENHARMONY_IMAGE_DIR}/userdata.img ]]; then
    img2simg ${OPENHARMONY_IMAGE_DIR}/userdata.img "${PATH_OUT}/userdata_sparse.img" 1048576
fi
if [[ -e ${OPENHARMONY_IMAGE_DIR}/sys_prod.img ]]; then
    img2simg ${OPENHARMONY_IMAGE_DIR}/sys_prod.img "${PATH_OUT}/sys_prod_sparse.img" 1048576
fi

if [[ -e ${OPENHARMONY_IMAGE_DIR}/chip_prod.img ]]; then
    img2simg ${OPENHARMONY_IMAGE_DIR}/chip_prod.img "${PATH_OUT}/chip_prod_sparse.img" 1048576
fi

if [[ -e ${OPENHARMONY_IMAGE_DIR}/chip_ckm.img ]]; then
    img2simg ${OPENHARMONY_IMAGE_DIR}/chip_ckm.img "${PATH_OUT}/chip_ckm_sparse.img" 1048576
fi

if [[ -e ${OPENHARMONY_IMAGE_DIR}/ramdisk.img ]]; then
    7z x -y ${OPENHARMONY_IMAGE_DIR}/ramdisk.img -o${PATH_OUT}/
fi

cp ${KERNEL_PATH_OUT}/arch/arm64/boot/dts/cix/* ${PATH_OUT}/
cp ${KERNEL_PATH_OUT}/arch/arm64/boot/Image ${PATH_OUT}/

./tools/mk-part-fat \
    -o "${PATH_OUT}/boot.img" \
    -s "${boot_size}" \
    -l "ESP" \
    "${CURRENT_DIR}/grub.efi" "/EFI/BOOT/BOOTAA64.EFI" \
    "${CURRENT_DIR}/grub.cfg" "/grub/grub.cfg" \
    "${PATH_OUT}/Image" "/Image" \
    ${all_dtb} \
    "${PATH_OUT}/ramdisk.img" "/ramdisk.img"