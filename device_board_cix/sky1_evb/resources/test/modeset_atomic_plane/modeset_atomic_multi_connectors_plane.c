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
#include <inttypes.h>

#ifndef DRM_FORMAT_XRGB8888
#define DRM_FORMAT_XRGB8888 0x34325258
#endif

#define MAX_DISPLAYS 8

struct buffer_object {
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t handle;
    uint32_t size;
    uint8_t *vaddr;
    uint32_t fb_id;
};

struct display_info {
    uint32_t conn_id;
    uint32_t crtc_id;
    uint32_t plane_id;
    uint32_t blob_id;
    struct buffer_object buf;
    bool active;
    drmModeConnector *connector;
};

static int modeset_create_fb(int fd, struct buffer_object *bo)
{
    struct drm_mode_create_dumb create = {};
    struct drm_mode_map_dumb map = {};
    int ret;

    create.width = bo->width;
    create.height = bo->height;
    create.bpp = 32;
    ret = drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create);
    if (ret != 0) {
        perror("DRM_IOCTL_MODE_CREATE_DUMB");
        return ret;
    }

    bo->pitch = create.pitch;
    bo->size = create.size;
    bo->handle = create.handle;
    ret = drmModeAddFB(fd, bo->width, bo->height, 24, 32, bo->pitch,
               bo->handle, &bo->fb_id);
    if (ret != 0) {
        perror("drmModeAddFB");
        return ret;
    }

    map.handle = create.handle;
    ret = drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map);
    if (ret != 0) {
        perror("DRM_IOCTL_MODE_MAP_DUMB");
        return ret;
    }

    bo->vaddr = mmap(0, create.size, PROT_READ | PROT_WRITE,
            MAP_SHARED, fd, map.offset);
    if (bo->vaddr == MAP_FAILED) {
        perror("mmap");
        return -1;
    }

    memset(bo->vaddr, 0xff, bo->size);

    return 0;
}

static void modeset_destroy_fb(int fd, struct buffer_object *bo)
{
    struct drm_mode_destroy_dumb destroy = {};
    int ret;

    if (bo->fb_id) {
        drmModeRmFB(fd, bo->fb_id);
        bo->fb_id = 0;
    }

    if (bo->vaddr) {
        munmap(bo->vaddr, bo->size);
        bo->vaddr = NULL;
    }

    if (bo->handle) {
        destroy.handle = bo->handle;
        drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
        bo->handle = 0;
    }
}

static uint32_t get_property_id(int fd, drmModeObjectProperties *props,
                const char *name)
{
    drmModePropertyPtr property;
    uint32_t i, id = 0;

    for (i = 0; i < props->count_props; i++) {
        property = drmModeGetProperty(fd, props->props[i]);
        if (property && !strcmp(property->name, name))
            id = property->prop_id;
        if (property)
            drmModeFreeProperty(property);

        if (id)
            break;
    }

    return id;
}

// 查找所有已连接且有可用模式的连接器
static int find_connected_connectors(int fd, drmModeRes *res, struct display_info *displays)
{
    int count = 0;
    for (int i = 0; i < res->count_connectors && count < MAX_DISPLAYS; i++) {
        drmModeConnector *conn = drmModeGetConnector(fd, res->connectors[i]);
        if (!conn) continue;
        
        printf("Checking connector %d: status=%d, modes=%d\n", 
               conn->connector_id, conn->connection, conn->count_modes);
        
        if (conn->connection == DRM_MODE_CONNECTED && conn->count_modes > 0) {
            printf("Found connected connector %d (type: %d)\n", 
                   conn->connector_id, conn->connector_type);
            
            displays[count].conn_id = conn->connector_id;
            displays[count].connector = conn;
            displays[count].active = true;
            count++;
        } else {
            drmModeFreeConnector(conn);
        }
    }
    return count;
}

// 查找与连接器兼容的CRTC
static uint32_t find_compatible_crtc(int fd, drmModeRes *res, drmModeConnector *conn, bool *crtc_used)
{
    // 1. 如果连接器已经有分配编码器，使用其CRTC
    if (conn->encoder_id) {
        drmModeEncoder *enc = drmModeGetEncoder(fd, conn->encoder_id);
        if (enc && enc->crtc_id) {
            printf("Using existing encoder CRTC: %d for connector %d\n", enc->crtc_id, conn->connector_id);
            uint32_t crtc_id = enc->crtc_id;
            drmModeFreeEncoder(enc);
            
            // 标记CRTC为已使用
            for (int i = 0; i < res->count_crtcs; i++) {
                if (res->crtcs[i] == crtc_id) {
                    crtc_used[i] = true;
                    break;
                }
            }
            
            return crtc_id;
        }
        if (enc) drmModeFreeEncoder(enc);
    }
    
    // 2. 尝试查找支持连接器的编码器
    for (int i = 0; i < conn->count_encoders; i++) {
        drmModeEncoder *enc = drmModeGetEncoder(fd, conn->encoders[i]);
        if (!enc) continue;
        
        // 如果编码器有分配的CRTC，使用它
        if (enc->crtc_id) {
            printf("Using encoder CRTC: %d for connector %d\n", enc->crtc_id, conn->connector_id);
            uint32_t crtc_id = enc->crtc_id;
            drmModeFreeEncoder(enc);
            
            // 标记CRTC为已使用
            for (int j = 0; j < res->count_crtcs; j++) {
                if (res->crtcs[j] == crtc_id) {
                    crtc_used[j] = true;
                    break;
                }
            }
            
            return crtc_id;
        }
        
        drmModeFreeEncoder(enc);
    }
    
    // 3. 查找第一个未使用的CRTC
    for (int i = 0; i < res->count_crtcs; i++) {
        if (!crtc_used[i]) {
            printf("Using available CRTC: %d for connector %d\n", res->crtcs[i], conn->connector_id);
            crtc_used[i] = true;
            return res->crtcs[i];
        }
    }
    
    printf("No available CRTC found for connector %d\n", conn->connector_id);
    return 0;
}

// 检查平面是否支持CRTC
static int plane_supports_crtc(int fd, drmModeRes *res, uint32_t plane_id, uint32_t crtc_id)
{
    drmModePlane *plane = drmModeGetPlane(fd, plane_id);
    if (!plane) {
        return 0;
    }
    
    // 获取CRTC在资源列表中的索引
    int crtc_index = -1;
    for (int i = 0; i < res->count_crtcs; i++) {
        if (res->crtcs[i] == crtc_id) {
            crtc_index = i;
            break;
        }
    }
    
    if (crtc_index == -1) {
        drmModeFreePlane(plane);
        return 0;
    }
    
    // 检查位掩码中对应的位是否设置
    int supported = (plane->possible_crtcs & (1 << crtc_index)) ? 1 : 0;
    
    drmModeFreePlane(plane);
    return supported;
}

// 为显示设置准备属性
static int prepare_display_properties(int fd, struct display_info *display)
{
    drmModeObjectProperties *props = NULL;
    
    // 创建模式blob
    int ret = drmModeCreatePropertyBlob(fd, &display->connector->modes[0], 
                                        sizeof(display->connector->modes[0]), 
                                        &display->blob_id);
    if (ret != 0) {
        printf("drmModeCreatePropertyBlob error %d for connector %d\n", ret, display->conn_id);
        return -1;
    }
    
    printf("Created mode blob: %u for connector %u\n", display->blob_id, display->conn_id);
    return 0;
}

// 为显示添加原子属性
static int add_display_atomic_properties(int fd, drmModeAtomicReq *req, struct display_info *display)
{
    int ret = 0;
    drmModeObjectProperties *props = NULL;
    uint32_t prop_id;
    
    // 获取连接器属性
    props = drmModeObjectGetProperties(fd, display->conn_id, DRM_MODE_OBJECT_CONNECTOR);
    if (!props) {
        perror("drmModeObjectGetProperties(connector)");
        return -1;
    }
    prop_id = get_property_id(fd, props, "CRTC_ID");
    if (!prop_id) {
        fprintf(stderr, "Failed to find CRTC_ID property for connector %d\n", display->conn_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->conn_id, prop_id, display->crtc_id);
    drmModeFreeObjectProperties(props);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty CRTC_ID error %d for connector %d\n", ret, display->conn_id);
        return ret;
    }

    // 获取CRTC属性
    props = drmModeObjectGetProperties(fd, display->crtc_id, DRM_MODE_OBJECT_CRTC);
    if (!props) {
        perror("drmModeObjectGetProperties(crtc)");
        return -1;
    }
    prop_id = get_property_id(fd, props, "ACTIVE");
    if (!prop_id) {
        fprintf(stderr, "Failed to find ACTIVE property for CRTC %d\n", display->crtc_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->crtc_id, prop_id, 1);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty ACTIVE error %d for CRTC %d\n", ret, display->crtc_id);
        drmModeFreeObjectProperties(props);
        return ret;
    }
    
    prop_id = get_property_id(fd, props, "MODE_ID");
    if (!prop_id) {
        fprintf(stderr, "Failed to find MODE_ID property for CRTC %d\n", display->crtc_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->crtc_id, prop_id, display->blob_id);
    drmModeFreeObjectProperties(props);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty MODE_ID error %d for CRTC %d\n", ret, display->crtc_id);
        return ret;
    }

    // 获取平面属性
    props = drmModeObjectGetProperties(fd, display->plane_id, DRM_MODE_OBJECT_PLANE);
    if (!props) {
        perror("drmModeObjectGetProperties(plane)");
        return -1;
    }
    
    prop_id = get_property_id(fd, props, "CRTC_ID");
    if (!prop_id) {
        fprintf(stderr, "Failed to find plane CRTC_ID property for plane %d\n", display->plane_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->plane_id, prop_id, display->crtc_id);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty plane CRTC_ID error %d for plane %d\n", ret, display->plane_id);
        drmModeFreeObjectProperties(props);
        return ret;
    }
    
    prop_id = get_property_id(fd, props, "FB_ID");
    if (!prop_id) {
        fprintf(stderr, "Failed to find FB_ID property for plane %d\n", display->plane_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->plane_id, prop_id, display->buf.fb_id);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty FB_ID error %d for plane %d\n", ret, display->plane_id);
        drmModeFreeObjectProperties(props);
        return ret;
    }
    
    prop_id = get_property_id(fd, props, "CRTC_X");
    if (!prop_id) {
        fprintf(stderr, "Failed to find CRTC_X property for plane %d\n", display->plane_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->plane_id, prop_id, 50);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty CRTC_X error %d for plane %d\n", ret, display->plane_id);
        drmModeFreeObjectProperties(props);
        return ret;
    }
    
    prop_id = get_property_id(fd, props, "CRTC_Y");
    if (!prop_id) {
        fprintf(stderr, "Failed to find CRTC_Y property for plane %d\n", display->plane_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->plane_id, prop_id, 50);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty CRTC_Y error %d for plane %d\n", ret, display->plane_id);
        drmModeFreeObjectProperties(props);
        return ret;
    }
    
    prop_id = get_property_id(fd, props, "CRTC_W");
    if (!prop_id) {
        fprintf(stderr, "Failed to find CRTC_W property for plane %d\n", display->plane_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->plane_id, prop_id, 320);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty CRTC_W error %d for plane %d\n", ret, display->plane_id);
        drmModeFreeObjectProperties(props);
        return ret;
    }
    
    prop_id = get_property_id(fd, props, "CRTC_H");
    if (!prop_id) {
        fprintf(stderr, "Failed to find CRTC_H property for plane %d\n", display->plane_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->plane_id, prop_id, 320);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty CRTC_H error %d for plane %d\n", ret, display->plane_id);
        drmModeFreeObjectProperties(props);
        return ret;
    }
    
    prop_id = get_property_id(fd, props, "SRC_X");
    if (!prop_id) {
        fprintf(stderr, "Failed to find SRC_X property for plane %d\n", display->plane_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->plane_id, prop_id, 0);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty SRC_X error %d for plane %d\n", ret, display->plane_id);
        drmModeFreeObjectProperties(props);
        return ret;
    }
    
    prop_id = get_property_id(fd, props, "SRC_Y");
    if (!prop_id) {
        fprintf(stderr, "Failed to find SRC_Y property for plane %d\n", display->plane_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->plane_id, prop_id, 0);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty SRC_Y error %d for plane %d\n", ret, display->plane_id);
        drmModeFreeObjectProperties(props);
        return ret;
    }
    
    prop_id = get_property_id(fd, props, "SRC_W");
    if (!prop_id) {
        fprintf(stderr, "Failed to find SRC_W property for plane %d\n", display->plane_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->plane_id, prop_id, 320 << 16);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty SRC_W error %d for plane %d\n", ret, display->plane_id);
        drmModeFreeObjectProperties(props);
        return ret;
    }
    
    prop_id = get_property_id(fd, props, "SRC_H");
    if (!prop_id) {
        fprintf(stderr, "Failed to find SRC_H property for plane %d\n", display->plane_id);
        drmModeFreeObjectProperties(props);
        return -1;
    }
    ret = drmModeAtomicAddProperty(req, display->plane_id, prop_id, 320 << 16);
    drmModeFreeObjectProperties(props);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty SRC_H error %d for plane %d\n", ret, display->plane_id);
        return ret;
    }
    
    return 0;
}

int main(int argc, char **argv)
{
    int fd;
    drmModeRes *res = NULL;
    drmModePlaneRes *plane_res = NULL;
    struct display_info displays[MAX_DISPLAYS] = {0};
    bool *crtc_used = NULL;
    drmModeAtomicReq *req = NULL;
    int display_count = 0;
    int ret;

    fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        perror("open /dev/dri/card0");
        return 1;
    }

    // 获取DRM版本信息
    drmVersionPtr version = drmGetVersion(fd);
    if (version) {
        printf("Using DRM driver: %s %d.%d.%d\n", 
               version->name, version->version_major, 
               version->version_minor, version->version_patchlevel);
        drmFreeVersion(version);
    }

    res = drmModeGetResources(fd);
    if (!res) {
        perror("drmModeGetResources");
        close(fd);
        return 1;
    }

    printf("Number of CRTCs: %d\n", res->count_crtcs);
    printf("Number of connectors: %d\n", res->count_connectors);
    printf("Number of encoders: %d\n", res->count_encoders);

    if (res->count_crtcs == 0) {
        fprintf(stderr, "No CRTCs found\n");
        goto error;
    }
    if (res->count_connectors == 0) {
        fprintf(stderr, "No connectors found\n");
        goto error;
    }

    // 分配CRTC使用数组
    crtc_used = calloc(res->count_crtcs, sizeof(bool));
    if (!crtc_used) {
        fprintf(stderr, "Failed to allocate CRTC usage array\n");
        goto error;
    }

    // 查找所有已连接的连接器
    display_count = find_connected_connectors(fd, res, displays);
    if (display_count == 0) {
        fprintf(stderr, "No connected connectors found\n");
        goto error;
    }
    
    printf("Found %d connected display(s)\n", display_count);

    ret = drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1);
    if (ret != 0) {
        printf("drmSetClientCap DRM_CLIENT_CAP_UNIVERSAL_PLANES error %d\n", ret);
    }

    plane_res = drmModeGetPlaneResources(fd);
    if (!plane_res || plane_res->count_planes == 0) {
        fprintf(stderr, "No planes available\n");
        goto error;
    }

    printf("Number of planes: %d\n", plane_res->count_planes);

    // 为每个显示设置资源
    for (int i = 0; i < display_count; i++) {
        // 查找兼容的CRTC
        displays[i].crtc_id = find_compatible_crtc(fd, res, displays[i].connector, crtc_used);
        if (!displays[i].crtc_id) {
            fprintf(stderr, "Failed to find compatible CRTC for connector %d\n", displays[i].conn_id);
            // 跳过这个显示器，继续处理其他显示器
            displays[i].active = false;
            continue;
        }
        
        // 设置帧缓冲区尺寸
        displays[i].buf.width = displays[i].connector->modes[0].hdisplay;
        displays[i].buf.height = displays[i].connector->modes[0].vdisplay;
        printf("Creating FB for connector %d: %dx%d\n", 
               displays[i].conn_id, displays[i].buf.width, displays[i].buf.height);
        
        // 创建帧缓冲区
        ret = modeset_create_fb(fd, &displays[i].buf);
        if (ret != 0) {
            fprintf(stderr, "Failed to create framebuffer for connector %d\n", displays[i].conn_id);
            // 跳过这个显示器，继续处理其他显示器
            displays[i].active = false;
            continue;
        }
        
        // 查找支持当前CRTC的平面
        for (int j = 0; j < (int)plane_res->count_planes; j++) {
            uint32_t plane = plane_res->planes[j];
            if (plane_supports_crtc(fd, res, plane, displays[i].crtc_id)) {
                displays[i].plane_id = plane;
                break;
            }
        }
        
        if (!displays[i].plane_id) {
            fprintf(stderr, "No plane found that supports CRTC %d for connector %d\n", 
                    displays[i].crtc_id, displays[i].conn_id);
            // 跳过这个显示器，继续处理其他显示器
            displays[i].active = false;
            continue;
        }
        
        printf("Using plane: %d for connector %d (CRTC %d)\n", 
               displays[i].plane_id, displays[i].conn_id, displays[i].crtc_id);
    }

    ret = drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1);
    if (ret != 0) {
        printf("drmSetClientCap DRM_CLIENT_CAP_ATOMIC error %d\n", ret);
        goto error;
    }

    // 为每个显示准备属性
    for (int i = 0; i < display_count; i++) {
        if (!displays[i].active) continue;
        
        ret = prepare_display_properties(fd, &displays[i]);
        if (ret != 0) {
            fprintf(stderr, "Failed to prepare properties for connector %d\n", displays[i].conn_id);
            displays[i].active = false;
            continue;
        }
    }

    // 创建原子请求
    req = drmModeAtomicAlloc();
    if (!req) {
        fprintf(stderr, "Failed to allocate atomic request\n");
        goto error;
    }

    // 为每个显示添加原子属性
    int active_displays = 0;
    for (int i = 0; i < display_count; i++) {
        if (!displays[i].active) continue;
        
        ret = add_display_atomic_properties(fd, req, &displays[i]);
        if (ret < 0) {
            printf("Failed to add atomic properties for connector %d: %d\n", displays[i].conn_id, ret);
            displays[i].active = false;
            continue;
        }
        active_displays++;
    }
    
    if (active_displays == 0) {
        fprintf(stderr, "No active displays to configure\n");
        goto error;
    }
    
    printf("Committing atomic configuration for %d displays...\n", active_displays);
    uint32_t flags = DRM_MODE_ATOMIC_ALLOW_MODESET | DRM_MODE_ATOMIC_NONBLOCK;
    ret = drmModeAtomicCommit(fd, req, flags, NULL);
    if (ret != 0) {
        printf("drmModeAtomicCommit error %d: %s\n", ret, strerror(-ret));
        
        // 尝试不使用NONBLOCK标志
        printf("Retrying without NONBLOCK flag...\n");
        flags = DRM_MODE_ATOMIC_ALLOW_MODESET;
        ret = drmModeAtomicCommit(fd, req, flags, NULL);
        if (ret != 0) {
            printf("drmModeAtomicCommit error %d: %s\n", ret, strerror(-ret));
            goto error;
        }
    }
    
    printf("Atomic configuration committed successfully for %d displays. Press Enter to exit...\n", active_displays);
    getchar();

    // Cleanup
    drmModeAtomicFree(req);
    req = NULL;
    
    for (int i = 0; i < display_count; i++) {
        if (displays[i].active) {
            modeset_destroy_fb(fd, &displays[i].buf);
            if (displays[i].blob_id) {
                drmModeDestroyPropertyBlob(fd, displays[i].blob_id);
            }
        }
        if (displays[i].connector) {
            drmModeFreeConnector(displays[i].connector);
        }
    }
    
    free(crtc_used);
    drmModeFreePlaneResources(plane_res);
    drmModeFreeResources(res);
    close(fd);

    return 0;

error:
    if (req) drmModeAtomicFree(req);
    
    for (int i = 0; i < display_count; i++) {
        if (displays[i].active) {
            modeset_destroy_fb(fd, &displays[i].buf);
            if (displays[i].blob_id) {
                drmModeDestroyPropertyBlob(fd, displays[i].blob_id);
            }
        }
        if (displays[i].connector) {
            drmModeFreeConnector(displays[i].connector);
        }
    }
    
    free(crtc_used);
    if (plane_res) drmModeFreePlaneResources(plane_res);
    if (res) drmModeFreeResources(res);
    if (fd >= 0) close(fd);
    return 1;
}