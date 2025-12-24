

# 1. modeset_single_buffer测试样例测试步骤

```
查看drm设备正在被什么占用，关闭相关服务
# cat /sys/kernel/debug/dri/0/clients
             command  tgid dev master a   uid      magic
      allocator_host   577   0   n    y  3041          0
       composer_host   578   0   y    y  3036          0
       composer_host   578   0   n    n  3036          0
      render_service   624 128   n    n  1003          0
       bootanimation   623 128   n    n  1003          0
     m.ohos.systemui  1579 128   n    n 10009          0
      render_service   624   0   n    n  1003          0
     m.ohos.launcher  1755 128   n    n 20010017          0

关闭render service和composer_host
# service_control stop render_service
# service_control stop composer_host

白色铺满屏幕，按回车释放drm设备权限
# ./modeset_single_buffer
drmModeGetResources fd:4
crtcs:0, crtc_id:57
crtcs:1, crtc_id:60
crtcs:2, crtc_id:63
crtcs:3, crtc_id:66
crtcs:4, crtc_id:69
connectors:0, conn_id:71
connectors:1, conn_id:77
connectors:2, conn_id:82
尝试连接器 0: ID=71
连接器 71 状态: 未连接, 模式数: 0
尝试连接器 1: ID=77
连接器 77 状态: 未连接, 模式数: 0
尝试连接器 2: ID=82
使用已连接的连接器: ID=82
模式[0]: 1920x1080
模式[1]: 1920x1080
模式[2]: 1920x1080
模式[3]: 1600x1200
模式[4]: 1680x1050
模式[5]: 1280x1024
模式[6]: 1280x1024
模式[7]: 1440x900
模式[8]: 1280x800
模式[9]: 1152x864
模式[10]: 1280x720
模式[11]: 1280x720
模式[12]: 1280x720
模式[13]: 1024x768
模式[14]: 1024x768
模式[15]: 800x600
模式[16]: 800x600
模式[17]: 720x480
模式[18]: 720x480
模式[19]: 640x480
模式[20]: 640x480
模式[21]: 640x480
模式[22]: 720x400
选择模式: 1920x1080
使用未使用的CRTC: 57
最终使用CRTC: 57
modeset_create_fb
width:1920, height:1080
pitch:7680, size:8294400, handle:1
尝试获取DRM主设备权限...
成功获取DRM主设备权限
调用drmModeSetCrtc...
显示模式设置成功！按回车键退出...


```

测试好drm设备后，然后使用`hello_composer`测试模块测试HDI接口等功能是否正常。
- https://gitee.com/openharmony-sig/device_soc_spreadtrum/blob/OpenHarmony-sig-5.0/doc/Display.md

## 参考资料

https://gitee.com/openharmony-sig/device_soc_spreadtrum/blob/OpenHarmony-sig-5.0/doc/Display.md


## 题外话

其实查看`/sys/kernel/debug/dri/0/clients`可以大致推断出目前窗口打开的hap应用
```
# cat /sys/kernel/debug/dri/0/clients
             command  tgid dev master a   uid      magic
      allocator_host   577   0   n    y  3041          0
       composer_host   578   0   y    y  3036          0
       composer_host   578   0   n    n  3036          0
      render_service   624 128   n    n  1003          0
     m.ohos.systemui  1579 128   n    n 10009          0
      render_service   624   0   n    n  1003          0
     m.ohos.launcher  1755 128   n    n 20010017          0
     multimodalinput   342   0   n    n  6696          0
          foundation   595   0   n    n  5523          0
     utedmusicplayer  2392 128   n    n 20010016          0
```

# 2. modeset_atomic_crtc和modeset_atomic_plane 

测试 Linux DRM（Direct Rendering Manager）子系统的原子模式设置（Atomic Mode Setting）功能。


- 测试步骤：和modeset_single_buffer测试步骤相同，确保不要有进程占用/dev/dri/card0






# 3.modeset_crt_info

查看当前drm显示器的信息，

和modeset_single_bufferc测试步骤相同，确保不要有进程占用/dev/dri/card0

## DRM基础概念：

Connector（连接器）：物理显示接口（如HDMI、DP、VGA）

Encoder（编码器）：将数字信号转换为显示器可理解的格式

CRTC（CRT控制器）：控制显示时序和扫描输出

### 程序流程：

打开DRM设备文件

检查设备功能支持

获取并遍历所有连接器

显示每个连接器的详细信息（类型、状态、分辨率等）