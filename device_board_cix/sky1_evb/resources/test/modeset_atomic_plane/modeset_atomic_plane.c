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

struct buffer_object {
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t handle;
    uint32_t size;
    uint8_t *vaddr;
    uint32_t fb_id;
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

// 查找第一个已连接且有可用模式的连接器
static drmModeConnector* find_connected_connector(int fd, drmModeRes *res)
{
    drmModeConnector *conn;
    for (int i = 0; i < res->count_connectors; i++) {
        conn = drmModeGetConnector(fd, res->connectors[i]);
        if (!conn) continue;
        
        if (conn->connection == DRM_MODE_CONNECTED && conn->count_modes > 0) {
            printf("Using connector %d (type: %d)\n", conn->connector_id, conn->connector_type);
            return conn;
        }
        
        drmModeFreeConnector(conn);
    }
    return NULL;
}

// 查找与连接器兼容的CRTC
static uint32_t find_compatible_crtc(int fd, drmModeRes *res, drmModeConnector *conn)
{
    // 1. 如果连接器已经有分配编码器，使用其CRTC
    if (conn->encoder_id) {
        drmModeEncoder *enc = drmModeGetEncoder(fd, conn->encoder_id);
        if (enc && enc->crtc_id) {
            printf("Using existing encoder CRTC: %d\n", enc->crtc_id);
            uint32_t crtc_id = enc->crtc_id;
            drmModeFreeEncoder(enc);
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
            printf("Using encoder CRTC: %d\n", enc->crtc_id);
            uint32_t crtc_id = enc->crtc_id;
            drmModeFreeEncoder(enc);
            return crtc_id;
        }
        
        drmModeFreeEncoder(enc);
    }
    
    // 3. 回退到第一个CRTC
    printf("Using fallback CRTC: %d\n", res->crtcs[0]);
    return res->crtcs[0];
}

// 获取属性信息并打印
static void print_property_info(int fd, uint32_t prop_id, const char *name)
{
    drmModePropertyPtr prop = drmModeGetProperty(fd, prop_id);
    if (prop) {
        printf("Property '%s' (id=%u) flags: 0x%x\n", name, prop->prop_id, prop->flags);
        if (prop->flags & DRM_MODE_PROP_RANGE) {
            printf("  Range: min=%" PRIu64 ", max=%" PRIu64 "\n", prop->values[0], prop->values[1]);
        } else if (prop->flags & DRM_MODE_PROP_BLOB) {
            printf("  Type: BLOB\n");
        } else if (prop->flags & DRM_MODE_PROP_OBJECT) {
            printf("  Type: OBJECT\n");
        } else if (prop->flags & DRM_MODE_PROP_SIGNED_RANGE) {
            printf("  Signed Range: min=%" PRId64 ", max=%" PRId64 "\n", 
                   (int64_t)prop->values[0], (int64_t)prop->values[1]);
        }
        drmModeFreeProperty(prop);
    }
}

// 检查平面是否支持CRTC - 修复位掩码检查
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

int main(int argc, char **argv)
{
    int fd;
    drmModeConnector *conn = NULL;
    drmModeRes *res = NULL;
    drmModePlaneRes *plane_res = NULL;
    drmModeObjectProperties *props = NULL;
    drmModeAtomicReq *req = NULL;
    uint32_t conn_id;
    uint32_t crtc_id;
    uint32_t plane_id = 0;
    uint32_t blob_id = 0;
    uint32_t property_crtc_id = 0;
    uint32_t property_mode_id = 0;
    uint32_t property_active = 0;
    uint32_t property_fb_id = 0;
    uint32_t property_crtc_x = 0;
    uint32_t property_crtc_y = 0;
    uint32_t property_crtc_w = 0;
    uint32_t property_crtc_h = 0;
    uint32_t property_src_x = 0;
    uint32_t property_src_y = 0;
    uint32_t property_src_w = 0;
    uint32_t property_src_h = 0;
    struct buffer_object buf = {0};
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

    if (res->count_crtcs == 0) {
        fprintf(stderr, "No CRTCs found\n");
        goto error;
    }
    if (res->count_connectors == 0) {
        fprintf(stderr, "No connectors found\n");
        goto error;
    }

    // 查找第一个已连接的连接器
    conn = find_connected_connector(fd, res);
    if (!conn) {
        fprintf(stderr, "No connected connector found\n");
        goto error;
    }
    
    conn_id = conn->connector_id;
    
    // 查找兼容的CRTC
    crtc_id = find_compatible_crtc(fd, res, conn);
    if (!crtc_id) {
        fprintf(stderr, "Failed to find compatible CRTC\n");
        goto error;
    }

    printf("Selected mode: %dx%d@%d\n", 
           conn->modes[0].hdisplay, 
           conn->modes[0].vdisplay, 
           conn->modes[0].vrefresh);

    buf.width = conn->modes[0].hdisplay;
    buf.height = conn->modes[0].vdisplay;
    printf("Creating FB: %dx%d\n", buf.width, buf.height);

    ret = modeset_create_fb(fd, &buf);
    if (ret != 0) {
        fprintf(stderr, "Failed to create framebuffer\n");
        goto error;
    }

    ret = drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1);
    if (ret != 0) {
        printf("drmSetClientCap DRM_CLIENT_CAP_UNIVERSAL_PLANES error %d\n", ret);
    }

    plane_res = drmModeGetPlaneResources(fd);
    if (!plane_res || plane_res->count_planes == 0) {
        fprintf(stderr, "No planes available\n");
        goto error;
    }
    
    // 查找支持当前CRTC的平面
    for (int i = 0; i < (int)plane_res->count_planes; i++) {
        uint32_t plane = plane_res->planes[i];
        if (plane_supports_crtc(fd, res, plane, crtc_id)) {
            plane_id = plane;
            break;
        }
    }
    
    if (!plane_id) {
        fprintf(stderr, "No plane found that supports CRTC %d\n", crtc_id);
        goto error;
    }
    
    printf("Using plane: %d (supports CRTC %d)\n", plane_id, crtc_id);

    // 获取平面信息
    drmModePlane *plane_info = drmModeGetPlane(fd, plane_id);
    if (plane_info) {
        printf("Plane capabilities:\n");
        printf("  Possible CRTCs (bitmask): 0x%x\n", plane_info->possible_crtcs);
        printf("  Formats count: %d\n", plane_info->count_formats);
        printf("  Formats: ");
        for (uint32_t i = 0; i < plane_info->count_formats; i++) {
            printf("%4.4s ", (char*)&plane_info->formats[i]);
        }
        printf("\n");
        drmModeFreePlane(plane_info);
    }

    ret = drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1);
    if (ret != 0) {
        printf("drmSetClientCap DRM_CLIENT_CAP_ATOMIC error %d\n", ret);
    }

    // Get connector properties
    props = drmModeObjectGetProperties(fd, conn_id, DRM_MODE_OBJECT_CONNECTOR);
    if (!props) {
        perror("drmModeObjectGetProperties(connector)");
        goto error;
    }
    property_crtc_id = get_property_id(fd, props, "CRTC_ID");
    if (!property_crtc_id) {
        fprintf(stderr, "Failed to find CRTC_ID property\n");
        goto error;
    }
    drmModeFreeObjectProperties(props);
    props = NULL;

    // Get CRTC properties
    props = drmModeObjectGetProperties(fd, crtc_id, DRM_MODE_OBJECT_CRTC);
    if (!props) {
        perror("drmModeObjectGetProperties(crtc)");
        goto error;
    }
    property_active = get_property_id(fd, props, "ACTIVE");
    if (!property_active) {
        fprintf(stderr, "Failed to find ACTIVE property\n");
        goto error;
    }
    
    // 打印ACTIVE属性信息
    print_property_info(fd, property_active, "ACTIVE");
    
    property_mode_id = get_property_id(fd, props, "MODE_ID");
    if (!property_mode_id) {
        fprintf(stderr, "Failed to find MODE_ID property\n");
        goto error;
    }
    
    // 打印MODE_ID属性信息
    print_property_info(fd, property_mode_id, "MODE_ID");
    
    drmModeFreeObjectProperties(props);
    props = NULL;

    // 创建模式blob
    ret = drmModeCreatePropertyBlob(fd, &conn->modes[0], sizeof(conn->modes[0]), &blob_id);
    if (ret != 0) {
        printf("drmModeCreatePropertyBlob error %d\n", ret);
        goto error;
    }
    printf("Created mode blob: %u\n", blob_id);

    // 对于AMDGPU驱动，使用传统模式设置API
    printf("Using legacy mode setting for AMDGPU driver\n");
    drmModeCrtcPtr current_crtc = drmModeGetCrtc(fd, crtc_id);
    if (current_crtc) {
        ret = drmModeSetCrtc(fd, crtc_id, buf.fb_id, 
                             0, 0, &conn_id, 1, &conn->modes[0]);
        if (ret != 0) {
            printf("drmModeSetCrtc error %d: %s\n", ret, strerror(-ret));
            goto error;
        }
        drmModeFreeCrtc(current_crtc);
    } else {
        fprintf(stderr, "Failed to get current CRTC info\n");
        goto error;
    }

    printf("CRTC configuration set successfully.\n");
    printf("Press Enter to set plane...\n");
    getchar();

    // Get plane properties
    props = drmModeObjectGetProperties(fd, plane_id, DRM_MODE_OBJECT_PLANE);
    if (!props) {
        perror("drmModeObjectGetProperties(plane)");
        goto error;
    }
    
    // 打印所有平面属性
    printf("Plane properties:\n");
    for (uint32_t i = 0; i < props->count_props; i++) {
        drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[i]);
        if (prop) {
            printf("  %d: %s\n", prop->prop_id, prop->name);
            drmModeFreeProperty(prop);
        }
    }
    
    property_crtc_id = get_property_id(fd, props, "CRTC_ID");
    if (!property_crtc_id) {
        fprintf(stderr, "Failed to find plane CRTC_ID property\n");
        goto error;
    }
    property_fb_id = get_property_id(fd, props, "FB_ID");
    if (!property_fb_id) {
        fprintf(stderr, "Failed to find FB_ID property\n");
        goto error;
    }
    property_crtc_x = get_property_id(fd, props, "CRTC_X");
    if (!property_crtc_x) {
        fprintf(stderr, "Failed to find CRTC_X property\n");
        goto error;
    }
    property_crtc_y = get_property_id(fd, props, "CRTC_Y");
    if (!property_crtc_y) {
        fprintf(stderr, "Failed to find CRTC_Y property\n");
        goto error;
    }
    property_crtc_w = get_property_id(fd, props, "CRTC_W");
    if (!property_crtc_w) {
        fprintf(stderr, "Failed to find CRTC_W property\n");
        goto error;
    }
    property_crtc_h = get_property_id(fd, props, "CRTC_H");
    if (!property_crtc_h) {
        fprintf(stderr, "Failed to find CRTC_H property\n");
        goto error;
    }
    property_src_x = get_property_id(fd, props, "SRC_X");
    if (!property_src_x) {
        fprintf(stderr, "Failed to find SRC_X property\n");
        goto error;
    }
    property_src_y = get_property_id(fd, props, "SRC_Y");
    if (!property_src_y) {
        fprintf(stderr, "Failed to find SRC_Y property\n");
        goto error;
    }
    property_src_w = get_property_id(fd, props, "SRC_W");
    if (!property_src_w) {
        fprintf(stderr, "Failed to find SRC_W property\n");
        goto error;
    }
    property_src_h = get_property_id(fd, props, "SRC_H");
    if (!property_src_h) {
        fprintf(stderr, "Failed to find SRC_H property\n");
        goto error;
    }
    drmModeFreeObjectProperties(props);
    props = NULL;

    // 设置平面
    req = drmModeAtomicAlloc();
    if (!req) {
        fprintf(stderr, "Failed to allocate atomic request for plane\n");
        goto error;
    }

    // 设置平面属性
    ret = drmModeAtomicAddProperty(req, plane_id, property_crtc_id, crtc_id);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty property_crtc_id error %d\n", ret);
        goto error;
    }
    ret = drmModeAtomicAddProperty(req, plane_id, property_fb_id, buf.fb_id);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty property_fb_id error %d\n", ret);
        goto error;
    }
    ret = drmModeAtomicAddProperty(req, plane_id, property_crtc_x, 50);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty property_crtc_x error %d\n", ret);
        goto error;
    }
    ret = drmModeAtomicAddProperty(req, plane_id, property_crtc_y, 50);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty property_crtc_y error %d\n", ret);
        goto error;
    }
    ret = drmModeAtomicAddProperty(req, plane_id, property_crtc_w, 320);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty property_crtc_w error %d\n", ret);
        goto error;
    }
    ret = drmModeAtomicAddProperty(req, plane_id, property_crtc_h, 320);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty property_crtc_h error %d\n", ret);
        goto error;
    }
    ret = drmModeAtomicAddProperty(req, plane_id, property_src_x, 0);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty property_src_x error %d\n", ret);
        goto error;
    }
    ret = drmModeAtomicAddProperty(req, plane_id, property_src_y, 0);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty property_src_y error %d\n", ret);
        goto error;
    }
    ret = drmModeAtomicAddProperty(req, plane_id, property_src_w, 320 << 16);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty property_src_w error %d\n", ret);
        goto error;
    }
    ret = drmModeAtomicAddProperty(req, plane_id, property_src_h, 320 << 16);
    if (ret < 0) {
        printf("drmModeAtomicAddProperty property_src_h error %d\n", ret);
        goto error;
    }
    
    printf("Committing plane configuration...\n");
    uint32_t flags = DRM_MODE_ATOMIC_ALLOW_MODESET | DRM_MODE_ATOMIC_NONBLOCK;
    ret = drmModeAtomicCommit(fd, req, flags, NULL);
    if (ret != 0) {
        printf("drmModeAtomicCommit error %d: %s\n", ret, strerror(-ret));
        // 尝试传统平面设置
        printf("Falling back to legacy plane set\n");
        ret = drmModeSetPlane(fd, plane_id, crtc_id, buf.fb_id, 0,
                              50, 50, 320, 320,
                              0, 0, 320 << 16, 320 << 16);
        if (ret != 0) {
            printf("drmModeSetPlane error %d: %s\n", ret, strerror(-ret));
            
            // 尝试更小的平面
            printf("Trying smaller plane size (160x160)\n");
            ret = drmModeSetPlane(fd, plane_id, crtc_id, buf.fb_id, 0,
                                  50, 50, 160, 160,
                                  0, 0, 160 << 16, 160 << 16);
            if (ret != 0) {
                printf("drmModeSetPlane error %d: %s\n", ret, strerror(-ret));
                goto error;
            }
        }
    }
    drmModeAtomicFree(req);
    req = NULL;

    printf("Plane configuration committed successfully. Press Enter to exit...\n");
    getchar();

    // Cleanup
    modeset_destroy_fb(fd, &buf);
    if (blob_id) {
        drmModeDestroyPropertyBlob(fd, blob_id);
    }
    drmModeFreeConnector(conn);
    drmModeFreePlaneResources(plane_res);
    drmModeFreeResources(res);
    close(fd);

    return 0;

error:
    if (req) drmModeAtomicFree(req);
    if (props) drmModeFreeObjectProperties(props);
    if (blob_id) {
        drmModeDestroyPropertyBlob(fd, blob_id);
    }
    modeset_destroy_fb(fd, &buf);
    if (conn) drmModeFreeConnector(conn);
    if (plane_res) drmModeFreePlaneResources(plane_res);
    if (res) drmModeFreeResources(res);
    if (fd >= 0) close(fd);
    return 1;
}