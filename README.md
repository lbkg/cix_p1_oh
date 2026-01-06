# 补丁代码

```
repo init -u https://gitcode.com/openharmony/manifest -b refs/tags/OpenHarmony-v6.0-Release --no-repo-verify
repo sync -c
repo forall -c 'git lfs pull'

# 搭建环境，/root/OpenHarmony/cixin/temp是oh源码目录
bash ./cix_env.sh /root/OpenHarmony/cixin/temp

# 进入源码目录打补丁
bash ./cix_patch/patch.sh

# 安装依赖
./build/build_scripts/env_setup.sh
source ~/.bashrc

# 下载OpenHarmony 6.0r vulkansdk
git clone -b 6.0_tag https://gitee.com/cix_oh/oh_vulkansdk.git device/soc/cix/sky1/resources/vulkansdk/oh_vulkansdk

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

## vulkansdk使用

```
sh /system/bin/vulkan_file.sh 
vulkaninfo
```
