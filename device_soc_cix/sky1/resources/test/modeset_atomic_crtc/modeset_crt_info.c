#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

// 将连接器类型转换为可读字符串
const char* connector_type_to_string(uint32_t type) {
    switch (type) {
        case DRM_MODE_CONNECTOR_Unknown:     return "Unknown";
        case DRM_MODE_CONNECTOR_VGA:         return "VGA";
        case DRM_MODE_CONNECTOR_DVII:        return "DVI-I";
        case DRM_MODE_CONNECTOR_DVID:        return "DVI-D";
        case DRM_MODE_CONNECTOR_DVIA:        return "DVI-A";
        case DRM_MODE_CONNECTOR_Composite:   return "Composite";
        case DRM_MODE_CONNECTOR_SVIDEO:      return "S-Video";
        case DRM_MODE_CONNECTOR_LVDS:        return "LVDS";
        case DRM_MODE_CONNECTOR_Component:   return "Component";
        case DRM_MODE_CONNECTOR_9PinDIN:     return "9-pin DIN";
        case DRM_MODE_CONNECTOR_DisplayPort: return "DisplayPort";
        case DRM_MODE_CONNECTOR_HDMIA:       return "HDMI-A";
        case DRM_MODE_CONNECTOR_HDMIB:       return "HDMI-B";
        case DRM_MODE_CONNECTOR_TV:          return "TV";
        case DRM_MODE_CONNECTOR_eDP:         return "eDP";
        case DRM_MODE_CONNECTOR_VIRTUAL:     return "Virtual";
        case DRM_MODE_CONNECTOR_DSI:         return "DSI";
        default:                            return "Unknown";
    }
}

// 将连接状态转换为可读字符串
const char* connection_status_to_string(uint32_t status) {
    switch (status) {
        case DRM_MODE_CONNECTED:    return "Connected";
        case DRM_MODE_DISCONNECTED: return "Disconnected";
        case DRM_MODE_UNKNOWNCONNECTION: return "Unknown";
        default:                    return "Invalid";
    }
}

// 扫描已连接的显示器
int scan_connected_displays(int fd) {
    drmModeResPtr resources;
    int i;
    
    // 获取DRM资源（连接器、CRTC、编码器等）
    resources = drmModeGetResources(fd);
    if (!resources) {
        fprintf(stderr, "Failed to get DRM resources\n");
        return -1;
    }
    
    printf("Scanning connected displays...\n");
    printf("Found %d connectors, %d CRTCs, %d encoders\n", 
           resources->count_connectors, resources->count_crtcs, resources->count_encoders);
    
    // 遍历所有连接器（通常对应物理显示接口）
    for (i = 0; i < resources->count_connectors; i++) {
        drmModeConnectorPtr connector = drmModeGetConnector(fd, resources->connectors[i]);
        if (!connector) {
            fprintf(stderr, "Failed to get connector %d\n", resources->connectors[i]);
            continue;
        }
        
        printf("\nConnector %d: %s, Status: %s\n", 
               connector->connector_id,
               connector_type_to_string(connector->connector_type),
               connection_status_to_string(connector->connection));
        
        printf("  Encoder ID: %d\n", connector->encoder_id);
        printf("  Modes available: %d\n", connector->count_modes);
        
        // 获取当前活动的编码器和CRTC信息
        if (connector->encoder_id) {
            drmModeEncoderPtr encoder = drmModeGetEncoder(fd, connector->encoder_id);
            if (encoder) {
                printf("  Encoder CRTC ID: %d\n", encoder->crtc_id);
                printf("  Encoder type: %d\n", encoder->encoder_type);
                
                if (encoder->crtc_id) {
                    printf("  Active CRTC ID: %d\n", encoder->crtc_id);
                    
                    // 获取CRTC（CRT控制器）的详细信息
                    drmModeCrtcPtr crtc = drmModeGetCrtc(fd, encoder->crtc_id);
                    if (crtc) {
                        printf("  CRTC mode: %s\n", crtc->mode_valid ? crtc->mode.name : "Invalid");
                        printf("  CRTC position: %dx%d\n", crtc->x, crtc->y);
                        drmModeFreeCrtc(crtc);
                    }
                } else {
                    printf("  No active CRTC assigned to encoder\n");
                }
                drmModeFreeEncoder(encoder);
            } else {
                printf("  Failed to get encoder %d\n", connector->encoder_id);
            }
        } else {
            printf("  No encoder assigned to connector\n");
        }
        
        drmModeFreeConnector(connector);
    }
    
    drmModeFreeResources(resources);
    return 0;
}

int main() {
    int fd;
    uint64_t has_dumb;
    
    // 打开DRM设备（通常第一个显卡是card0）
    fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        fprintf(stderr, "Failed to open DRM device\n");
        return 1;
    }
    
    // 检查是否支持dumb buffer功能（基本图形缓冲区管理）
    if (drmGetCap(fd, DRM_CAP_DUMB_BUFFER, &has_dumb) < 0 || !has_dumb) {
        fprintf(stderr, "DRM device does not support dumb buffers\n");
        close(fd);
        return 1;
    }
    
    // 扫描并显示连接的显示器信息
    scan_connected_displays(fd);
    
    close(fd);
    return 0;
}