/*
 * Copyright (c) 2021 Huawei Device Co., Ltd.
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

#ifndef HDI_DRM_COMPOSITION_H
#define HDI_DRM_COMPOSITION_H
#include <vector>
#include <memory>
#include <map>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include "drm_device.h"
#include "hdi_composer.h"
#include "hdi_device_common.h"
#include "hdi_drm_layer.h"

namespace OHOS {
namespace HDI {
namespace DISPLAY {
class AtomicReqPtr {
public:
    explicit AtomicReqPtr(drmModeAtomicReqPtr ptr) : mPtr(ptr) {}
    virtual ~AtomicReqPtr()
    {
        if (mPtr != nullptr)
            drmModeAtomicFree(mPtr);
    }
    drmModeAtomicReqPtr Get() const
    {
        return mPtr;
    }

private:
    drmModeAtomicReqPtr mPtr;
};

class HdiDrmComposition : public HdiComposition {
public:
    HdiDrmComposition(const std::shared_ptr<DrmConnector> &connector,
                                      const std::shared_ptr<DrmCrtc> &crtc,
                                      const std::shared_ptr<DrmDevice> &drmDevice);
    ~HdiDrmComposition() override {}
    int32_t Init() override;
    int32_t SetLayers(std::vector<HdiLayer *> &layers, HdiLayer &clientLayer) override;
    int32_t Apply(bool modeSet) override;
    int32_t UpdateMode(std::unique_ptr<DrmModeBlock> &modeBlock);

private:
    int32_t ApplyPlane(HdiDrmLayer &layer, HdiLayer &hlayer, DrmPlane &drmPlane, drmModeAtomicReqPtr pset);
    int32_t SetSrcProperty(DrmPlane &drmPlane, drmModeAtomicReqPtr pset, int32_t x,  int32_t y, int32_t w,  int32_t h);
    int32_t SetCrtcProperty(DrmPlane &drmPlane, drmModeAtomicReqPtr pset, int32_t x,  int32_t y, int32_t w,  int32_t h);
    int32_t RemoveUnusePlane(drmModeAtomicReqPtr pset);
    int32_t FindPlaneAndApply(drmModeAtomicReqPtr pset);
    std::shared_ptr<DrmDevice> mDrmDevice;
    std::shared_ptr<DrmConnector> mConnector;
    std::shared_ptr<DrmCrtc> mCrtc;
    std::vector<std::shared_ptr<DrmPlane>> mPrimPlanes;
    std::vector<std::shared_ptr<DrmPlane>> mOverlayPlanes;
    std::vector<std::shared_ptr<DrmPlane>> mPlanes;
    std::multimap<HdiLayer*, std::shared_ptr<DrmPlane>, SortLayersByZ> mComposerLayerPlaneMap;
    std::vector<HdiLayer*> mBlendLayers;
    int mScalerCount = 0;
    IRect mOverlapRect;
    int mDisplayWidth = 1920;
    int mDisplayHeight = 1080;
    static const int MAX_RESTART_COUNT = 8;
private:
    bool DimensionValidate(HdiLayer* layer, bool& needSplit);
    bool ScalerValidate(HdiLayer* layer, bool& needSplit, bool& needScaler);
    bool RotationValidate(HdiLayer* layer);
    bool BlendValidate(HdiLayer* layer);
    void ResetCompResource();
    /**
     * @brief Attempt device composition for a layer
     * @param layer Target layer
     * @param layerIdx Layer index in main array
     * @param deviceLayers Output list of device-composed layer indices
     * @return true if successfully configured for device composition
     */
    bool TryDeviceComposition(HdiLayer* layer, uint32_t layerIdx,
                            std::vector<uint32_t>& deviceLayers);

    /**
     * @brief Verify if intermediate layers need client composition
     * @param currentIdx Current processing layer index
     * @param layers Full layer list reference
     * @param zOrders Z-order values for all layers
     * @param clientLayers Modifiable set of client-composed layers
     * @param needsRestart Output flag for composition restart requirement
     */
    void CheckIntermediateLayers(uint32_t currentIdx,
                               const std::vector<HdiLayer*>& layers,
                               const std::vector<uint32_t>& zOrders,
                               std::set<uint32_t>& clientLayers,
                               bool& needsRestart);

    /**
     * @brief Validate layer for device composition capability
     * @param layer Layer to validate
     * @return true if suitable for device composition
     */
    bool ValidateLayerForDevice(HdiLayer* layer);
};
} // OHOS
} // HDI
} // DISPLAY

#endif // HDI_DRM_COMPOSITION_H
