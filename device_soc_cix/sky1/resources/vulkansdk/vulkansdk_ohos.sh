set -eu

usage() {
    echo "Script to build repositories that are useful for Vulkan development"
    echo ""
    echo "Usage: $0 [OPTIONS...] [REPOS...]"
    echo "OPTIONS:"
    echo "    --help|-h|help"
    echo "        prints this usage and exits"
    echo "    --clean|-c"
    echo "        deletes all the build directories and exits"
    echo "    --debug|-d"
    echo "        build binaries as debuggable (will replace existing binaries)"
    echo "    --numjobs <number>|-j <number>"
    echo "        specify the number of jobs to use for building; defaults to using 1 job"
    echo "    --maxjobs"
    echo "        uses nproc to use maximum jobs as possible for building"
    echo "    --skip-installing-deps|--disable-installing-deps|--skip-deps|--no-deps"
    echo "        skips attempting to install package dependencies to build SDK"
    echo "    --skip-building|--disable-building|--no-building"
    echo "        skips building the repository but will still clone it into the source directory"
    echo "REPOS:"
    echo "    Any or no repositories can be specified for building. If none are specified, then everything is built"
    echo ""
    echo "    Repositories that can be specified:"
    echo "        [glslang] [vulkan-headers] [vulkan-loader|loader]"
    echo "        [vulkan-validationlayers|layers] [vulkan-tools|tools] [vulkantools|lunarg-tools]"
    echo "        [shaderc] [spirv-headers] [spirv-tools|spirvtools] [spirv-cross|spirvcross]"
    echo "        [gfxreconstruct] [spirv-reflect] [vulkan-extensionlayer] [vulkan-profiles]"
    echo "        [DirectXShaderCompiler|dxc] [volk] [VulkanMemoryAllocator|vma] [VulkanCapsViewer|vcv]"
    echo "        [Vulkan-Utilities-Library|vul] [slang]"
    echo ""
    echo "        [all]"
    echo "            this will build all the repositories, same as specifying no repositories"
    echo "EXAMPLES:"
    echo "    './vulkansdk --maxjobs' this will build everything and use as many jobs as possible"
    echo "    './vulkansdk -j 4 vulkan-validationlayers' this will build vulkan-validationlayers using 4 jobs"
    echo "    './vulkansdk --debug vulkan-loader' this will build a debuggable loader"
    echo "    './vulkansdk --clean' deletes all the build directories and exits"
    echo "    './vulkansdk glslang vulkan-tools' builds glslang and vulkan-tools"
    echo ""
    exit
}

clone_pull_repo() {
    REPO_DIR=$1
    REPO_URL=$2
    REPO_REF=$3
    if [ -d ${REPO_DIR} ]; then
        git -C "${REPO_DIR}" checkout "${REPO_REF}"
        git -C "${REPO_DIR}" pull origin "${REPO_REF}"
    else
        git -C "${SOURCEDIR}" clone --recurse-submodules "${REPO_URL}" "${REPO_DIR}"
        git -C "${REPO_DIR}" checkout "${REPO_REF}"
    fi
    [ -f "${REPO_DIR}/.gitmodules" ] && git -C "${REPO_DIR}" submodule update || true
}



################################################################################################################################################
START_TIME=$(date +%s)
script_realpath=$(readlink -f "$0")

# 初始化为脚本路径
ohos_root="$script_realpath"

# 循环向上取 6 次父目录
for ((i=0; i<7; i++)); do
    ohos_root=$(dirname "$ohos_root")
done

echo "脚本路径: $script_realpath"
echo "ohos源码目录: $ohos_root"

# 查找 prebuilts/ohos-sdk/linux 下的数字目录，并检查是否存在 cmake
find_sdk_dir() {
    local sdk_base="$ohos_root/prebuilts/ohos-sdk/linux"
    local possible_versions=("18" "19" "20" "21" "22")  # 常见的 SDK 版本
    
    for version in "${possible_versions[@]}"; do
        local cmake_path="$sdk_base/$version/native/build-tools/cmake/bin/cmake"
        if [[ -f "$cmake_path" ]]; then
            echo "$version"
            return 0
        fi
    done

    # 如果没有匹配的版本，尝试自动查找最新版本
    local latest_sdk=$(find "$sdk_base" -maxdepth 1 -type d -name "[0-9]*" | sort -Vr | head -n 1)
    if [[ -n "$latest_sdk" ]]; then
        local version=$(basename "$latest_sdk")
        local cmake_path="$sdk_base/$version/native/build-tools/cmake/bin/cmake"
        if [[ -f "$cmake_path" ]]; then
            echo "$version"
            return 0
        fi
    fi

    echo "错误: 找不到有效的 OHOS SDK 版本！" >&2
    exit 1
}

sdk_version=$(find_sdk_dir)

CMAKE="$ohos_root/prebuilts/ohos-sdk/linux/$sdk_version/native/build-tools/cmake/bin/cmake"
OHOS_TOOLCHAIN_FILE="$ohos_root/prebuilts/ohos-sdk/linux/$sdk_version/native/build/cmake/ohos.toolchain.cmake"\

##############################################################################################
# 复制ohos.toolchain.cmake成ohos.toolchain_tmp.cmake

# 获取原始文件路径
original_file="$OHOS_TOOLCHAIN_FILE"
# 提取目录路径并构造新文件路径
dest_file="$(dirname "$original_file")/ohos.toolchain_tmp.cmake"
# 执行复制操作
cp -f "$original_file" "$dest_file"
# 验证操作结果
if [ -f "$dest_file" ]; then
    echo "复制成功: 文件已保存至 $dest_file"
else
    echo "错误: 文件复制失败!" >&2
    exit 1
fi
##############################################################################################
# 使用sed删除ohos.toolchain_tmp.cmake中set(TOOLCHAIN_ROOT_PATH "${OHOS_SDK_NATIVE}/llvm")这一行

sed -i '\|set(TOOLCHAIN_ROOT_PATH "${OHOS_SDK_NATIVE}/llvm")|d' "$dest_file"

# 验证修改
if grep -q 'set(TOOLCHAIN_ROOT_PATH "${OHOS_SDK_NATIVE}/llvm")' "$dest_file"; then
    echo "错误: 行删除失败!" >&2
    exit 1
else
    echo "修改成功: 指定行已从 $dest_file 中删除"
fi
##############################################################################################

OHOS_TOOLCHAIN_TMP_FILE="$dest_file"

echo "使用 OHOS SDK 版本: $sdk_version"
echo "CMake 路径: $CMAKE"
echo "OHOS 工具链文件: $OHOS_TOOLCHAIN_FILE"

################################################################################################################################################

build_spirv_headers() {
    echo "~~~Building SPIRV-Headers~~~"
    clone_pull_repo "${SPIRV_HEADERS_DIR}" "https://github.com/KhronosGroup/SPIRV-Headers.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return
    ${CMAKE} -S "${SPIRV_HEADERS_DIR}" \
          -B "${SPIRV_HEADERS_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="Release" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --install "${SPIRV_HEADERS_DIR}/${BUILD_DIR}"
}

build_spirv_tools() {
    echo "~~~Building SPIRV-Tools~~~"
    clone_pull_repo "${SPIRV_TOOLS_DIR}" "https://github.com/KhronosGroup/SPIRV-Tools.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return
    ${CMAKE} -S "${SPIRV_TOOLS_DIR}" \
          -B "${SPIRV_TOOLS_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELEASE_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DSPIRV-Headers_SOURCE_DIR="$ARCHDIR" \
          -DSPIRV_SKIP_TESTS="ON" \
          -DBUILD_CUBE="OFF" \
          -DSPIRV_TOOLS_BUILD_STATIC="ON" \
          -DSPIRV_TOOLS_LIBRARY_TYPE="STATIC" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_TMP_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${SPIRV_TOOLS_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${SPIRV_TOOLS_DIR}/${BUILD_DIR}"
}

build_glslang() {
    echo "~~~Building glslang~~~"
    clone_pull_repo "${GLSL_DIR}" "https://github.com/KhronosGroup/glslang.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return
    # Build for dynamic libraries
    ${CMAKE} -S "${GLSL_DIR}" \
          -B "${GLSL_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELEASE_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DCMAKE_PREFIX_PATH="${ARCHDIR}/lib/cmake/" \
          -DALLOW_EXTERNAL_SPIRV_TOOLS="ON" \
          -DBUILD_SHARED_LIBS="OFF" \
          -DGLSLANG_TESTS="OFF" \
          -DENABLE_OPT=0 \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${GLSL_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${GLSL_DIR}/${BUILD_DIR}"
    # Build again for static libraries
    ${CMAKE} -S "${GLSL_DIR}" \
          -B "${GLSL_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELEASE_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DCMAKE_PREFIX_PATH="${ARCHDIR}/lib/cmake/" \
          -DALLOW_EXTERNAL_SPIRV_TOOLS="ON" \
          -DBUILD_SHARED_LIBS="OFF" \
          -DGLSLANG_TESTS="OFF" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${GLSL_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${GLSL_DIR}/${BUILD_DIR}"
    ln -sfrv "$BINDIR/glslang" "$BINDIR/glslangValidator"
}

build_headers() {
    echo "~~~Building Vulkan-Headers~~~"
    clone_pull_repo "${VH_DIR}" "https://github.com/KhronosGroup/Vulkan-Headers.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return
    ${CMAKE} -S "${VH_DIR}" \
          -B "${VH_DIR}/${BUILD_DIR}" \
          -G "Ninja" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELEASE_TYPE" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --install "${VH_DIR}/${BUILD_DIR}"
}

build_loader() {
   
    echo "~~~Building Vulkan-Loader~~~"
    clone_pull_repo "${VL_DIR}" "https://github.com/KhronosGroup/Vulkan-Loader.git" "vulkan-sdk-1.4.313"
    
    # 打入补丁修复编译问题
    patch -d "$VL_DIR" -p1 < $(dirname "$script_realpath")/01_Vulkan-Loader.patch

    [ ${DO_BUILD} -eq 0 ] && return

    ${CMAKE} -S "${VL_DIR}" \
          -B "${VL_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELDEBINFO_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DVULKAN_HEADERS_INSTALL_DIR="$ARCHDIR" \
          -DSYSCONFDIR="/etc" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${VL_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${VL_DIR}/${BUILD_DIR}"
}

build_vulkan_utility_libraries() {
    echo "~~~Building Vulkan-Utility-Libraries~~~"
    clone_pull_repo "${VUL_DIR}" "https://github.com/KhronosGroup/Vulkan-Utility-Libraries.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return

    patch -d "$VUL_DIR" -p1 < $(dirname "$script_realpath")/09_Vulkan-Utility-Libraries.patch

    ${CMAKE} -S "${VUL_DIR}" \
          -B "${VUL_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELEASE_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DVULKAN_HEADERS_INSTALL_DIR="$ARCHDIR" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${VUL_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${VUL_DIR}/${BUILD_DIR}"
}

build_validation_layers() {
    echo "~~~Building Vulkan-ValidationLayers~~~"
    clone_pull_repo "${VV_DIR}" "https://github.com/KhronosGroup/Vulkan-ValidationLayers.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return
    ${CMAKE} -S "${VV_DIR}" \
          -B "${VV_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELDEBINFO_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DVULKAN_HEADERS_INSTALL_DIR="$ARCHDIR" \
          -DGLSLANG_INSTALL_DIR="$ARCHDIR" \
          -DSPIRV_HEADERS_INSTALL_DIR="$ARCHDIR" \
          -DSPIRV_TOOLS_INSTALL_DIR="$ARCHDIR" \
          -DBUILD_TESTS="OFF" \
          -DBUILD_WSI_XCB_SUPPORT="OFF" \
          -DBUILD_WSI_XLIB_SUPPORT="OFF" \
          -DANNOTATED_SPEC_LINK="\"https://vulkan.lunarg.com/doc/view/1.4.313.0/linux/antora/spec/latest/\"" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_TMP_FILE} \
          -DCMAKE_ANDROID_ARCH_ABI="arm64-v8a" \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${VV_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${VV_DIR}/${BUILD_DIR}"
}

build_extension_layer() {
    echo "~~~Building Vulkan-ExtensionLayer~~~"
    clone_pull_repo "${EXT_LAYER_DIR}" "https://github.com/KhronosGroup/Vulkan-ExtensionLayer.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return
    ${CMAKE} -S "${EXT_LAYER_DIR}" \
          -B "${EXT_LAYER_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELDEBINFO_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DVULKAN_HEADERS_INSTALL_DIR="$ARCHDIR" \
          -DSPIRV_HEADERS_INSTALL_DIR="$ARCHDIR" \
          -DSPIRV_TOOLS_INSTALL_DIR="$ARCHDIR" \
          -DBUILD_TESTS="OFF" \
          -DBUILD_WSI_XCB_SUPPORT="OFF" \
          -DBUILD_WSI_XLIB_SUPPORT="OFF" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${EXT_LAYER_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${EXT_LAYER_DIR}/${BUILD_DIR}"
}

build_tools() {
    echo "~~~Building Vulkan-Tools~~~"
    clone_pull_repo "${VT_DIR}" "https://github.com/KhronosGroup/Vulkan-Tools.git" "vulkan-sdk-1.4.313"
    
    # 打入补丁修复编译问题
    patch -d "$VT_DIR" -p1 < $(dirname "$script_realpath")/02_Vulkan-Tools.patch
    
    [ ${DO_BUILD} -eq 0 ] && return

    ${CMAKE} -S "${VT_DIR}" \
          -B "${VT_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELDEBINFO_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DVULKAN_LOADER_INSTALL_DIR="$ARCHDIR" \
          -DVULKAN_HEADERS_INSTALL_DIR="$ARCHDIR" \
          -DVOLK_INSTALL_DIR="$ARCHDIR" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${VT_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${VT_DIR}/${BUILD_DIR}"
}

build_lunarg_tools() {
    echo "~~~Building LunarG VulkanTools~~~"
    clone_pull_repo "${LGVT_DIR}" "https://github.com/LunarG/VulkanTools.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return
    ${CMAKE} -S "${LGVT_DIR}" \
          -B "${LGVT_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELDEBINFO_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DVULKAN_HEADERS_INSTALL_DIR="$ARCHDIR" \
          -DVULKAN_LOADER_INSTALL_DIR="$ARCHDIR" \
          -DVULKAN_UTILITY_LIBRARIES_INSTALL_DIR="$ARCHDIR" \
          -DJSONCPP_INSTALL_DIR="${JSONCPP_DIR}/${BUILD_DIR}/install/" \
          -DVALIJSON_INSTALL_DIR="${VALIJSON_DIR}/${BUILD_DIR}/install/" \
          -DBUILD_TESTS="OFF" \
          -DBUILD_VIA="OFF" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${LGVT_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${LGVT_DIR}/${BUILD_DIR}"
}

build_shaderc() {
    echo "~~~Building shaderc~~~"
    clone_pull_repo "${SHADERC_DIR}" "https://github.com/google/shaderc.git" "6f54d48630433cf918dfb98a89a09ea9a01669bf"

    [ ${DO_BUILD} -eq 0 ] && return
    cd "${SHADERC_DIR}" && python3 update_shaderc_sources.py && cd "${SDKDIR}"
    sed -i 's#\$<NOT:${SKIP_GLSLANG_INSTALL}>#OFF#g' "${SHADERC_DIR}/src/third_party/CMakeLists.txt"

    # 打入补丁修复编译问题
    patch -d "$SHADERC_DIR" -p1 < $(dirname "$script_realpath")/03_Shaderc.patch
    patch -d "$SHADERC_DIR" -p1 < $(dirname "$script_realpath")/04_Shaderc.patch
    patch -d "$SHADERC_DIR" -p1 < $(dirname "$script_realpath")/05_Shaderc.patch
    ${CMAKE} -S "${SHADERC_DIR}/src/" \
          -B "${SHADERC_DIR}/src/${BUILD_DIR}" \
          -G"Unix Makefiles" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELEASE_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DSHADERC_SKIP_INSTALL="ON" \
          -DSHADERC_ENABLE_INSTALL="ON" \
          -DSHADERC_SKIP_TESTS="ON" \
          -DSKIP_SPIRV_TOOLS_INSTALL="ON" \
          -DSKIP_GLSLANG_INSTALL="ON" \
          -DSKIP_GOOGLETEST_INSTALL="ON" \
          -DSHADERC_SKIP_EXAMPLES="ON" \
          -DSHADERC_SKIP_COPYRIGHT_CHECK="ON" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${SHADERC_DIR}/src/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${SHADERC_DIR}/src/${BUILD_DIR}"
    install -vm644 "${SHADERC_DIR}/src/${BUILD_DIR}/libshaderc_util/libshaderc_util.a" "$LIBDIR"
}

build_spirv_cross() {
    echo "~~~Building SPIRV-Cross~~~"
    clone_pull_repo "${SPIRV_CROSS_DIR}" "https://github.com/KhronosGroup/SPIRV-Cross.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return
    ${CMAKE} -S "${SPIRV_CROSS_DIR}" \
          -B "${SPIRV_CROSS_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELEASE_TYPE" \
	      -DCMAKE_INSTALL_LIBDIR="lib" \
          -DSPIRV_CROSS_ENABLE_TESTS="OFF" \
          -DSPIRV_CROSS_SHARED="ON" \
          -DSPIRV_CROSS_FORCE_PIC="ON" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${SPIRV_CROSS_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${SPIRV_CROSS_DIR}/${BUILD_DIR}"
}

build_gfxreconstruct() {
    echo "~~~Building GFXreconstruct~~~"
    clone_pull_repo "${GFXRECONSTRUCT_DIR}" "https://github.com/LunarG/gfxreconstruct.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return

    patch -d "$GFXRECONSTRUCT_DIR" -p1 < $(dirname "$script_realpath")/06_gfxreconstruct.patch
    patch -d "$GFXRECONSTRUCT_DIR" -p1 < $(dirname "$script_realpath")/07_gfxreconstruct.patch
    patch -d "$GFXRECONSTRUCT_DIR" -p1 < $(dirname "$script_realpath")/08_gfxreconstruct.patch

    ${CMAKE} -S "${GFXRECONSTRUCT_DIR}" \
          -B "${GFXRECONSTRUCT_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELDEBINFO_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DD3D12_SUPPORT="OFF" \
          -DGFXRECON_TOCPP_SUPPORT="OFF" \
          -DGFXRECON_INCLUDE_TEST_APPS="OFF" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          -DLZ4_OPTIONAL="ON" \
          -DCMAKE_CXX_FLAGS="-Wno-unused-command-line-argument" \
          -DCMAKE_C_FLAGS="-Wno-unused-command-line-argument" \
          -Dnlohmann_json_DIR="${GFXRECONSTRUCT_DIR}/external/nlohmann-json/share/cmake/nlohmann_json" \
          -DCMAKE_EXE_LINKER_FLAGS="-Wl,--allow-multiple-definition" \
          -DCMAKE_SHARED_LINKER_FLAGS="-Wl,--allow-multiple-definition" \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${GFXRECONSTRUCT_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${GFXRECONSTRUCT_DIR}/${BUILD_DIR}"
}

build_dxc() {
    echo "~~~Building DXC~~~"
    clone_pull_repo "${DXC_DIR}" "https://github.com/microsoft/DirectXShaderCompiler.git" "06381f2d7b2c8b32add7839dc068f0e761f4d4b4"
    [ ${DO_BUILD} -eq 0 ] && return

    patch -d "$DXC_DIR" -p1 < $(dirname "$script_realpath")/10_DirectXShaderCompiler.patch
    patch -d "$DXC_DIR" -p1 < $(dirname "$script_realpath")/11_DirectXShaderCompiler.patch
    patch -d "$DXC_DIR" -p1 < $(dirname "$script_realpath")/12_DirectXShaderCompiler.patch

    ${CMAKE} -S "${DXC_DIR}" \
          -B "${DXC_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELEASE_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -GNinja \
          -DLLVM_BUILD_TOOLS="OFF" \
          -DHLSL_COPY_GENERATED_SOURCES="ON" \
          -C"${DXC_DIR}"/cmake/caches/PredefinedParams.cmake \
          -DCMAKE_CXX_FLAGS="-Wno-unused-command-line-argument -fexceptions -frtti" \
          -DCMAKE_C_FLAGS="-Wno-unused-command-line-argument" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${DXC_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${DXC_DIR}/${BUILD_DIR}"
    install -vd "${INCLUDEDIR}/dxc/"
    install -v "${DXC_DIR}/include/dxc/dxcapi.h" "${INCLUDEDIR}/dxc/"
    install -v "${DXC_DIR}/include/dxc/WinAdapter.h" "${INCLUDEDIR}/dxc/"
}

build_spirv_reflect() {
    echo "~~~Building SPIRV-Reflect~~~"
    clone_pull_repo "${SPIRV_REFLECT_DIR}" "https://github.com/KhronosGroup/SPIRV-Reflect.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return
    ${CMAKE} -S "${SPIRV_REFLECT_DIR}" \
          -B "${SPIRV_REFLECT_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELEASE_TYPE" \
          -DSPIRV_REFLECT_BUILD_TESTS="OFF" \
          -DCMAKE_CXX_FLAGS="-Wno-unused-command-line-argument" \
          -DCMAKE_C_FLAGS="-Wno-unused-command-line-argument" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${SPIRV_REFLECT_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${SPIRV_REFLECT_DIR}/${BUILD_DIR}"
    install -vd "${INCLUDEDIR}/SPIRV-Reflect/"
    install -v "${SPIRV_REFLECT_DIR}/spirv_reflect.c" "${INCLUDEDIR}/SPIRV-Reflect/"
    install -v "${SPIRV_REFLECT_DIR}/spirv_reflect.h" "${INCLUDEDIR}/SPIRV-Reflect/"
    install -vd "${INCLUDEDIR}/SPIRV-Reflect/include/spirv/unified1/"
    install -v "${SPIRV_REFLECT_DIR}/include/spirv/unified1/spirv.h" "${INCLUDEDIR}/SPIRV-Reflect/include/spirv/unified1/"
}

build_vulkan_profiles() {
    echo "~~~Building Vulkan-Profiles~~~"
    clone_pull_repo "${VULKAN_PROFILES_DIR}" "https://github.com/KhronosGroup/Vulkan-Profiles.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return

    patch -d "$VULKAN_PROFILES_DIR" -p1 < $(dirname "$script_realpath")/13_Vulkan-Profiles.patch

    ${CMAKE} -S "${VULKAN_PROFILES_DIR}" \
          -B "${VULKAN_PROFILES_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELEASE_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DCMAKE_INSTALL_DATADIR="$SHAREDIR" \
          -DVULKAN_HEADERS_INSTALL_DIR="" \
          -DVULKAN_UTILITY_LIBRARIES_INSTALL_DIR="$ARCHDIR" \
          -DVULKAN_LOADER_INSTALL_DIR="$ARCHDIR" \
          -DJSONCPP_INSTALL_DIR="${JSONCPP_DIR}/${BUILD_DIR}/install/" \
          -DVALIJSON_INSTALL_DIR="${VALIJSON_DIR}/${BUILD_DIR}/install/" \
          -DPROFILES_BUILD_TESTS="OFF" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${VULKAN_PROFILES_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${VULKAN_PROFILES_DIR}/${BUILD_DIR}"
}

build_volk() {
    echo "~~~Building volk~~~"
    clone_pull_repo "${VOLK_DIR}" "https://github.com/zeux/volk.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return
    sed -i 's#\$<INSTALL_INTERFACE:include>#\$<INSTALL_INTERFACE:include/volk>#g' "${VOLK_DIR}/CMakeLists.txt"
    ${CMAKE} -S "${VOLK_DIR}" \
          -B "${VOLK_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELEASE_TYPE" \
          -DCMAKE_INSTALL_LIBDIR="lib" \
          -DVOLK_INSTALL="ON" \
          -DVULKAN_HEADERS_INSTALL_DIR="$ARCHDIR" \
          -DCMAKE_INSTALL_INCLUDEDIR="${INCLUDEDIR}/volk" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          -DVOLK_STATIC_DEFINES="VK_USE_PLATFORM_XLIB_KHR;VK_USE_PLATFORM_WAYLAND_KHR" \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${VOLK_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${VOLK_DIR}/${BUILD_DIR}"
}

build_vma() {
    echo "~~~Building VulkanMemoryAllocator~~~"
    clone_pull_repo "${VMA_DIR}" "https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git" "v3.2.1"
    [ ${DO_BUILD} -eq 0 ] && return
    install -vd "${INCLUDEDIR}/vma/"
    install -v "${VMA_DIR}/include/vk_mem_alloc.h" "${INCLUDEDIR}/vma/"
}

build_vulkancapsviewer() {
    echo "~~~Building VulkanCapsViewer~~~"
    clone_pull_repo "${VCV_DIR}" "https://github.com/SaschaWillems/VulkanCapsViewer.git" "4.01"
    [ ${DO_BUILD} -eq 0 ] && return
    ${CMAKE} -S "${VCV_DIR}" \
          -B "${VCV_DIR}/${BUILD_DIR}" \
          -DVULKAN_HEADERS_INSTALL_DIR="$ARCHDIR" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          -DVULKAN_LOADER_INSTALL_DIR="$ARCHDIR" \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${VCV_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${VCV_DIR}/${BUILD_DIR}"
}

build_jsoncpp() {
    echo "~~~Building jsoncpp~~~"
    clone_pull_repo "${JSONCPP_DIR}" "https://github.com/open-source-parsers/jsoncpp.git" "1.9.6"
    [ ${DO_BUILD} -eq 0 ] && return
    ${CMAKE} -S "${JSONCPP_DIR}" \
          -B "${JSONCPP_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="Release" \
          -DCMAKE_INSTALL_PREFIX="${JSONCPP_DIR}/${BUILD_DIR}/install/" \
          -DCMAKE_POSITION_INDEPENDENT_CODE="ON" \
          -DJSONCPP_WITH_TESTS="OFF" \
          -DJSONCPP_WITH_POST_BUILD_UNITTEST="OFF" \
          -DJSONCPP_WITH_WARNING_AS_ERROR="OFF" \
          -DJSONCPP_WITH_PKGCONFIG_SUPPORT="OFF" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          -DBUILD_SHARED_LIBS="OFF" \
          -DBUILD_STATIC_LIBS="ON" \
          -DBUILD_OBJECT_LIBS="OFF" \
          --install-prefix "${JSONCPP_DIR}/${BUILD_DIR}/install/"
    ${CMAKE} --build "${JSONCPP_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${JSONCPP_DIR}/${BUILD_DIR}/"
}

build_valijson() {
    echo "~~~Building valijson~~~"
    clone_pull_repo "${VALIJSON_DIR}" "https://github.com/tristanpenman/valijson.git" "v1.0.2"
    [ ${DO_BUILD} -eq 0 ] && return
    ${CMAKE} -S "${VALIJSON_DIR}" \
          -B "${VALIJSON_DIR}/${BUILD_DIR}" \
          -DCMAKE_BUILD_TYPE="Release" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          --install-prefix "${VALIJSON_DIR}/${BUILD_DIR}/install/"
    ${CMAKE} --build "${VALIJSON_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${VALIJSON_DIR}/${BUILD_DIR}/"
}

build_crash_diagnostic_layer() {
    echo "~~~Building Crash Diagnostic Layer~~~"
    clone_pull_repo "${CDL_DIR}" "https://github.com/LunarG/CrashDiagnosticLayer.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return
    install -vd "${CDL_DIR}/${BUILD_DIR}"
    ${CDL_DIR}/scripts/update_deps.py --dir "${CDL_DIR}/${BUILD_DIR}"

    ${CMAKE} -S "${CDL_DIR}" \
          -B "${CDL_DIR}/${BUILD_DIR}" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
	      -C "${CDL_DIR}/${BUILD_DIR}/helper.cmake" \
          -DCMAKE_BUILD_TYPE="$BUILD_RELEASE_TYPE" \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${CDL_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${CDL_DIR}/${BUILD_DIR}/"
}

build_slang() {
    echo "~~~Building slang~~~"
    clone_pull_repo  "${SLANG_DIR}" "https://github.com/shader-slang/slang.git" "vulkan-sdk-1.4.313"
    [ ${DO_BUILD} -eq 0 ] && return
    ${CMAKE} -S "${SLANG_DIR}" \
          -B "${SLANG_DIR}/${BUILD_DIR}" \
          -DSLANG_SLANG_LLVM_FLAVOR="DISABLE" \
          -DCMAKE_TOOLCHAIN_FILE=${OHOS_TOOLCHAIN_FILE} \
          -DCMAKE_INSTALL_INCLUDEDIR="${INCLUDEDIR}/slang/" \
          -DCMAKE_BUILD_TYPE="Release" \
          --install-prefix "$ARCHDIR"
    ${CMAKE} --build "${SLANG_DIR}/${BUILD_DIR}" -j $NUMJOBS
    ${CMAKE} --install "${SLANG_DIR}/${BUILD_DIR}/"
    mv -v "${INCLUDEDIR}/slang-com-helper.h" "${INCLUDEDIR}/slang/"
    mv -v "${INCLUDEDIR}/slang-com-ptr.h" "${INCLUDEDIR}/slang/"
    mv -v "${INCLUDEDIR}/slang-gfx.h" "${INCLUDEDIR}/slang/"
    mv -v "${INCLUDEDIR}/slang.h" "${INCLUDEDIR}/slang/"
    mv -v "${INCLUDEDIR}/slang-image-format-defs.h" "${INCLUDEDIR}/slang/"
    mv -v "${INCLUDEDIR}/slang-deprecated.h" "${INCLUDEDIR}/slang/"
    mv -v "${ARCHDIR}"/cmake/slang*.cmake "${LIBDIR}/cmake/"
    rmdir -v "${ARCHDIR}/cmake/"
}

clean_builds() {
    [ -d "${SPIRV_HEADERS_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${SPIRV_HEADERS_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${SPIRV_TOOLS_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${SPIRV_TOOLS_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${GLSL_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${GLSL_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${VH_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${VH_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${VL_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${VL_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${VV_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${VV_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${VT_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${VT_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${LGVT_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${LGVT_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${SHADERC_DIR:?}/src/${BUILD_DIR:?}" ] && rm -r "${SHADERC_DIR}/src/${BUILD_DIR}" 2>/dev/null
    [ -d "${SPIRV_CROSS_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${SPIRV_CROSS_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${GFXRECONSTRUCT_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${GFXRECONSTRUCT_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${DXC_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${DXC_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${SPIRV_REFLECT_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${SPIRV_REFLECT_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${EXT_LAYER_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${EXT_LAYER_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${VULKAN_PROFILES_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${VULKAN_PROFILES_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${VOLK_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${VOLK_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${VMA_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${VMA_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${VCV_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${VCV_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${JSONCPP_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${JSONCPP_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${VALIJSON_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${VALIJSON_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${VUL_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${VUL_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${CDL_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${CDL_DIR}/${BUILD_DIR}" 2>/dev/null
    [ -d "${SLANG_DIR:?}/${BUILD_DIR:?}" ] && rm -r "${SLANG_DIR}/${BUILD_DIR}" 2>/dev/null
    echo "All Build Directories Removed"
    exit
}

clean_nonsdk_files() {
    if [ $BUILD_VUL -eq 1 ]; then
        rm -r "${INCLUDEDIR}/vulkan/layer/"
    fi  
    if [ $BUILD_DXC -eq 1 ]; then
        rm -r "${INCLUDEDIR}/clang/" \
           "${INCLUDEDIR}/clang-c/" \
           "${INCLUDEDIR}/llvm/" \
           "${INCLUDEDIR}/llvm-c/"
        rm "${LIBDIR}/libdxil.so" \
           "${LIBDIR}/libLLVMDxilHash.a" \
           "${LIBDIR}/libLLVMDxilValidation.a" \
           "${LIBDIR}/libdxcvalidator.a"
    fi
    if [ $BUILD_EXTENSION_LAYERS -eq 1 ]; then
        rm "${LIBDIR}/libVkLayer_khronos_timeline_semaphore.so" \
           "${ARCHDIR}/share/vulkan/explicit_layer.d/VkLayer_khronos_timeline_semaphore.json"
    fi
}

install_deps() {
    echo "~~~Attempting to install dependencies~~~"
    ID=$(grep '^ID=' /etc/os-release | cut -d= -f2)
    if [ "$ID" = "ubuntu" ]; then
        VERSION=$(grep '^VERSION_ID=' /etc/os-release | cut -d= -f2 | tr -d '"')
        sudo apt-get update
        sudo apt-get install libglm-dev cmake libxcb-dri3-0 libxcb-present0 libpciaccess0 \
             libpng-dev libxcb-keysyms1-dev libxcb-dri3-dev libx11-dev g++ gcc \
             libwayland-dev libxrandr-dev libxcb-randr0-dev libxcb-ewmh-dev \
             git python-is-python3 bison libx11-xcb-dev liblz4-dev libzstd-dev \
             ocaml-core ninja-build pkg-config libxml2-dev wayland-protocols python3-jsonschema \
	     clang-format qtbase5-dev  libxcb-glx0-dev
    elif [ "$ID" = "fedora" ]; then
        sudo dnf update
        sudo dnf install @development-tools which glm-devel cmake libpng-devel wayland-devel \
             libpciaccess-devel libX11-devel libXpresent libxcb xcb-util libxcb-devel libXrandr-devel \
             xcb-util-keysyms-devel xcb-util-wm-devel python python3 git lz4-devel libzstd-devel python3-distutils-extra qt \
             gcc-g++ wayland-protocols-devel ninja-build python3-jsonschema qt5-qtbase-devel python-unversioned-command \
	     python3-setuptools clang-tools-extra qt6-qtbase-devel
    elif [ "$ID" = "arch" ]; then
        sudo pacman -Sy
        sudo pacman -S --needed base-devel glm cmake libpng wayland libpciaccess libx11 libxpresent \
             libxcb xcb-util libxrandr xcb-util-keysyms xcb-util-wm python git lz4 zstd python-distlib qt5-base \
             wayland-protocols ninja python-jsonschema clang expat python-distutils-extra qt6-base
    else
        echo "Skipping installing dependencies - your OS is not tested for this script to install dependencies"
    fi
}

SDKDIR="$( dirname "$( readlink -f "${BASH_SOURCE:-$0}" )" )"
if [ -z "${SDKDIR}" ] || [ ! -n "${SDKDIR}" ] || [ ! -d "${SDKDIR}" ]; then
    echo "The SDK directory is invalid"
    exit 1
fi
cd "${SDKDIR}"

# ARCH="$(uname -m)"
ARCH="aarch64"
ARCHDIR="${SDKDIR}/${ARCH}"
[ -d "${ARCHDIR}" ] || mkdir "${ARCHDIR}"
BINDIR="${ARCHDIR}"/bin
[ -d "${BINDIR}" ] || mkdir "${BINDIR}"
SHAREDIR="${ARCHDIR}"/share
[ -d "${SHAREDIR}" ] || mkdir "${SHAREDIR}"
LIBDIR="${ARCHDIR}"/lib
[ -d "${LIBDIR}" ] || mkdir "${LIBDIR}"
INCLUDEDIR="${ARCHDIR}"/include
[ -d "${INCLUDEDIR}" ] || mkdir -p "${INCLUDEDIR}/vulkan/"
SOURCEDIR="${SDKDIR}"/source
[ -d "${SOURCEDIR}" ] || mkdir "${SOURCEDIR}"

SPIRV_HEADERS_DIR="${SOURCEDIR}"/SPIRV-Headers
SPIRV_TOOLS_DIR="${SOURCEDIR}"/SPIRV-Tools
GLSL_DIR="${SOURCEDIR}"/glslang
VH_DIR="${SOURCEDIR}"/Vulkan-Headers
VL_DIR="${SOURCEDIR}"/Vulkan-Loader
VV_DIR="${SOURCEDIR}"/Vulkan-ValidationLayers
VT_DIR="${SOURCEDIR}"/Vulkan-Tools
LGVT_DIR="${SOURCEDIR}"/VulkanTools
SHADERC_DIR="${SOURCEDIR}"/shaderc
SPIRV_CROSS_DIR="${SOURCEDIR}"/SPIRV-Cross
GFXRECONSTRUCT_DIR="${SOURCEDIR}"/gfxreconstruct
DXC_DIR="${SOURCEDIR}"/DirectXShaderCompiler
SPIRV_REFLECT_DIR="${SOURCEDIR}"/SPIRV-Reflect
EXT_LAYER_DIR="${SOURCEDIR}"/Vulkan-ExtensionLayer
VULKAN_PROFILES_DIR="${SOURCEDIR}"/Vulkan-Profiles
VOLK_DIR="${SOURCEDIR}"/volk
VMA_DIR="${SOURCEDIR}"/VulkanMemoryAllocator
VCV_DIR="${SOURCEDIR}"/VulkanCapsViewer
JSONCPP_DIR="${SOURCEDIR}"/jsoncpp
VALIJSON_DIR="${SOURCEDIR}"/valijson
VUL_DIR="${SOURCEDIR}"/Vulkan-Utility-Libraries
CDL_DIR="${SOURCEDIR}"/CrashDiagnosticLayer
SLANG_DIR="${SOURCEDIR}"/slang

NUMJOBS="1"
INSTALL_DEPS=1
DO_BUILD=1
CLEAN_NONSDK_FILES=1

BUILD_DIR="build"
BUILD_RELDEBINFO_TYPE="RelWithDebInfo"
BUILD_RELEASE_TYPE="Release"
BUILD_DEBUG_TYPE="Debug"

BUILD_HEADERS=0
BUILD_LOADER=0
BUILD_VALIDATION_LAYERS=0
BUILD_EXTENSION_LAYERS=0
BUILD_TOOLS=0
BUILD_LUNARG_TOOLS=0
BUILD_SHADERC=0
BUILD_SPIRV_HEADERS=0
BUILD_SPIRV_TOOLS=0
BUILD_GLSLANG=0
BUILD_SPIRV_CROSS=0
BUILD_GFXRECONSTRUCT=0
BUILD_DXC=0
BUILD_SPIRV_REFLECT=0
BUILD_VULKAN_PROFILES=0
BUILD_VOLK=0
BUILD_VMA=0
BUILD_VCV=0
BUILD_JSONCPP=0
BUILD_VALIJSON=0
BUILD_VUL=0
BUILD_CDL=0
BUILD_SLANG=0

build_all() {
    BUILD_HEADERS=1
    BUILD_LOADER=1
    BUILD_VALIDATION_LAYERS=1
    BUILD_EXTENSION_LAYERS=1
    BUILD_TOOLS=1
    BUILD_JSONCPP=1
    BUILD_LUNARG_TOOLS=1
    BUILD_SHADERC=1
    BUILD_SPIRV_HEADERS=1
    BUILD_SPIRV_TOOLS=1
    BUILD_GLSLANG=1
    BUILD_SPIRV_CROSS=1
    BUILD_GFXRECONSTRUCT=1
    BUILD_DXC=1
    BUILD_SPIRV_REFLECT=1
    BUILD_VULKAN_PROFILES=1
    BUILD_VOLK=1
    BUILD_VMA=1
    BUILD_VCV=0 #永久禁用VulkanCapsViewer的编译
    BUILD_VALIJSON=1
    BUILD_VUL=1
    BUILD_CDL=0 #永久禁用Crash Diagnostic Layer的编译
    BUILD_SLANG=0 #永久禁用slang的编译
}

BUILD_EVERYTHING=1
while test $# -gt 0; do
    case "$1" in
        help|--help|-h)
            usage
            ;;
        all)
            build_all
            ;;
        --clean|-c|clean)
            clean_builds
            ;;
        --numjobs|-j)
            shift 1
            NUMJOBS="${1}"
            ;;
        --skip-building|--disable-building|--no-building)
            DO_BUILD=0
            ;;
        --maxjobs)
            if [ -z ${MAKEFLAGS+xyz} ]; then
                if [ -x "$(command -v nproc)" ]; then
                    NUMJOBS="$(expr $(nproc) - 1)"
                fi
            fi
            ;;
        --skip-installing-deps|--disable-installing-deps|--skip-deps|--no-deps)
            INSTALL_DEPS=0
            ;;
        --debug|-d|debug)
            BUILD_RELDEBINFO_TYPE="Debug"
            BUILD_RELEASE_TYPE="Debug"
            BUILD_DEBUG_TYPE="Debug"
            ;;
        [Vv]ulkan-[Hh]eaders|headers)
            BUILD_EVERYTHING=0
            BUILD_HEADERS=1
            ;;
        [Vv]ulkan-[Ll]oader|loader)
            BUILD_EVERYTHING=0
            BUILD_HEADERS=1
            BUILD_LOADER=1
            ;;
        [Vv]ulkan-[Vv]alidation[Ll]ayers|layers)
            BUILD_EVERYTHING=0
            BUILD_SPIRV_HEADERS=1
            BUILD_SPIRV_TOOLS=1
            BUILD_GLSLANG=1
            BUILD_VUL=1
            BUILD_HEADERS=1
            BUILD_SPIRV_HEADERS=1
            BUILD_SPIRV_TOOLS=1
            BUILD_VALIDATION_LAYERS=1
            ;;
        [Vv]ulkan-[Ee]xtension[Ll]ayer)
            BUILD_EVERYTHING=0
            BUILD_HEADERS=1
            BUILD_EXTENSION_LAYERS=1
            ;;
        [Vv]ulkan-[Tt]ools|[Kk]hronos-[Tt]ools|tools)
            BUILD_EVERYTHING=0
            BUILD_HEADERS=1
            BUILD_LOADER=1
            BUILD_VOLK=1
            BUILD_TOOLS=1
            ;;
        [Vv]ulkan[Tt]ools|lunarg-tools)
            BUILD_EVERYTHING=0
            BUILD_JSONCPP=1
            BUILD_VALIJSON=1
            BUILD_VUL=1
            BUILD_HEADERS=1
            BUILD_LOADER=1
            BUILD_LUNARG_TOOLS=1
            ;;
        shaderc)
            BUILD_EVERYTHING=0
            BUILD_SHADERC=1
            ;;
        [Ss]pirv-[Hh]eaders)
            BUILD_EVERYTHING=0
            BUILD_SPIRV_HEADERS=1
            ;;
        SPIRV-Tools|spirv-tools|spirvtools|[Ss]pirv-[Tt]ools)
            BUILD_EVERYTHING=0
            BUILD_SPIRV_HEADERS=1
            BUILD_SPIRV_TOOLS=1
            ;;
        glslang)
            BUILD_EVERYTHING=0
            BUILD_SPIRV_HEADERS=1
            BUILD_SPIRV_TOOLS=1
            BUILD_GLSLANG=1
            ;;
        SPIRV-Cross|spirv-cross|spirvcross)
            BUILD_EVERYTHING=0
            BUILD_SPIRV_CROSS=1
            ;;
        gfxreconstruct|gfxrecon)
            BUILD_EVERYTHING=0
            BUILD_GFXRECONSTRUCT=1
            ;;
        DirectXShaderCompiler|DXC|dxc)
            BUILD_EVERYTHING=0
            BUILD_DXC=1
            ;;
        SPIRV-Reflect|spirv-reflect|spirvreflect)
            BUILD_EVERYTHING=0
            BUILD_SPIRV_REFLECT=1
            ;;
        Vulkan-Profiles|vulkan-profiles|vulkanprofiles)
            BUILD_EVERYTHING=0
            BUILD_JSONCPP=1
            BUILD_VALIJSON=1
            BUILD_SPIRV_HEADERS=1
            BUILD_SPIRV_TOOLS=1
            BUILD_VUL=1
            BUILD_HEADERS=1
            BUILD_LOADER=1
            BUILD_VALIDATION_LAYERS=1
            BUILD_VULKAN_PROFILES=1
            ;;
        Volk|volk)
            BUILD_EVERYTHING=0
            BUILD_VOLK=1
            ;;
        VMA|vma|VulkanMemoryAllocator)
            BUILD_EVERYTHING=0
            BUILD_VMA=1
            ;;
        VCV|vcv|Hardwarecaps|VulkanCapsViewer)
            BUILD_EVERYTHING=0
            BUILD_HEADERS=1
            BUILD_LOADER=1
            BUILD_VCV=1
            ;;
        Vulkan-Utilities-Library|vulkan-utilities-library|vul|VUL)
            BUILD_EVERYTHING=0
            BUILD_HEADERS=1
            BUILD_VUL=1
            ;;
        CrashDiagnosticLayer|crashdiagnosticlayer|CDL|cdl)
            BUILD_EVERYTHING=0
            BUILD_CDL=1
            ;;
	Slang|slang)
	    BUILD_EVERYTHING=0
	    BUILD_SLANG=1
	    ;;
        *)
            echo "error: unknown option" && usage
            ;;
    esac
    shift
done

[ $INSTALL_DEPS -eq 1 ] && install_deps
[ $BUILD_EVERYTHING -eq 1 ] && build_all
[ $BUILD_SPIRV_HEADERS -eq 1 ] && build_spirv_headers
[ $BUILD_SPIRV_TOOLS -eq 1 ] && build_spirv_tools
[ $BUILD_GLSLANG -eq 1 ] && build_glslang
[ $BUILD_HEADERS -eq 1 ] && build_headers
[ $BUILD_VUL -eq 1 ] && build_vulkan_utility_libraries
[ $BUILD_LOADER -eq 1 ] && build_loader
[ $BUILD_VALIDATION_LAYERS -eq 1 ] && build_validation_layers
[ $BUILD_EXTENSION_LAYERS -eq 1 ] && build_extension_layer
[ $BUILD_VOLK -eq 1 ] && build_volk
[ $BUILD_TOOLS -eq 1 ] && build_tools
[ $BUILD_JSONCPP -eq 1 ] && build_jsoncpp
[ $BUILD_VALIJSON -eq 1 ] && build_valijson
[ $BUILD_LUNARG_TOOLS -eq 1 ] && build_lunarg_tools
[ $BUILD_SHADERC -eq 1 ] && build_shaderc
[ $BUILD_SPIRV_CROSS -eq 1 ] && build_spirv_cross
[ $BUILD_GFXRECONSTRUCT -eq 1 ] && build_gfxreconstruct
[ $BUILD_DXC -eq 1 ] && build_dxc
[ $BUILD_SPIRV_REFLECT -eq 1 ] && build_spirv_reflect
[ $BUILD_VULKAN_PROFILES -eq 1 ] && build_vulkan_profiles
[ $BUILD_VMA -eq 1 ] && build_vma
[ $BUILD_VCV -eq 1 ] && build_vulkancapsviewer
[ $BUILD_CDL -eq 1 ] && build_crash_diagnostic_layer
[ $BUILD_SLANG -eq 1 ] && build_slang
[ $CLEAN_NONSDK_FILES -eq 1 ] && clean_nonsdk_files
