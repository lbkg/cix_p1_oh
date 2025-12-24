/*
 * Author: Leon.He
 * e-mail: 343005384@qq.com
 */

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

struct buffer_object {
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t handle;
    uint32_t size;
    uint8_t *vaddr;
    uint32_t fb_id;
};

struct buffer_object buf;

static int modeset_create_fb(int fd, struct buffer_object *bo)
{
    printf("modeset_create_fb\n");
    struct drm_mode_create_dumb create = {};
    struct drm_mode_map_dumb map = {};

    create.width = bo->width;
    create.height = bo->height;
    create.bpp = 32;
    printf("width:%d, height:%d\n", bo->width, bo->height);
    
    if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create)) {
        perror("创建DUMB缓冲区失败");
        return -1;
    }

    bo->pitch = create.pitch;
    bo->size = create.size;
    bo->handle = create.handle;
    printf("pitch:%d, size:%d, handle:%d\n", bo->pitch, bo->size, bo->handle);
    
    if (drmModeAddFB(fd, bo->width, bo->height, 24, 32, bo->pitch,
               bo->handle, &bo->fb_id)) {
        perror("添加帧缓冲区失败");
        return -1;
    }

    map.handle = create.handle;
    if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map)) {
        perror("映射DUMB缓冲区失败");
        return -1;
    }

    bo->vaddr = mmap(0, create.size, PROT_READ | PROT_WRITE,
            MAP_SHARED, fd, map.offset);
    if (bo->vaddr == MAP_FAILED) {
        perror("内存映射失败");
        return -1;
    }

    memset(bo->vaddr, 0xff, bo->size);

    return 0;
}

static void modeset_destroy_fb(int fd, struct buffer_object *bo)
{
    struct drm_mode_destroy_dumb destroy = {};

    drmModeRmFB(fd, bo->fb_id);

    munmap(bo->vaddr, bo->size);

    destroy.handle = bo->handle;
    drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
}

// 查找与连接器兼容的CRTC
static uint32_t find_crtc_for_connector(int fd, drmModeRes *res, drmModeConnector *conn)
{
    // 1. 尝试使用连接器当前的编码器关联的CRTC
    if (conn->encoder_id) {
        drmModeEncoder *enc = drmModeGetEncoder(fd, conn->encoder_id);
        if (enc) {
            if (enc->crtc_id) {
                uint32_t crtc_id = enc->crtc_id;
                drmModeFreeEncoder(enc);
                printf("使用连接器当前的CRTC: %d\n", crtc_id);
                return crtc_id;
            }
            drmModeFreeEncoder(enc);
        }
    }

    // 2. 查找第一个未使用的CRTC
    for (int i = 0; i < res->count_crtcs; i++) {
        uint32_t crtc_id = res->crtcs[i];
        drmModeCrtc *crtc = drmModeGetCrtc(fd, crtc_id);
        if (!crtc) continue;
        
        // 如果CRTC当前未使用（没有有效模式），则可用
        if (!crtc->mode_valid) {
            drmModeFreeCrtc(crtc);
            printf("使用未使用的CRTC: %d\n", crtc_id);
            return crtc_id;
        }
        drmModeFreeCrtc(crtc);
    }

    // 3. 回退到第一个CRTC
    printf("回退到第一个CRTC: %d\n", res->crtcs[0]);
    return res->crtcs[0];
}

int main(int argc, char **argv)
{
    int fd;
    drmModeConnector *conn = NULL;
    drmModeRes *res;
    uint32_t conn_id;
    uint32_t crtc_id;

    fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        perror("打开DRM设备失败");
        return 1;
    }

    printf("drmModeGetResources fd:%d\n", fd);
    res = drmModeGetResources(fd);
    if (!res) {
        perror("获取DRM资源失败");
        close(fd);
        return 1;
    }

    // 打印CRTC和连接器信息
    for(int i = 0; i < res->count_crtcs; i++) {
        printf("crtcs:%d, crtc_id:%d\n", i, res->crtcs[i]);
    }

    for(int i = 0; i < res->count_connectors; i++) {
        printf("connectors:%d, conn_id:%d\n", i, res->connectors[i]);
    }

    // 查找已连接的连接器
    int connector_index = 0;
    for (; connector_index < res->count_connectors; connector_index++) {
        conn_id = res->connectors[connector_index];
        printf("尝试连接器 %d: ID=%d\n", connector_index, conn_id);
        
        conn = drmModeGetConnector(fd, conn_id);
        if (!conn) {
            printf("获取连接器 %d 失败\n", conn_id);
            continue;
        }
        
        // 检查连接器状态和模式
        if (conn->connection == DRM_MODE_CONNECTED && conn->count_modes > 0) {
            printf("使用已连接的连接器: ID=%d\n", conn_id);
            break;
        }
        
        printf("连接器 %d 状态: %s, 模式数: %d\n", 
            conn_id,
            (conn->connection == DRM_MODE_CONNECTED) ? "已连接" : "未连接",
            conn->count_modes);
            
        drmModeFreeConnector(conn);
        conn = NULL;
    }

    // 检查是否找到有效连接器
    if (!conn) {
        fprintf(stderr, "错误：没有找到已连接的可用连接器\n");
        drmModeFreeResources(res);
        close(fd);
        return 1;
    }

    // 打印可用模式
    for(int i = 0; i < conn->count_modes; i++) {
        printf("模式[%d]: %dx%d\n", 
            i, 
            conn->modes[i].hdisplay,
            conn->modes[i].vdisplay);
    }

    // 使用第一个可用模式
    buf.width = conn->modes[0].hdisplay;
    buf.height = conn->modes[0].vdisplay;
    printf("选择模式: %dx%d\n", buf.width, buf.height);

    // 查找兼容的CRTC
    crtc_id = find_crtc_for_connector(fd, res, conn);
    printf("最终使用CRTC: %d\n", crtc_id);

    if (modeset_create_fb(fd, &buf)) {
        fprintf(stderr, "创建帧缓冲区失败\n");
        drmModeFreeConnector(conn);
        drmModeFreeResources(res);
        close(fd);
        return 1;
    }

    // 关键步骤：获取DRM主设备权限
    printf("尝试获取DRM主设备权限...\n");
    if (drmSetMaster(fd)) {
        fprintf(stderr, "获取DRM主设备权限失败: %s\n", strerror(errno));
        fprintf(stderr, "提示：可能需要关闭图形界面或使用root权限\n");
    } else {
        printf("成功获取DRM主设备权限\n");
    }

    printf("调用drmModeSetCrtc...\n");
    int ret = drmModeSetCrtc(fd, crtc_id, buf.fb_id,
            0, 0, &conn_id, 1, &conn->modes[0]);
    if (ret) {
        fprintf(stderr, "设置CRTC失败: %s (错误代码: %d)\n", strerror(-ret), ret);
        
        // 提供更多调试信息
        if (ret == -EACCES || ret == -EPERM) {
            fprintf(stderr, "权限错误：请尝试以下解决方案：\n");
            fprintf(stderr, "1. 使用root权限运行程序：sudo %s\n", argv[0]);
            fprintf(stderr, "2. 关闭图形界面（如Xorg或Wayland）\n");
            fprintf(stderr, "3. 确保没有其他应用程序占用DRM设备\n");
        }
        
        // 检查CRTC状态
        drmModeCrtc *crtc = drmModeGetCrtc(fd, crtc_id);
        if (crtc) {
            printf("当前CRTC状态: buffer_id=%u, mode_valid=%u\n", 
                   crtc->buffer_id, crtc->mode_valid);
            drmModeFreeCrtc(crtc);
        }
    } else {
        printf("显示模式设置成功！按回车键退出...\n");
        getchar();
    }

    // 释放主设备权限
    if (drmDropMaster(fd)) {
        perror("释放DRM主设备权限失败");
    }

    modeset_destroy_fb(fd, &buf);
    drmModeFreeConnector(conn);
    drmModeFreeResources(res);
    close(fd);

    return 0;
}