#!/bin/bash

# 获取当前脚本所在目录，即 pz200_patch 目录
PATCH_DIR=$(dirname "$(realpath "$0")")
echo "PATCH_DIR: $PATCH_DIR"

# 获取父目录，即 3588_src_5.0.0R_continue 目录
SOURCE_DIR=$(dirname "$PATCH_DIR")
echo "SOURCE_DIR: $SOURCE_DIR"

# 自动获取 5.0.x_patch 目录下的所有 .patch 文件，并按名称排序
PATCH_FILES=($(find "$PATCH_DIR" -name "*.patch" | sort))

# 检查是否有补丁文件
if [ ${#PATCH_FILES[@]} -eq 0 ]; then
    echo "未找到任何补丁文件，请检查 $PATCH_DIR 目录。"
    exit 1
fi

# 记录失败的补丁数量
FAILED_PATCHES=0

# 循环遍历补丁文件列表
for PATCH_PATH in "${PATCH_FILES[@]}"; do
    # 提取补丁文件名
    PATCH_FILE=$(basename "$PATCH_PATH")
    echo "Checking patch file: $PATCH_PATH"
    # 检查补丁文件是否存在

    # 获取终端宽度并生成相应长度的分割线
    TERM_WIDTH=$(tput cols)
    DIVIDER=$(printf '%*s\n' "$TERM_WIDTH" | tr ' ' '-')
    echo "$DIVIDER"

    if [ -f "$PATCH_PATH" ]; then
        # 去除补丁文件中的 Windows 换行符
        sed -i 's/\r$//' "$PATCH_PATH"
        echo "已去除补丁文件 $PATCH_FILE 中的 Windows 换行符"

        # 解析补丁文件中涉及的源文件
        FILES_TO_PATCH=($(grep '^--- ' "$PATCH_PATH" | cut -d' ' -f2 | sed 's/a\///'))
        for FILE in "${FILES_TO_PATCH[@]}"; do
            FULL_FILE_PATH="$SOURCE_DIR/$FILE"
            if [ -f "$FULL_FILE_PATH" ]; then
                # 去除源文件中的 Windows 换行符
                sed -i 's/\r$//' "$FULL_FILE_PATH"
                echo "已去除源文件 $FILE 中的 Windows 换行符"
            fi
        done

        echo "正在回退补丁：$PATCH_FILE"
        # 切换到源码目录并回退补丁
        (cd "$SOURCE_DIR" && patch -R -p1 < "$PATCH_PATH")
        # 检查 patch 命令的返回状态
        if [ $? -eq 0 ]; then
            echo "补丁 $PATCH_FILE 回退成功"
        else
            echo "补丁 $PATCH_FILE 回退失败，请检查相关错误"
            ((FAILED_PATCHES++))
        fi
    else
        echo "补丁文件 $PATCH_FILE 不存在，请检查文件路径和文件名"
        ((FAILED_PATCHES++))
    fi
done

# 输出补丁文件总数
TOTAL_PATCHES=${#PATCH_FILES[@]}
SUCCESSFUL_PATCHES=$((TOTAL_PATCHES - FAILED_PATCHES))
echo "所有补丁已尝试回退到 $SOURCE_DIR 目录，共回退了 $TOTAL_PATCHES 个补丁文件，其中 $SUCCESSFUL_PATCHES 个成功，$FAILED_PATCHES 个失败。"
    