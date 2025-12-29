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

ROOT_DIR=${1}
KO_OUT_DIR=${2}
KERNEL_MODULES_TXT=${3}

export PATH=${ROOT_DIR}/out/kernel/OBJ/linux-6.6/scripts/:$PATH

if [ -d "${KO_OUT_DIR}" ]; then
    echo "The ko build out dir exist"
else
    mkdir -p ${KO_OUT_DIR}
fi

if [ ! -f "$KERNEL_MODULES_TXT" ]; then
    echo "KERNEL_MODULES_TXT is not exit"
    exit 1
fi

while IFS= read -r line || [ -n "$line" ]; do
    echo "$line"

    # 检查文件是否存在且是普通文件
    if [ ! -f "${ROOT_DIR}/${line}" ]; then
        echo "Error: ${ROOT_DIR}/${line} is not a file or does not exist"
        continue
    fi

    # 执行签名操作
    ${ROOT_DIR}/out/kernel/OBJ/linux-6.6/scripts/sign-file sha512 \
    ${ROOT_DIR}/out/kernel/OBJ/linux-6.6/certs/signing_key.pem \
    ${ROOT_DIR}/out/kernel/OBJ/linux-6.6/certs/signing_key.pem \
    ${ROOT_DIR}/${line}

    # 检查签名是否成功
    if [ $? -eq 0 ]; then
        echo "Success: ${line} signed successfully"
    else
        echo "Error: Failed to sign ${line}"
        exit 1
    fi

    cp -rf ${ROOT_DIR}/${line} ${KO_OUT_DIR}/
done < "$KERNEL_MODULES_TXT"

exit 0