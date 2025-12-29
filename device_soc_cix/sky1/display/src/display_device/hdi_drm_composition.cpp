/*
 * Copyright (c) 2021-2023 Huawei Device Co., Ltd.
 * Copyright 2024 Cix Technology Group Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "hdi_drm_composition.h"
#include <cerrno>
#include "hdi_drm_layer.h"
#include <parameters.h>

namespace OHOS {
namespace HDI {
namespace DISPLAY {
HdiDrmComposition::HdiDrmComposition(const std::shared_ptr<DrmConnector> &connector,
                                     const std::shared_ptr<DrmCrtc> &crtc,
                                     const std::shared_ptr<DrmDevice> &drmDevice)
    : mDrmDevice(drmDevice), mConnector(connector), mCrtc(crtc)
{
    DISPLAY_LOGD();
}

int32_t HdiDrmComposition::Init()
{
    DISPLAY_LOGD();
    DISPLAY_CHK_RETURN((mCrtc == nullptr), DISPLAY_FAILURE, DISPLAY_LOGE("crtc is null"));
    DISPLAY_CHK_RETURN((mConnector == nullptr), DISPLAY_FAILURE, DISPLAY_LOGE("connector is null"));
    DISPLAY_CHK_RETURN((mDrmDevice == nullptr), DISPLAY_FAILURE, DISPLAY_LOGE("drmDevice is null"));

    mPlanes.clear();

    const auto& planes = mDrmDevice->GetDrmPipePlane(mCrtc->GetPipe());
    for (uint32_t i = 0; i < planes.size(); i++) {
        mPlanes.push_back(planes[i]);
        planes[i]->setIndex(i);
        if (i < 4) {
            planes[i]->setMaster(true);
        } else {
            planes[i]->setMaster(false);
        }
    }

    struct {
        bool operator() (std::shared_ptr<DrmPlane> m1,  std::shared_ptr<DrmPlane> m2)
        {
            if(m1->IsMasterPipe() != m2->IsMasterPipe()) {
                return !m1->IsMasterPipe();
            }
            if(m1->isSimpleLayer() == m2->isSimpleLayer()) {
                return m1->GetId() < m2->GetId();
            }
            return m1->isSimpleLayer();
        }
    } sortOverlay;

    std::sort(mPlanes.begin(), mPlanes.end(), sortOverlay);

    for (uint32_t i = 0; i < mPlanes.size() / 2; i++) {
        auto planeLeft = mPlanes[2 * i];
        auto planeRight = mPlanes[2 * i + 1];
        if (planeLeft->isSimpleLayer() == planeRight->isSimpleLayer())
            planeLeft->SetSplitPlane(planeRight);
    }

    for (auto plane: mPlanes) {
        DISPLAY_LOGD("plane: %{public}d", plane->GetId());
    }

    return DISPLAY_SUCCESS;
}

static int ChromaSubsampling(uint32_t format)
{
    switch (format) {
    case DRM_FORMAT_NV12:
    case DRM_FORMAT_NV21:
    case DRM_FORMAT_YUV420:
    case DRM_FORMAT_YVU420:
    case DRM_FORMAT_YUV422:
    case DRM_FORMAT_YVU422:
    case DRM_FORMAT_NV16:
    case DRM_FORMAT_NV61:
        return 2;
    default:
        return 1;
    }
    return 1;
}

bool HdiDrmComposition::DimensionValidate(HdiLayer* layer, bool& needSplit)
{
    /* Dimension validation constants */
    constexpr uint32_t MEM_CONFIG_ALIGNMENT = 16;
    constexpr uint32_t MEM_CONFIG_LINE_SIZE = 4096;
    constexpr uint32_t MIN_WIDTH = 4;
    constexpr uint32_t MAX_WIDTH = MEM_CONFIG_LINE_SIZE;
    constexpr uint32_t MIN_HEIGHT = 4;
    constexpr uint32_t MAX_HEIGHT = 4096;

    // Get source and display dimensions
    const IRect& sourceRect = layer->GetLayerCrop();
    const IRect& displayRect = layer->GetLayerDisplayRect();

    uint32_t srcWidth = sourceRect.w;
    uint32_t srcHeight = sourceRect.h;
    uint32_t dstWidth = displayRect.w;
    uint32_t dstHeight = displayRect.h;

    if (needSplit) {
        srcWidth /= 2;
        srcHeight /= 2;
        dstWidth /= 2;
        dstHeight /= 2;
    }

    bool needScaler = (srcWidth != dstWidth) ||  (srcHeight != dstHeight);
    uint32_t wHalfLimit = needScaler ? (MEM_CONFIG_LINE_SIZE / 2 - 8) : MEM_CONFIG_LINE_SIZE / 2; //8 is overlap for split.

    // Handle rotation transformations
    const TransformType transform = layer->GetTransFormType();
    if (transform == ROTATE_90 || transform == ROTATE_270) {
        std::swap(srcWidth, srcHeight);
    }

    // Get buffer information
    const HdiLayerBuffer* buffer = layer->GetCurrentBuffer();
    const uint32_t stride = buffer->GetStride();
    const PixelFormat pixel_format = static_cast<PixelFormat>(buffer->GetFormat());
    const uint32_t drm_format = DrmDevice::ConvertToDrmFormat(pixel_format);
    const uint32_t chroma_subsampling = ChromaSubsampling(drm_format);
    // Validation checks (fail-fast pattern)
    if (stride % MEM_CONFIG_ALIGNMENT != 0) {
        DISPLAY_LOGD("stride %{public}u not align to 16", stride);
        return false;
    }

    if (srcWidth < MIN_WIDTH || srcWidth > MAX_WIDTH ||
        srcHeight < MIN_HEIGHT || srcHeight > MAX_HEIGHT) {
        DISPLAY_LOGD("src with > max or min[%{public}d %{public}d]", srcWidth, srcHeight);
        return false;
    }

    if (dstWidth < MIN_WIDTH || dstWidth > MAX_WIDTH ||
        dstHeight < MIN_HEIGHT || dstHeight > MAX_HEIGHT) {
        DISPLAY_LOGD("dstWidth with > max or min[%{public}d %{public}d]", dstWidth, dstHeight);
        return false;
    }

    if (sourceRect.x % chroma_subsampling != 0 || sourceRect.y % chroma_subsampling != 0 ||
        srcWidth % chroma_subsampling != 0 || srcHeight % chroma_subsampling != 0) {
        DISPLAY_LOGD("chroma_subsampling[%{public}d] format subsampling is not[%{public}d %{public}d %{public}d %{public}d]"
            , chroma_subsampling, sourceRect.x, sourceRect.y, srcWidth, srcHeight);
        return false;
    }

    // afbc now skip
    if ((srcWidth > wHalfLimit)
        && (DrmPlane::isYUVFormat(drm_format)
            || (buffer->isAFBC() && !buffer->isAFBCWideblk()))) {
        DISPLAY_LOGD("afbc or yuv width is larger than 2048.");
        needSplit = true;
        return false;
    }

    if ((drm_format == DRM_FORMAT_YUV420_10BIT || drm_format == DRM_FORMAT_X0L2)
        && (sourceRect.x % 4) && srcWidth >= 2048) {
        DISPLAY_LOGD("yuv Limit");
        return false;
    }

    return true;
}

bool HdiDrmComposition::ScalerValidate(HdiLayer* layer, bool& needSplit, bool& needScaler)
{
    //const int VSIZE_IN  = 4096;
    //const int VSIZE_OUT = 4096;
    const int HSIZE_IN  = 2048;
    const int HSIZE_OUT = 2048;
    const float MAX_UP_RATIO   = 64.0f;
    const float MIN_DOWN_RATIO = 1/6.0f;

    const IRect& sourceRect = layer->GetLayerCrop();
    const IRect& displayRect = layer->GetLayerDisplayRect();

    uint32_t srcWidth = sourceRect.w;
    uint32_t srcHeight = sourceRect.h;
    uint32_t dstWidth = displayRect.w;
    uint32_t dstHeight = displayRect.h;

    if (needSplit) {
        srcWidth /= 2;
        srcHeight /= 2;
        dstWidth /= 2;
        dstHeight /= 2;
    }

    if(layer->GetTransFormType() == ROTATE_90
        || (layer->GetTransFormType() == ROTATE_270)) {
        std::swap(srcWidth, srcHeight);
    }

    needScaler = (srcWidth != dstWidth) ||  (srcHeight != dstHeight);

    if (!needScaler) {
        return true;
    }

    /*scaling width > 2048, need split*/
    if(srcWidth > HSIZE_IN ||
        dstWidth > HSIZE_OUT) {
        DISPLAY_LOGD("[%{public}d %{public}d] > 2048 need split", srcWidth, dstWidth);
        needSplit = true;
        return false;
    }

    const float ratioW = static_cast<float>(dstWidth) / srcWidth;
    const float ratioH = static_cast<float>(dstHeight) / srcHeight;

    if(ratioW > MAX_UP_RATIO ||
       ratioH > MAX_UP_RATIO ||
       ratioW < MIN_DOWN_RATIO ||
       ratioH < MIN_DOWN_RATIO) {
        DISPLAY_LOGD("[%{public}.2f %{public}.2f] MAX/MIN_RATIO", ratioW, ratioH);
        return false;
    }

    if ((srcWidth > dstWidth) || (srcHeight > dstHeight)) {
        DrmMode mode;
        auto ret = mConnector->GetModeFromId(mCrtc->GetActiveModeId(), mode);
        DISPLAY_CHK_RETURN((ret != DISPLAY_SUCCESS), false, DISPLAY_LOGE("can not get the mode from id %{public}d", mCrtc->GetActiveModeId()));
        auto htotal = mode.GetModeInfoPtr()->htotal;
        auto pxlclk = mode.GetModeInfoPtr()->clock * 1000;
        auto mclk = 800 * 1e6; //fixme: 800M aclk
        auto dispWidth = mode.GetModeInfoPtr()->hdisplay;

        float factor, threshold;
        threshold = float (mclk) / pxlclk;
        float numerator = (std::max(srcWidth, dstWidth) * srcHeight +
            dstWidth * (dstHeight - std::min(srcHeight, dstHeight))) * (htotal - 3);
        float denominator = (htotal - (1 + 2.0f * srcHeight / dstHeight)) * dstHeight * (dispWidth - 3);
        factor = numerator / denominator;
        if (factor > threshold) {
            DISPLAY_LOGD("[%{public}d %{public}d ] >  [%{public}d %{public}d ]", srcWidth, srcHeight, dstWidth, dstHeight);
            DISPLAY_LOGD("threshold: %{public}.2f factor:  %{public}.2f", threshold, factor);
            return false;
        }
    }
    return true;
}

bool HdiDrmComposition::RotationValidate(HdiLayer* layer)
{
    HdiLayerBuffer *buffer = layer->GetCurrentBuffer();

    if(layer->GetTransFormType() == ROTATE_90
        || (layer->GetTransFormType() == ROTATE_270)) {
        if (!buffer->isAFBC()) {
            return false;
        }
        // wide block and transform 90 not support
        if(buffer->isAFBCWideblk() && (layer->GetTransFormType() == ROTATE_90)) {
            return false;
        }
    }
    return true;
}

bool HdiDrmComposition::BlendValidate(HdiLayer* layer)
{
    if (HdiLayer::Intersect(&layer->GetLayerDisplayRect(), &mOverlapRect, &mOverlapRect)) {
        if(mBlendLayers.size() >= 5 && layer->GetLayerBlenType() != BLEND_NONE) {
            int found = std::count_if(mBlendLayers.begin(), mBlendLayers.end(),
                [](HdiLayer* l){ return l->GetLayerBlenType() == BLEND_NONE;});
            if (found == 0) {
                DISPLAY_LOGD("mBlendLayers: %{public}d, layer overlaps[%{public}d %{public}d %{public}d %{public}d]",
                    (int)mBlendLayers.size(), mOverlapRect.x, mOverlapRect.y, mOverlapRect.w, mOverlapRect.h);
                return false;
            }
        }
    } else {
        mOverlapRect = {0, 0, 0, 0};
    }
    //DISPLAY_LOGD("mBlendLayers: %{public}d, layer overlaps[%{public}d %{public}d %{public}d %{public}d]",
    //            (int)mBlendLayers.size(), mOverlapRect.x, mOverlapRect.y, mOverlapRect.w, mOverlapRect.h);
    //auto displyRect = layer->GetLayerDisplayRect();
    //DISPLAY_LOGD("layer id: %{public}d display[%{public}d %{public}d %{public}d %{public}d]",
    //            layer->GetId(), displyRect.x, displyRect.y, displyRect.w, displyRect.h);
    mBlendLayers.push_back(layer);
    return true;
}

bool HdiDrmComposition::ValidateLayerForDevice(HdiLayer* layer)
{
    bool dimesionNeedSplit = false;

    if (!layer || !layer->GetCurrentBuffer()) {
        DISPLAY_LOGD("layer is null");
        return false;
    }

    if (!RotationValidate(layer)) {
        DISPLAY_LOGD("RotationValidate failed");
        return false;
    }

    if (!BlendValidate(layer)) {
        DISPLAY_LOGD("BlendValidate failed");
        return false;
    }

    if (!DimensionValidate(layer, dimesionNeedSplit)) {
        if (dimesionNeedSplit) {
            if (!DimensionValidate(layer, dimesionNeedSplit)) {
                DISPLAY_LOGD("DimensionValidate failed");
                return false;
            }
        } else
            return false;
    }

    bool needSplit = dimesionNeedSplit;
    bool needScaler = false;

    if (!ScalerValidate(layer, needSplit, needScaler)) {
        if (dimesionNeedSplit || !needSplit) {
            DISPLAY_LOGD("ScalerValidate failed");
            return false;
        }
        if (!ScalerValidate(layer, needSplit, needScaler)) {
            DISPLAY_LOGD("ScalerValidate failed");
            return false;
        }
        needSplit = true;
    }

    for (auto drmPlane: mPlanes) {
        if(!drmPlane->IsIdle()) {
            continue;
        }
        if (!drmPlane->FormatValidate(layer->GetCurrentBuffer()->GetFormat())) {
            DISPLAY_LOGD("FormatValidate failed for this plane%{public}d", drmPlane->GetId());
            continue;
        }

        if (!drmPlane->IsMasterPipe()) {
            bool interlave = false;
            for (auto plane: mPlanes) {
                if (plane->IsMasterPipe() && !plane->IsIdle()) {
                    DISPLAY_LOGD("master pipe has used. then slave pipe should not be used again");
                    interlave = true;
                    break;
                }
            }
            if (interlave)
                continue;
        }

        if (needSplit && (!drmPlane->GetSplitPlane() || !drmPlane->GetSplitPlane()->IsIdle())) {
            DISPLAY_LOGD("no split plane for this plane%{public}d", drmPlane->GetId());
            continue;
        }

        if (needScaler) {
            if (!drmPlane->getScalerMask()) {
                DISPLAY_LOGD("no scaler for this plane%{public}d", drmPlane->GetId());
                continue;
            }
            uint32_t scalerMask = drmPlane->getScalerMask();
            if (needSplit) {
                scalerMask |= drmPlane->GetSplitPlane()->getScalerMask();
            }
            DISPLAY_LOGD("scaler %{public}0x for this plane%{public}d needSplit=%{public}d"
                , scalerMask, drmPlane->GetId(), needSplit);
            for (auto plane: mPlanes) {
                if (plane->getScalerMask() & scalerMask) {
                    DISPLAY_LOGD("scaler set this plane%{public}d to 0", plane->GetId());
                    plane->setScalerMask(0);
                }
            }
        }

        drmPlane->SetSplitState(needSplit);
        drmPlane->BindToPipe(1 << mCrtc->GetPipe());
        DISPLAY_LOGD("plane %{public}d will be used for layer%{public}d"
            , drmPlane->GetId(), layer->GetId());
        if (needSplit) {
            drmPlane->GetSplitPlane()->BindToPipe(1 << mCrtc->GetPipe());
            DISPLAY_LOGD("split plane %{public}d also be used.", drmPlane->GetSplitPlane()->GetId());
        }
        mComposerLayerPlaneMap.insert(std::make_pair(layer, drmPlane));
        return true;
    }
    DISPLAY_LOGD("No availed drm plane.");
    return false;
}

void HdiDrmComposition::ResetCompResource()
{
    for (auto drmPlane: mPlanes) {
        drmPlane->UnBindPipe();
        drmPlane->SetSplitState(false);
        drmPlane->setScalerMask(1 << (drmPlane->GetIndex() / 2));
        //DISPLAY_LOGD("scaler %{public}0x for this plane%{public}d", drmPlane->getScalerMask(), drmPlane->GetId());
    }
    mOverlapRect = {0, 0, mDisplayWidth, mDisplayHeight};
    mBlendLayers.clear();
    mScalerCount = 0;
    mComposerLayerPlaneMap.clear();
}

int32_t HdiDrmComposition::SetLayers(std::vector<HdiLayer*>& layers, HdiLayer& clientLayer) {
    DISPLAY_LOGD();
    std::set<uint32_t> clientComposedLayerIds;
    std::vector<uint32_t> deviceComposedLayerIds;
    std::vector<uint32_t> layersZOrder;
    bool needsRestart = false;
    int restartCount = 0;

    mDisplayWidth = clientLayer.GetLayerDisplayRect().w;
    mDisplayHeight = clientLayer.GetLayerDisplayRect().h;

    bool debugFallback = std::atoi(OHOS::system::GetParameter("ohos.debug.gpu_comp", "0").c_str());

    if (debugFallback) {
        ResetCompResource();
        goto fallbackClientCompostion;
    }

    do {
        needsRestart = false;
        ResetCompResource();
        deviceComposedLayerIds.clear();
        layersZOrder.clear();

        DISPLAY_LOGD("restart count %{public}d: layer: %{public}d", restartCount, (int)layers.size());
        if (restartCount > HdiDrmComposition::MAX_RESTART_COUNT) {
            DISPLAY_LOGD("restart count %{public}d: force to gpu composition", restartCount);
            goto fallbackClientCompostion;
        }
        for (uint32_t layerIdx = 0; layerIdx < layers.size(); ++layerIdx) {
            HdiLayer* currentLayer = layers[layerIdx];
            layersZOrder.push_back(currentLayer->GetZorder());

            if (clientComposedLayerIds.count(layerIdx) > 0) {
                currentLayer->SetDeviceSelect(COMPOSITION_CLIENT);
                DISPLAY_LOGD("Layer index %{public}u  COMPOSITION_CLIENT", layerIdx);
            } else if (currentLayer->GetCompositionType() == COMPOSITION_CLIENT ||
                /*currentLayer->GetCompositionType() == COMPOSITION_CURSOR ||*/
                !TryDeviceComposition(currentLayer, layerIdx, deviceComposedLayerIds)) {
                currentLayer->SetDeviceSelect(COMPOSITION_CLIENT);
                clientComposedLayerIds.insert(layerIdx);
                DISPLAY_LOGD("Layer index: %{public}u id=%{public}u COMPOSITION_CLIENT", layerIdx, currentLayer->GetId());
            }

            if (!clientComposedLayerIds.empty() && *clientComposedLayerIds.begin() == layerIdx) {
                if (ValidateLayerForDevice(&clientLayer)) {
                    clientLayer.SetLayerZorder(currentLayer->GetZorder());
                    DISPLAY_LOGD("Layer zorder %{public}u pushed as framebuffer target", currentLayer->GetZorder());
                } else {
                    if (deviceComposedLayerIds.empty()) {
                        DISPLAY_LOGE("No available slot for framebuffer target!");
                        return DISPLAY_FAILURE;
                    }
                    DISPLAY_LOGD("no availd drm plane? need restart");
                    clientComposedLayerIds.insert(deviceComposedLayerIds.back());
                    deviceComposedLayerIds.pop_back();
                    needsRestart = true;
                    restartCount++;
                }
            }
            bool restart = needsRestart;
            CheckIntermediateLayers(layerIdx, layers, layersZOrder,
                                  clientComposedLayerIds, needsRestart);
            if (!restart && needsRestart)
                restartCount++;
        }
    } while (needsRestart);

    return DISPLAY_SUCCESS;

fallbackClientCompostion:
    for (auto layer: layers) {
        layer->SetDeviceSelect(COMPOSITION_CLIENT);
    }
    if (!ValidateLayerForDevice(&clientLayer)) {
        DISPLAY_LOGE("No available slot for framebuffer target!");
        return DISPLAY_FAILURE;
    }
    return DISPLAY_SUCCESS;
}

bool HdiDrmComposition::TryDeviceComposition(HdiLayer* layer, uint32_t layerIdx,
                                           std::vector<uint32_t>& deviceLayers) {
    if (ValidateLayerForDevice(layer)) {
        layer->SetDeviceSelect(COMPOSITION_DEVICE);
        deviceLayers.push_back(layerIdx);
        DISPLAY_LOGD("layer index=%{public}d id=%{public}d COMPOSITION_DEVICE", layerIdx, layer->GetId());
        return true;
    }
    return false;
}

void HdiDrmComposition::CheckIntermediateLayers(uint32_t currentIdx,
                                              const std::vector<HdiLayer*>& layers,
                                              const std::vector<uint32_t>& zOrders,
                                              std::set<uint32_t>& clientLayers,
                                              bool& needsRestart) {
    if (clientLayers.empty()) return;

    for (uint32_t midLayerIdx = *clientLayers.begin() + 1;
         midLayerIdx < *clientLayers.rbegin(); ++midLayerIdx) {

        if (clientLayers.count(midLayerIdx) > 0) continue;

        const uint32_t midZOrder = zOrders[midLayerIdx];
        for (uint32_t clientLayerIdx : clientLayers) {
            if (zOrders[clientLayerIdx] > midZOrder &&
                HdiLayer::Intersect(&layers[midLayerIdx]->GetLayerDisplayRect(),
                    &layers[clientLayerIdx]->GetLayerDisplayRect())) {
                clientLayers.insert(midLayerIdx);
                needsRestart = true;
                break;
            }
        }
    }
}

int32_t HdiDrmComposition::SetCrtcProperty(DrmPlane &drmPlane,
                                           drmModeAtomicReqPtr pset,
                                           int32_t x,  int32_t y,
                                           int32_t w,  int32_t h)
{
    int ret;

    ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropCrtc_xId(), x);
    DISPLAY_LOGD("set the fb planeid %{public}d, GetPropCrtc_xId %{public}d, displayRect.x %{public}d", drmPlane.GetId(),
        drmPlane.GetPropCrtc_xId(), x);
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set the fb planeid failed errno : %{public}d", errno));

    ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropCrtc_yId(), y);
    DISPLAY_LOGD("set the fb planeid %{public}d, GetPropCrtc_yId %{public}d, displayRect.y %{public}d", drmPlane.GetId(),
        drmPlane.GetPropCrtc_yId(), y);
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set the fb planeid failed errno : %{public}d", errno));

    ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropCrtc_wId(), w);
    DISPLAY_LOGD("set the fb planeid %{public}d, GetPropCrtc_wId %{public}d, displayRect.w %{public}d", drmPlane.GetId(),
        drmPlane.GetPropCrtc_wId(), w);
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set the fb planeid failed errno : %{public}d", errno));

    ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropCrtc_hId(), h);
    DISPLAY_LOGD("set the fb planeid %{public}d, GetPropCrtc_hId %{public}d, displayRect.h %{public}d", drmPlane.GetId(),
        drmPlane.GetPropCrtc_xId(), h);
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set the fb planeid failed errno : %{public}d", errno));

    return DISPLAY_SUCCESS;
}

int32_t HdiDrmComposition::SetSrcProperty(DrmPlane &drmPlane,
                                            drmModeAtomicReqPtr pset,
                                            int32_t x,  int32_t y,
                                            int32_t w,  int32_t h)
{
    int ret;

    ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropSrc_xId(), x << 16); // 16:shift left 16 bits
    DISPLAY_LOGD("set the fb planeid %{public}d, GetPropSrc_xId %{public}d, sourceCrop.x %{public}d",
        drmPlane.GetId(), drmPlane.GetPropSrc_xId(), x);
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set the fb planeid failed errno : %{public}d", errno));

    ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropSrc_yId(), y << 16); // 16:shift left 16 bits
    DISPLAY_LOGD("set the fb planeid %{public}d, GetPropSrc_yId %{public}d, sourceCrop.y %{public}d",
        drmPlane.GetId(), drmPlane.GetPropSrc_yId(), y);
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set the fb planeid failed errno : %{public}d", errno));

    ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropSrc_wId(),
                                   w << 16); // 16:shift left 16 bits
    DISPLAY_LOGD("set the fb planeid %{public}d, GetPropCrtc_wId %{public}d, sourceCrop.w %{public}d",
        drmPlane.GetId(), drmPlane.GetPropSrc_wId(), w);
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set the fb planeid failed errno : %{public}d", errno));

    ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropSrc_hId(),
        h << 16); // 16:shift left 16 bits
    DISPLAY_LOGD("set the fb planeid %{public}d, GetPropSrc_hId %{public}d, sourceCrop.h %{public}d",
        drmPlane.GetId(), drmPlane.GetPropSrc_hId(), h);
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set the fb planeid failed errno : %{public}d", errno));

    return DISPLAY_SUCCESS;
}

static uint64_t GetEnumValue(drmModePropertyPtr prop, const char *name)
{
    for (int i = 0; i < prop->count_enums; i++) {
        if (!strcmp(name, prop->enums[i].name)) {
            if (prop->flags & DRM_MODE_PROP_BITMASK) {
                return 1 << prop->enums[i].value;
            } else {
                return prop->enums[i].value;
            }
        }
    }
    DISPLAY_CHK_RETURN((true), UINT64_MAX, DISPLAY_LOGE(" prop  %{public}s can't find value for enum  %{public}s",  prop->name, name));
}

static int32_t SetPixelBlendModeProperty(DrmPlane &drmPlane,
                            drmModeAtomicReqPtr req,
                            uint32_t mode)
{
    drmModePropertyPtr prop = drmModeGetProperty(drmPlane.GetDrmFd(), drmPlane.GetPropBlendId());

    uint64_t value = 0;
    switch (mode) {
    case BLEND_NONE:
        value = GetEnumValue(prop, "None");
        break;
    case BLEND_SRCOVER:
        value = GetEnumValue(prop, "Pre-multiplied");
        break;
    case BLEND_CLEAR:
    case BLEND_SRC:
    case BLEND_DST:
    case BLEND_ADD:
        value = GetEnumValue(prop, "Coverage");
        break;
    default:
        DISPLAY_LOGD("PixelBlend mode=%{public}u not found", mode);
        drmModeFreeProperty(prop);
        return -EINVAL;
    }
    drmModeFreeProperty(prop);

    DISPLAY_LOGD("PixelBlend mode=%{public}u value=%{public}lu", mode, value);
    return drmModeAtomicAddProperty(req, drmPlane.GetId(), drmPlane.GetPropBlendId(), value);
}

static int32_t SetTransformProperty(DrmPlane &drmPlane,
                                    drmModeAtomicReqPtr pset,
                                    TransformType transform)
{
    uint32_t drm_transform = DRM_MODE_ROTATE_0;
    if (transform == ROTATE_90) {
        drm_transform = DRM_MODE_ROTATE_270;
    }
    return drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropRotationId(), drm_transform);
}

static uint16_t Expand8to16(uint8_t in)
{
    return (in << 8 | in);
}

static int32_t SetAlphaProperty(DrmPlane &drmPlane,
                                drmModeAtomicReqPtr pset,
                                LayerAlpha alpha)
{
    uint8_t gAlpha = 255;
    if (alpha.enGlobalAlpha)
        gAlpha = alpha.gAlpha;

    DISPLAY_LOGD("alpha.enGlobalAlpha= %{public}d alpha= %{public}u", alpha.enGlobalAlpha, gAlpha);
    return drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropAlphaId(), Expand8to16(gAlpha));
}

int32_t HdiDrmComposition::ApplyPlane(HdiDrmLayer &layer,
                                      HdiLayer &hlayer,
                                      DrmPlane &drmPlane,
                                      drmModeAtomicReqPtr pset)
{
    int ret;
    int fenceFd = layer.GetAcquireFenceFd();
    int propId = drmPlane.GetPropFenceInId();

    const IRect& sourceRect = layer.GetLayerCrop();
    const IRect& displayRect = layer.GetLayerDisplayRect();

    DISPLAY_LOGD();
    if (propId != 0) {
        DISPLAY_LOGD("set the fence in prop");
        if (fenceFd >= 0) {
            ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), propId, fenceFd);
            DISPLAY_LOGD("set the IfenceProp plane id %{public}d, propId %{public}d, fenceFd %{public}d",
                drmPlane.GetId(), propId, fenceFd);
            DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set IN_FENCE_FD failed"));
        }
    }

    ret = SetTransformProperty(drmPlane, pset, layer.GetTransFormType());
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set rotaion failed errno : %{public}d", errno));

    ret = SetAlphaProperty(drmPlane, pset, layer.GetAlpha());
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set alpha failed errno : %{public}d", errno));

    ret = SetPixelBlendModeProperty(drmPlane, pset, layer.GetLayerBlenType());
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set PixelBlendMode failed errno : %{public}d", errno));

    ret = SetCrtcProperty(drmPlane, pset, displayRect.x, displayRect.y, displayRect.w, displayRect.h);
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set Crtc failed errno : %{public}d", errno));

    ret = SetSrcProperty(drmPlane, pset, sourceRect.x, sourceRect.y, sourceRect.w, sourceRect.h);
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set Src failed errno : %{public}d", errno));

    ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropZposId(), drmPlane.GetZorder());
    DISPLAY_LOGD("set the fb planeid %{public}d, GetPropZposId %{public}d, zpos %{public}d",
        drmPlane.GetId(), drmPlane.GetPropZposId(), drmPlane.GetZorder());
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set the zpos failed errno : %{public}d", errno));

    ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropLayerSplitId(), drmPlane.GetSplitState());
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set Src failed errno : %{public}d", errno));

    // set fb id
    DrmGemBuffer *gemBuffer = layer.GetGemBuffer(mDrmDevice->GetDrmFd());
    DISPLAY_CHK_RETURN((gemBuffer == nullptr), DISPLAY_FAILURE, DISPLAY_LOGE("current gemBuffer is nullptr"));
    DISPLAY_CHK_RETURN((!gemBuffer->IsValid()), DISPLAY_FAILURE, DISPLAY_LOGE("the DrmGemBuffer is invalid"));
    ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropFbId(), gemBuffer->GetFbId());
    DISPLAY_LOGD("set the fb planeid %{public}d, propId %{public}d, fbId %{public}d",
        drmPlane.GetId(), drmPlane.GetPropFbId(), gemBuffer->GetFbId());
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set fb id failed errno : %{public}d", errno));

    // set crtc id
    ret = drmModeAtomicAddProperty(pset, drmPlane.GetId(), drmPlane.GetPropCrtcId(), mCrtc->GetId());
    DISPLAY_LOGD("set the crtc planeId %{public}d, propId %{public}d, crtcId %{public}d",
        drmPlane.GetId(), drmPlane.GetPropCrtcId(), mCrtc->GetId());
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set crtc id failed errno : %{public}d", errno));
    return DISPLAY_SUCCESS;
}

int32_t HdiDrmComposition::UpdateMode(std::unique_ptr<DrmModeBlock> &modeBlock)
{
    // set the mode
    DISPLAY_LOGD();
    if (mCrtc->NeedModeSet()) {
        int drmFd = mDrmDevice->GetDrmFd();
        drmModeAtomicReqPtr pset = drmModeAtomicAlloc();
        modeBlock = mConnector->GetModeBlockFromId(mCrtc->GetActiveModeId());
        if ((modeBlock != nullptr) && (modeBlock->GetBlockId() != DRM_INVALID_ID)) {
            // set to active
            DISPLAY_LOGD("set crtc to active");
            int ret = drmModeAtomicAddProperty(pset, mCrtc->GetId(), mCrtc->GetActivePropId(), 1);
            DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE,
                DISPLAY_LOGE("can not add the active prop errno %{public}d", errno));

            // set the mode id
            DISPLAY_LOGD("set the mode");
            ret = drmModeAtomicAddProperty(pset, mCrtc->GetId(), mCrtc->GetModePropId(), modeBlock->GetBlockId());
            DISPLAY_LOGD("set the mode planeId %{public}d, propId %{public}d, GetBlockId: %{public}d",
                mCrtc->GetId(), mCrtc->GetModePropId(), modeBlock->GetBlockId());
            DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE,
                DISPLAY_LOGE("can not add the mode prop errno %{public}d", errno));
            ret = drmModeAtomicAddProperty(pset, mConnector->GetId(), mConnector->GetPropCrtcId(), mCrtc->GetId());
            DISPLAY_LOGD("set the connector id: %{public}d, propId %{public}d, crtcId %{public}d",
                mConnector->GetId(), mConnector->GetPropCrtcId(), mCrtc->GetId());
            DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE,
                DISPLAY_LOGE("can not add the crtc id prop %{public}d", errno));

            uint32_t flags = DRM_MODE_ATOMIC_ALLOW_MODESET;
            ret = drmModeAtomicCommit(drmFd, pset, flags, nullptr);
            DISPLAY_CHK_RETURN((ret != 0), DISPLAY_FAILURE,
                DISPLAY_LOGE("drmModeAtomicCommit failed %{public}d errno %{public}d", ret, errno));
            mCrtc->ClearModeSet();
        }
    }
    return DISPLAY_SUCCESS;
}

int32_t HdiDrmComposition::RemoveUnusePlane(drmModeAtomicReqPtr pset)
{
    int ret = 0;
    /* Remove useless planes from the drm */
    for (uint32_t j = 0; j < mPlanes.size(); j++) {
        auto &drmPlane = mPlanes[j];
        if (drmPlane->GetPipe() == 0) {
            //DISPLAY_LOGD("no used plane %{public}s id %{public}d", drmPlane->GetName().c_str(), drmPlane->GetId());
            ret = drmModeAtomicAddProperty(pset, drmPlane->GetId(), drmPlane->GetPropCrtcId(), 0);
            ret = drmModeAtomicAddProperty(pset, drmPlane->GetId(), drmPlane->GetPropFbId(), 0);
        } else if (drmPlane->GetSplitState() && drmPlane->GetSplitPlane()) {
            auto plane = drmPlane->GetSplitPlane();
            ret = drmModeAtomicAddProperty(pset, plane->GetId(), plane->GetPropCrtcId(), 0);
            ret = drmModeAtomicAddProperty(pset, plane->GetId(), plane->GetPropFbId(), 0);
        }
    }
    return DISPLAY_SUCCESS;
}

int32_t HdiDrmComposition::FindPlaneAndApply(drmModeAtomicReqPtr pset)
{
    int32_t ret = 0;
    uint32_t z = 0;
    for(auto layerMap : mComposerLayerPlaneMap) {
        HdiLayer* hlayer = layerMap.first;
        HdiDrmLayer *layer = static_cast<HdiDrmLayer *>(hlayer);
        std::shared_ptr<DrmPlane> drmPlane = layerMap.second;
        drmPlane->SetZorder(z++);
        if (drmPlane->GetSplitState()) {
            z++;
        }
        DISPLAY_LOGD("MAP Card%{public}d zorder=%{public}d layerZ=%{public}d : %{public}d <-> %{public}d ",
            mDrmDevice->GetMinor(), drmPlane->GetZorder(), layer->GetZorder(), drmPlane->GetId(), layer->GetId());
        ret = ApplyPlane(*layer, *hlayer, *drmPlane, pset);
        if (ret != DISPLAY_SUCCESS) {
            DISPLAY_LOGE("apply plane failed");
            break;
        }
    }
    return DISPLAY_SUCCESS;
}

int32_t HdiDrmComposition::Apply(bool modeSet)
{
    uint64_t crtcOutFence = -1;
    int ret = 0;
    std::unique_ptr<DrmModeBlock> modeBlock;
    int drmFd = mDrmDevice->GetDrmFd();

    ret = UpdateMode(modeBlock);
    DISPLAY_CHK_RETURN((ret != DISPLAY_SUCCESS), DISPLAY_FAILURE, DISPLAY_LOGE("update mode failed"));

    DISPLAY_LOGD("mPlane size: %{public}zd mCompLayers size: %{public}zd", mPlanes.size(), mComposerLayerPlaneMap.size());
    DISPLAY_CHK_RETURN((mPlanes.size() < mCompLayers.size()), DISPLAY_FAILURE, DISPLAY_LOGE("plane not enough"));
    drmModeAtomicReqPtr pset = drmModeAtomicAlloc();
    DISPLAY_CHK_RETURN((pset == nullptr), DISPLAY_NULL_PTR,
        DISPLAY_LOGE("drm atomic alloc failed errno %{public}d", errno));
    AtomicReqPtr atomicReqPtr = AtomicReqPtr(pset);

    // set the outFence property
    ret = drmModeAtomicAddProperty(atomicReqPtr.Get(), mCrtc->GetId(), mCrtc->GetOutFencePropId(),
        (uint64_t)&crtcOutFence);

    DISPLAY_LOGD("Apply Set OutFence crtc id: %{public}d, fencePropId %{public}d crtcOutFence %{public}ld", mCrtc->GetId(),
        mCrtc->GetOutFencePropId(), crtcOutFence);
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE, DISPLAY_LOGE("set the outfence property of crtc failed "));

    // set the plane info.
    DISPLAY_LOGD("mCompLayers size %{public}zd", mComposerLayerPlaneMap.size());
    DISPLAY_LOGD("crtc id %{public}d connect id %{public}d encoder id %{public}d", mCrtc->GetId(),
        mConnector->GetId(), mConnector->GetEncoderId());

    /*  Bind the plane not used by other crtcs to the crtc. */
    FindPlaneAndApply(atomicReqPtr.Get());
    /* Remove useless planes from the drm */
    RemoveUnusePlane(atomicReqPtr.Get());

    ret = drmModeAtomicAddProperty(pset, mConnector->GetId(), mConnector->GetPropCrtcId(), mCrtc->GetId());
    DISPLAY_LOGD("set the connector id: %{public}d, propId %{public}d, crtcId %{public}d", mConnector->GetId(),
        mConnector->GetPropCrtcId(), mCrtc->GetId());
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE,
        DISPLAY_LOGE("can not add the crtc id prop %{public}d", errno));

    // set to active
    DISPLAY_LOGD("set crtc to active");
    ret = drmModeAtomicAddProperty(pset, mCrtc->GetId(), mCrtc->GetActivePropId(), 1);
    DISPLAY_CHK_RETURN((ret < 0), DISPLAY_FAILURE,
         DISPLAY_LOGE("can not add the active prop errno %{public}d", errno));

    ret = drmIsMaster(drmFd);
    if(!ret){
        DISPLAY_LOGE("set master");
        drmSetMaster(drmFd);
    }

    uint32_t flags = DRM_MODE_ATOMIC_ALLOW_MODESET;

    ret = drmModeAtomicCommit(drmFd, atomicReqPtr.Get(), flags, nullptr);
    DISPLAY_CHK_RETURN((ret != 0), DISPLAY_FAILURE,
        DISPLAY_LOGE("drmModeAtomicCommit failed %{public}d errno %{public}d", ret, errno));
    // set the release fence
    DISPLAY_LOGD("set the release fence %{public}ld",crtcOutFence);
    for (auto layer : mCompLayers) {
        layer->SetReleaseFence(static_cast<int>(crtcOutFence));
    }

    return DISPLAY_SUCCESS;
}
} // OHOS
} // HDI
} // DISPLAY
