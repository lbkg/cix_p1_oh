# 补丁代码

```
repo init -u https://gitcode.com/openharmony/manifest -b refs/tags/OpenHarmony-v5.0.3-Release --no-repo-verify
repo sync -c
repo forall -c 'git lfs pull'

# 搭建环境，/root/OpenHarmony/cixin/temp是oh源码目录
bash ./cix_env.sh /root/OpenHarmony/cixin/temp

# 进入源码目录打补丁
bash ./cix_patch/patch.sh

# 安装依赖
./build/build_scripts/env_setup.sh
source ~/.bashrc

# 获取openharmony linux-6.6.89 代码
rm -rf kernel/linux/linux-6.6
git clone -b OpenHarmony-v6.0-Release --depth=1 https://gitcode.com/openharmony/kernel_linux_6.6.git kernel/linux/linux-6.6

rm -rf kernel/linux/common_modules
git clone -b OpenHarmony-v6.0-Release --depth=1 https://gitcode.com/openharmony/kernel_linux_common_modules.git kernel/linux/common_modules

rm -rf out && ./build.sh --product-name sky1_evb --ccache
```


## 镜像打包
```
安装镜像打包工具
sudo apt-get install android-sdk-libsparse-utils
sudo apt-get install android-sdk-platform-tools
执行镜像打包脚本

# 编译完成后执行
cd vendor/cix/scripts
bash build-storage.sh

生成的镜像在out/images下
```

# 检查 atomic 支持
modetest -M amdgpu -s 82:1920x1080-60 -F stripes=1920x1080
modetest -M amdgpu -a -p