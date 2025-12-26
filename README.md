## 此芯P1 5.0.0 oh社区公版6.6.101内核适配amdgpu显卡

```

# 下载5.0.0 非tag版本
repo init -u https://gitee.com/openharmony/manifest -b OpenHarmony-5.0.0-Release --no-repo-verify
repo sync -c
repo forall -c 'git lfs pull'


# 安装依赖
./build/build_scripts/env_setup.sh
source ~/.bashrc

# 获取openharmony linux-6.6.101 代码
rm -rf kernel/linux/linux-6.6
git clone -b OpenHarmony-v6.0-Release --depth=1 https://gitcode.com/openharmony/kernel_linux_6.6.git kernel/linux/linux-6.6

rm -rf kernel/linux/common_modules
git clone -b OpenHarmony-v6.0-Release --depth=1 https://gitcode.com/openharmony/kernel_linux_common_modules.git kernel/linux/common_modules

# 搭建环境，/root/OpenHarmony/cixin/temp是oh源码目录
bash ./cix_env.sh /root/OpenHarmony/cixin/temp

# 进入源码目录打补丁
bash ./cix_patch/patch.sh

rm -rf out && ./build.sh --product-name sky1_evb --ccache
```

## 镜像制作

```
# 编译完成后执行
cd vendor/cix/scripts
bash build-storage.sh

生成的镜像在out/images下
```

## 回退环境
```
# 回退补丁
bash ./cix_patch/unpatch.sh
# 回退环境
bash ./cix_env.sh /root/OpenHarmony/cixin/temp -undo

```
