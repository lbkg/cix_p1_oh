#!/bin/bash

# 检查是否提供了目标目录和可选参数作为参数
if [ $# -lt 1 ]; then
    echo "使用方法: $0 <目标目录> [-undo]"
    exit 1
fi

destination="$1"
undo=false

# 检查是否提供了 -undo 参数
if [ $# -eq 2 ] && [ "$2" == "-undo" ]; then
    undo=true
fi

# 检查目标目录是否存在，如果不存在则退出
if [ ! -d "$destination" ]; then
    echo "目标目录不存在"
    exit 1
fi

# 获取当前目录
current_dir=$(pwd)

# 定义关联数组存储源目录和目标目录的对应关系
declare -A dir_mapping=(
    ["$current_dir/cix_component"]="$destination/cix_component"
    ["$current_dir/cix_patch"]="$destination/cix_patch"
    ["$current_dir/device_board_cix"]="$destination/device/board/cix"
    ["$current_dir/device_soc_cix"]="$destination/device/soc/cix"
    ["$current_dir/vendor_cix"]="$destination/vendor/cix"
    ["$current_dir/6.0_tag_kernel_linux_patches_linux-6.6_common_patch"]="$destination/kernel/linux/patches/linux-6.6/common_patch"
    ["$current_dir/6.0_tag_kernel_linux_config_linux-6.6"]="$destination/kernel/linux/config/linux-6.6"
)

if [ "$undo" = true ]; then
    # 撤销复制操作
    echo "正在撤销复制操作..."
    for target in "${dir_mapping[@]}"; do
        echo "尝试删除 $target"
        rm -rf "$target"
    done
    echo "复制操作已撤销"
else
    # 创建所有必需的父目录
    for target in "${dir_mapping[@]}"; do
        mkdir -p "$(dirname "$target")"
    done

    # 直接执行复制操作，cp -R 会自动创建不存在的目标目录
    echo "正在执行复制操作..."
    for source in "${!dir_mapping[@]}"; do
        target="${dir_mapping[$source]}"
        echo "尝试复制 $source 到 $target"
        cp -R "$source" "$target"
        if [ $? -ne 0 ]; then
            echo "复制 $source 失败"
        fi
    done
    echo "复制操作完成"
fi
