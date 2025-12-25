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
PATH_ROOT=${CURRENT_DIR}/../../../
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


# flash_device="${PATH_OUT}/openharmony-fs.sdcard"
flash_device=${1}
echo "flash to device $flash_device"
total_size=`expr 128 \* 1024`
dd if=/dev/zero of="${flash_device}" bs=1M count=0 seek="$total_size"
echo "mark gpt"
parted -s "${flash_device}" mklabel gpt #msdos #gpt

dd if="${PATH_OUT}/partition-table.img" of="${flash_device}" conv=notrunc,fsync bs=1M seek=0 status=progress
offset=`"./tools/cix_tool" --flash-tool -d "${PATH_OUT}/partition-table.img" -p boot | awk '{print $1}'`
offset=`expr $offset \* 512 / 1024 / 1024`
echo "boot offset: $offset M bytes"
dd if="${PATH_OUT}/boot.img" of="${flash_device}" conv=notrunc,fsync bs=1M seek=$offset status=progress

offset=`"./tools/cix_tool" --flash-tool -d "${PATH_OUT}/partition-table.img" -p system | awk '{print $1}'`
offset=`expr $offset \* 512 / 1024 / 1024`
echo "system offset: $offset M bytes"
dd if="${OPENHARMONY_IMAGE_DIR}/system.img" of="${flash_device}" conv=notrunc,fsync bs=1M seek=$offset status=progress

offset=`"./tools/cix_tool" --flash-tool -d "${PATH_OUT}/partition-table.img" -p sys_prod | awk '{print $1}'`
offset=`expr $offset \* 512 / 1024 / 1024`
echo "sys_prod offset: $offset M bytes"
dd if="${OPENHARMONY_IMAGE_DIR}/sys_prod.img" of="${flash_device}" conv=notrunc,fsync bs=1M seek=$offset status=progress

offset=`"./tools/cix_tool" --flash-tool -d "${PATH_OUT}/partition-table.img" -p vendor | awk '{print $1}'`
offset=`expr $offset \* 512 / 1024 / 1024`
echo "vendor offset: $offset M bytes"
dd if="${OPENHARMONY_IMAGE_DIR}/vendor.img" of="${flash_device}" conv=notrunc,fsync bs=1M seek=$offset status=progress


offset=`"./tools/cix_tool" --flash-tool -d "${PATH_OUT}/partition-table.img" -p chip_prod | awk '{print $1}'`
offset=`expr $offset \* 512 / 1024 / 1024`
echo "chip_prod offset: $offset M bytes"
dd if="${OPENHARMONY_IMAGE_DIR}/chip_prod.img" of="${flash_device}" conv=notrunc,fsync bs=1M seek=$offset status=progress

offset=`"./tools/cix_tool" --flash-tool -d "${PATH_OUT}/partition-table.img" -p chip_ckm | awk '{print $1}'`
offset=`expr $offset \* 512 / 1024 / 1024`
echo "chip_ckm offset: $offset M bytes"
dd if="${OPENHARMONY_IMAGE_DIR}/chip_ckm.img" of="${flash_device}" conv=notrunc,fsync bs=1M seek=$offset status=progress

offset=`"./tools/cix_tool" --flash-tool -d "${PATH_OUT}/partition-table.img" -p userdata | awk '{print $1}'`
offset=`expr $offset \* 512 / 1024 / 1024`
echo "userdata offset: $offset M bytes"
dd if="${OPENHARMONY_IMAGE_DIR}/userdata.img" of="${flash_device}" conv=notrunc,fsync bs=1M seek=$offset status=progress
