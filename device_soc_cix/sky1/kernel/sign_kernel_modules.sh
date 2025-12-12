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

while IFS= read -r line; do
    echo "$line"
    if [[ "$line" == *"kernel/linux/linux-6.6"* ]]; then
        line=$(echo ${line} | sed 's/kernel\/linux/out\/kernel\/OBJ/')
    fi
    ${ROOT_DIR}/out/kernel/OBJ/linux-6.6/scripts/sign-file sha512 ${ROOT_DIR}/out/kernel/OBJ/linux-6.6/certs/signing_key.pem ${ROOT_DIR}/out/kernel/OBJ/linux-6.6/certs/signing_key.pem ${ROOT_DIR}/${line}

    cp -rf ${ROOT_DIR}/${line} ${KO_OUT_DIR}/
done < "$KERNEL_MODULES_TXT"

exit 0