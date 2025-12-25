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

static int modeset_create_fb(int fd, struct buffer_object *bo) {
    struct drm_mode_create_dumb create = {};
    struct drm_mode_map_dumb map = {};

    create.width = bo->width;
    create.height = bo->height;
    create.bpp = 32;
    if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) < 0) {
        perror("DRM_IOCTL_MODE_CREATE_DUMB");
        return -1;
    }

    bo->pitch = create.pitch;
    bo->size = create.size;
    bo->handle = create.handle;
    if (drmModeAddFB(fd, bo->width, bo->height, 24, 32, bo->pitch,
                     bo->handle, &bo->fb_id) != 0) {
        perror("drmModeAddFB");
        return -1;
    }

    map.handle = create.handle;
    if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map) < 0) {
        perror("DRM_IOCTL_MODE_MAP_DUMB");
        return -1;
    }

    bo->vaddr = mmap(0, create.size, PROT_READ | PROT_WRITE,
                     MAP_SHARED, fd, map.offset);
    if (bo->vaddr == MAP_FAILED) {
        perror("mmap");
        return -1;
    }

    // 填充白色背景
    memset(bo->vaddr, 0xff, bo->size);
    
    // 在中间添加一个红色矩形用于可视化
    for (int y = bo->height/4; y < 3*bo->height/4; y++) {
        for (int x = bo->width/4; x < 3*bo->width/4; x++) {
            uint8_t *pixel = bo->vaddr + y * bo->pitch + x * 4;
            pixel[0] = 0x00; // B
            pixel[1] = 0x00; // G
            pixel[2] = 0xFF; // R
            pixel[3] = 0x00; // A
        }
    }
    
    return 0;
}

static void modeset_destroy_fb(int fd, struct buffer_object *bo) {
    if (bo->fb_id)
        drmModeRmFB(fd, bo->fb_id);

    if (bo->vaddr)
        munmap(bo->vaddr, bo->size);

    if (bo->handle) {
        struct drm_mode_destroy_dumb destroy = { .handle = bo->handle };
        drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
    }
}

static uint32_t get_property_id(int fd, drmModeObjectProperties *props, const char *name) {
    for (uint32_t i = 0; i < props->count_props; i++) {
        drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[i]);
        if (!prop) continue;

        if (strcmp(prop->name, name) == 0) {
            uint32_t id = prop->prop_id;
            drmModeFreeProperty(prop);
            return id;
        }
        drmModeFreeProperty(prop);
    }
    fprintf(stderr, "Property '%s' not found\n", name);
    return 0;
}

static void print_properties(int fd, uint32_t obj_id, uint32_t obj_type) {
    drmModeObjectProperties *props = drmModeObjectGetProperties(fd, obj_id, obj_type);
    if (!props) {
        perror("drmModeObjectGetProperties");
        return;
    }
    
    printf("Properties for object %u (type %u):\n", obj_id, obj_type);
    for (uint32_t i = 0; i < props->count_props; i++) {
        drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[i]);
        if (prop) {
            printf("  %u: %s\n", prop->prop_id, prop->name);
            drmModeFreeProperty(prop);
        }
    }
    drmModeFreeObjectProperties(props);
}

// 查找CRTC在资源数组中的索引
static int find_crtc_index(drmModeRes *res, uint32_t crtc_id) {
    for (int i = 0; i < res->count_crtcs; i++) {
        if (res->crtcs[i] == crtc_id) {
            return i;
        }
    }
    return -1;
}

int main(int argc, char **argv) {
    int fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        perror("open");
        return 1;
    }

    drmModeRes *res = drmModeGetResources(fd);
    if (!res) {
        perror("drmModeGetResources");
        close(fd);
        return 1;
    }

    // 查找可用的连接器
    uint32_t conn_id = 0;
    drmModeConnector *conn = NULL;
    
    printf("Available connectors: %d\n", res->count_connectors);
    for (int i = 0; i < res->count_connectors; i++) {
        conn = drmModeGetConnector(fd, res->connectors[i]);
        if (!conn) continue;
        
        printf("Connector %d: status=%d, modes=%d\n", 
               conn->connector_id, conn->connection, conn->count_modes);
        
        // 选择已连接且有显示模式的连接器
        if (conn->connection == DRM_MODE_CONNECTED && conn->count_modes > 0) {
            conn_id = conn->connector_id;
            printf("Using connector %d with %d modes\n", conn_id, conn->count_modes);
            break;
        }
        
        drmModeFreeConnector(conn);
        conn = NULL;
    }
    
    if (!conn || conn_id == 0) {
        fprintf(stderr, "No active connector with modes found\n");
        drmModeFreeResources(res);
        close(fd);
        return 1;
    }

    // 查找CRTC
    uint32_t crtc_id = 0;
    if (res->count_crtcs > 0) {
        // 尝试使用连接器当前使用的CRTC
        if (conn->encoder_id) {
            drmModeEncoder *enc = drmModeGetEncoder(fd, conn->encoder_id);
            if (enc && enc->crtc_id) {
                crtc_id = enc->crtc_id;
                printf("Using current CRTC %d from encoder\n", crtc_id);
            }
            if (enc) drmModeFreeEncoder(enc);
        }
        
        // 如果没有当前CRTC，使用第一个可用的
        if (crtc_id == 0) {
            crtc_id = res->crtcs[0];
            printf("Using first available CRTC %d\n", crtc_id);
        }
    } else {
        fprintf(stderr, "No CRTCs available\n");
        goto out_conn;
    }

    // 设置帧缓冲区尺寸
    buf.width = conn->modes[0].hdisplay;
    buf.height = conn->modes[0].vdisplay;
    printf("Setting framebuffer size: %dx%d\n", buf.width, buf.height);

    // 启用通用平面
    if (drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1) != 0) {
        perror("drmSetClientCap(UNIVERSAL_PLANES)");
        goto out_conn;
    }

    drmModePlaneRes *plane_res = drmModeGetPlaneResources(fd);
    if (!plane_res || plane_res->count_planes < 1) {
        fprintf(stderr, "No planes found\n");
        goto out_conn;
    }
    
    // 查找CRTC在资源数组中的索引
    int crtc_index = find_crtc_index(res, crtc_id);
    if (crtc_index < 0) {
        fprintf(stderr, "CRTC %d not found in resources\n", crtc_id);
        goto out_plane_res;
    }
    printf("CRTC %d has index %d in resource array\n", crtc_id, crtc_index);
    
    // 查找合适的平面
    uint32_t plane_id = 0;
    for (uint32_t i = 0; i < plane_res->count_planes; i++) {
        drmModePlane *plane = drmModeGetPlane(fd, plane_res->planes[i]);
        if (!plane) continue;
        
        // 检查平面是否支持当前CRTC（使用CRTC索引）
        if (plane->possible_crtcs & (1 << crtc_index)) {
            plane_id = plane->plane_id;
            printf("Using plane %u for CRTC %u (index %d, mask 0x%x)\n", 
                   plane_id, crtc_id, crtc_index, plane->possible_crtcs);
            drmModeFreePlane(plane);
            break;
        }
        drmModeFreePlane(plane);
    }
    
    if (plane_id == 0) {
        fprintf(stderr, "No suitable plane found for CRTC %u (index %d). Trying fallback...\n", crtc_id, crtc_index);
        
        // 回退方案：尝试使用任何可用的平面
        for (uint32_t i = 0; i < plane_res->count_planes; i++) {
            drmModePlane *plane = drmModeGetPlane(fd, plane_res->planes[i]);
            if (!plane) continue;
            
            printf("Fallback plane %u: possible_crtcs=0x%x\n", plane->plane_id, plane->possible_crtcs);
            
            // 尝试使用任何支持至少一个CRTC的平面
            if (plane->possible_crtcs != 0) {
                plane_id = plane->plane_id;
                printf("Using fallback plane %u for CRTC %u\n", plane_id, crtc_id);
                drmModeFreePlane(plane);
                break;
            }
            drmModeFreePlane(plane);
        }
    }
    
    if (plane_id == 0) {
        fprintf(stderr, "No suitable plane found after fallback\n");
        goto out_plane_res;
    }

    if (modeset_create_fb(fd, &buf) != 0) {
        fprintf(stderr, "Failed to create framebuffer\n");
        goto out_plane_res;
    }

    // 启用原子操作
    if (drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1) != 0) {
        perror("drmSetClientCap(ATOMIC)");
        goto out_fb;
    }

    // 打印属性用于调试
    printf("\n=== Connector Properties ===\n");
    print_properties(fd, conn_id, DRM_MODE_OBJECT_CONNECTOR);
    
    printf("\n=== CRTC Properties ===\n");
    print_properties(fd, crtc_id, DRM_MODE_OBJECT_CRTC);
    
    printf("\n=== Plane Properties ===\n");
    print_properties(fd, plane_id, DRM_MODE_OBJECT_PLANE);

    // 获取连接器属性
    drmModeObjectProperties *props = drmModeObjectGetProperties(fd, conn_id, DRM_MODE_OBJECT_CONNECTOR);
    if (!props) {
        perror("drmModeObjectGetProperties(connector)");
        goto out_fb;
    }
    uint32_t property_crtc_id = get_property_id(fd, props, "CRTC_ID");
    drmModeFreeObjectProperties(props);

    // 获取CRTC属性
    props = drmModeObjectGetProperties(fd, crtc_id, DRM_MODE_OBJECT_CRTC);
    if (!props) {
        perror("drmModeObjectGetProperties(crtc)");
        goto out_fb;
    }
    uint32_t property_active = get_property_id(fd, props, "ACTIVE");
    uint32_t property_mode_id = get_property_id(fd, props, "MODE_ID");
    drmModeFreeObjectProperties(props);

    // 获取平面属性
    props = drmModeObjectGetProperties(fd, plane_id, DRM_MODE_OBJECT_PLANE);
    if (!props) {
        perror("drmModeObjectGetProperties(plane)");
        goto out_fb;
    }
    uint32_t plane_fb_id = get_property_id(fd, props, "FB_ID");
    uint32_t plane_crtc_id = get_property_id(fd, props, "CRTC_ID");
    uint32_t plane_src_x = get_property_id(fd, props, "SRC_X");
    uint32_t plane_src_y = get_property_id(fd, props, "SRC_Y");
    uint32_t plane_src_w = get_property_id(fd, props, "SRC_W");
    uint32_t plane_src_h = get_property_id(fd, props, "SRC_H");
    uint32_t plane_crtc_x = get_property_id(fd, props, "CRTC_X");
    uint32_t plane_crtc_y = get_property_id(fd, props, "CRTC_Y");
    uint32_t plane_crtc_w = get_property_id(fd, props, "CRTC_W");
    uint32_t plane_crtc_h = get_property_id(fd, props, "CRTC_H");
    drmModeFreeObjectProperties(props);

    // 验证关键属性
    if (!property_crtc_id) fprintf(stderr, "Property 'CRTC_ID' not found\n");
    if (!property_active) fprintf(stderr, "Property 'ACTIVE' not found\n");
    if (!property_mode_id) fprintf(stderr, "Property 'MODE_ID' not found\n");
    if (!plane_fb_id) fprintf(stderr, "Plane property 'FB_ID' not found\n");
    if (!plane_crtc_id) fprintf(stderr, "Plane property 'CRTC_ID' not found\n");
    
    if (!property_crtc_id || !property_active || !property_mode_id || 
        !plane_fb_id || !plane_crtc_id) {
        goto out_fb;
    }

    // 创建模式blob
    uint32_t blob_id;
    if (drmModeCreatePropertyBlob(fd, &conn->modes[0], sizeof(conn->modes[0]), &blob_id) != 0) {
        perror("drmModeCreatePropertyBlob");
        goto out_fb;
    }
    printf("Created mode blob: %u\n", blob_id);

    // 原子提交
    drmModeAtomicReq *req = drmModeAtomicAlloc();
    if (!req) {
        perror("drmModeAtomicAlloc");
        goto out_blob;
    }

    // 添加CRTC和连接器属性
    int ret = 0;
    ret = drmModeAtomicAddProperty(req, crtc_id, property_active, 1);
    printf("Added ACTIVE: %d\n", ret);
    
    ret = drmModeAtomicAddProperty(req, crtc_id, property_mode_id, blob_id);
    printf("Added MODE_ID: %d\n", ret);
    
    ret = drmModeAtomicAddProperty(req, conn_id, property_crtc_id, crtc_id);
    printf("Added CRTC_ID: %d\n", ret);
    
    // 添加平面属性
    ret = drmModeAtomicAddProperty(req, plane_id, plane_fb_id, buf.fb_id);
    printf("Added FB_ID: %d\n", ret);
    
    ret = drmModeAtomicAddProperty(req, plane_id, plane_crtc_id, crtc_id);
    printf("Added CRTC_ID: %d\n", ret);
    
    // 使用16.16定点数表示源尺寸
    uint32_t src_w = 320 << 16;
    uint32_t src_h = 320 << 16;
    
    ret = drmModeAtomicAddProperty(req, plane_id, plane_src_x, 0);
    printf("Added SRC_X: %d\n", ret);
    
    ret = drmModeAtomicAddProperty(req, plane_id, plane_src_y, 0);
    printf("Added SRC_Y: %d\n", ret);
    
    ret = drmModeAtomicAddProperty(req, plane_id, plane_src_w, src_w);
    printf("Added SRC_W: %d\n", ret);
    
    ret = drmModeAtomicAddProperty(req, plane_id, plane_src_h, src_h);
    printf("Added SRC_H: %d\n", ret);
    
    ret = drmModeAtomicAddProperty(req, plane_id, plane_crtc_x, 100);
    printf("Added CRTC_X: %d\n", ret);
    
    ret = drmModeAtomicAddProperty(req, plane_id, plane_crtc_y, 100);
    printf("Added CRTC_Y: %d\n", ret);
    
    ret = drmModeAtomicAddProperty(req, plane_id, plane_crtc_w, 320);
    printf("Added CRTC_W: %d\n", ret);
    
    ret = drmModeAtomicAddProperty(req, plane_id, plane_crtc_h, 320);
    printf("Added CRTC_H: %d\n", ret);
    
    // 提交原子操作
    uint32_t flags = DRM_MODE_ATOMIC_ALLOW_MODESET | DRM_MODE_ATOMIC_TEST_ONLY;
    printf("Testing atomic commit (TEST_ONLY)...\n");
    ret = drmModeAtomicCommit(fd, req, flags, NULL);
    if (ret != 0) {
        fprintf(stderr, "Atomic test commit failed: %s\n", strerror(-ret));
    } else {
        printf("Atomic test commit succeeded\n");
    }
    
    // 实际提交（如果测试通过）
    if (ret == 0) {
        flags = DRM_MODE_ATOMIC_ALLOW_MODESET;
        printf("Performing actual atomic commit...\n");
        ret = drmModeAtomicCommit(fd, req, flags, NULL);
        if (ret != 0) {
            fprintf(stderr, "Atomic commit failed: %s\n", strerror(-ret));
        } else {
            printf("Atomic commit succeeded\n");
        }
    }
    
    drmModeAtomicFree(req);

    printf("Press Enter to exit...");
    getchar();

out_blob:
    drmModeDestroyPropertyBlob(fd, blob_id);
out_fb:
    modeset_destroy_fb(fd, &buf);
out_plane_res:
    if (plane_res) drmModeFreePlaneResources(plane_res);
out_conn:
    if (conn) drmModeFreeConnector(conn);
    drmModeFreeResources(res);
    close(fd);
    return 0;
}