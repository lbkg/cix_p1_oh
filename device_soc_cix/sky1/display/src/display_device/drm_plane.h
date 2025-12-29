/*
 * Copyright (c) 2021 Huawei Device Co., Ltd.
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

#ifndef DRM_PLANE_H
#define DRM_PLANE_H
#include <cinttypes>
#include <string>
#include <vector>
#include <xf86drm.h>
#include <xf86drmMode.h>

namespace OHOS {
namespace HDI {
namespace DISPLAY {
enum class DrmPropertyType {
    DRM_PROPERTY_TYPE_INT,
    DRM_PROPERTY_TYPE_ENUM,
    DRM_PROPERTY_TYPE_OBJECT,
    DRM_PROPERTY_TYPE_BLOB,
    DRM_PROPERTY_TYPE_BITMASK,
    DRM_PROPERTY_TYPE_INVALID,
};

const std::string PROP_FBID = "FB_ID";
const std::string PROP_IN_FENCE_FD = "IN_FENCE_FD";
const std::string PROP_CRTC_ID = "CRTC_ID";
const std::string PROP_TYPE = "type";

const std::string PROP_CRTC_X_ID = "CRTC_X";
const std::string PROP_CRTC_Y_ID = "CRTC_Y";
const std::string PROP_CRTC_W_ID = "CRTC_W";
const std::string PROP_CRTC_H_ID = "CRTC_H";

const std::string PROP_SRC_X_ID = "SRC_X";
const std::string PROP_SRC_Y_ID = "SRC_Y";
const std::string PROP_SRC_W_ID = "SRC_W";
const std::string PROP_SRC_H_ID = "SRC_H";

const std::string PROP_ZPOS_ID = "zpos";
const std::string PROP_ROTATION_ID = "rotation";
const std::string PROP_BLEND_ID = "pixel blend mode";
const std::string PROP_ALPHA_ID = "alpha";

const std::string PROP_PLANE_DEGAMMA_LUT_ID = "PLANE_DEGAMMA_LUT";
const std::string PROP_PLANE_DEGAMMA_LUT_SIZE_ID = "PLANE_DEGAMMA_LUT_SIZE";
const std::string PROP_PLANE_GAMMA_LUT_ID = "PLANE_GAMMA_LUT";
const std::string PROP_PLANE_GAMMA_LUT_SIZE_ID = "PLANE_GAMMA_LUT_SIZE";
const std::string PROP_PLANE_CTM_ID = "PLANE_CTM";
const std::string PROP_PLANE_CTM_EXT_ID = "PLANE_CTM_EXT";
const std::string PROP_COLOR_ENCODING_ID = "COLOR_ENCODING";
const std::string PROP_COLOR_RANGE_ID = "COLOR_RANGE";
const std::string PROP_LAYER_SPLIT_ID = "LAYER_SPLIT";


class DrmDevice;

class DrmPlane {
public:
    explicit DrmPlane(drmModePlane &p);
    virtual ~DrmPlane();
    int32_t Init(DrmDevice &drmDevice);
    int GetCrtcProp(DrmDevice &drmDevice);
    int GetSrcProp(DrmDevice &drmDevice);
    uint32_t GetId() const
    {
        return mId;
    }
    uint32_t GetPropFbId() const
    {
        return mPropFbId;
    }
    uint32_t GetPropCrtc_xId() const
    {
        return mPropCrtc_xId;
    }
    uint32_t GetPropCrtc_yId() const
    {
        return mPropCrtc_yId;
    }
    uint32_t GetPropCrtc_wId() const
    {
        return mPropCrtc_wId;
    }
    uint32_t GetPropCrtc_hId() const
    {
        return mPropCrtc_hId;
    }
    uint32_t GetPropSrc_xId() const
    {
        return mPropSrc_xId;
    }
    uint32_t GetPropSrc_yId() const
    {
        return mPropSrc_yId;
    }
    uint32_t GetPropSrc_wId() const
    {
        return mPropSrc_wId;
    }
    uint32_t GetPropSrc_hId() const
    {
        return mPropSrc_hId;
    }
    uint32_t GetPropZposId() const
    {
        return mPropZposId;
    }
    uint32_t GetPropFenceInId() const
    {
        return mPropFenceInId;
    }
    uint32_t GetPropCrtcId() const
    {
        return mPropCrtcId;
    }
    uint32_t GetPossibleCrtcs() const
    {
        return mPossibleCrtcs;
    }
    uint32_t GetType() const
    {
        return mType;
    }
    void BindToPipe(uint32_t pipe)
    {
        mPipe = pipe;
    }
    void UnBindPipe()
    {
        mPipe = 0;
    }
    bool IsIdle() const
    {
        return (mPipe == 0);
    }
    uint32_t GetCrtcId()
    {
        return mCrtcId;
    }
    uint32_t GetPipe()
    {
        return mPipe;
    }
    std::string GetName()
    {
        return mName;
    }
    int GetDrmFd()
    {
        return mDrmFd;
    }
    const std::vector<uint32_t>& GetSupportFormats()
    {
        return mFormats;
    }
    bool isSimpleLayer()
    {
        return mSimpleOverlay;
    }
    uint32_t getScalerMask()
    {
        return mScalerMask;
    }
    void setScalerMask(uint32_t mask)
    {
        mScalerMask = mask;
    }
    void setMaster(bool master)
    {
        mMaster = master;
    }
    bool IsMasterPipe()
    {
        return mMaster;
    }
    void SetSplitState(bool split)
    {
        mSplit = split;
    }
    bool GetSplitState()
    {
        return mSplit;
    }
    std::shared_ptr<DrmPlane> GetSplitPlane()
    {
        return mSplitPlane;
    }
    void SetSplitPlane(std::shared_ptr<DrmPlane> splitPlane)
    {
        mSplitPlane = splitPlane;
    }
    void setIndex(int index)
    {
        mIndex = index;
    }
    int GetIndex()
    {
        return mIndex;
    }
    uint32_t GetZorder()
    {
        return mZorder;
    }
    void SetZorder(uint32_t z)
    {
        mZorder = z;
    }
    bool FormatValidate(int32_t format);
    static bool isYUVFormat(uint32_t format);
public:
    uint32_t GetPropRotationId() const { return mPropRotationId; }
    uint32_t GetPropBlendId() const { return mPropBlendId; }
    uint32_t GetPropAlphaId() const { return mPropAlphaId; }
    uint32_t GetPropDegammaLutId() const { return mPropDegammaLutId; }
    uint32_t GetPropDegammaLutSizeId() const { return mPropDegammaLutSizeId; }
    uint32_t GetPropGammaLutId() const { return mPropGammaLutId; }
    uint32_t GetPropGammaLutSizeId() const { return mPropGammaLutSizeId; }
    uint32_t GetPropCtmId() const { return mPropCtmId; }
    uint32_t GetPropCtmExtId() const { return mPropCtmExtId; }
    uint32_t GetPropColorEncodingId() const { return mPropColorEncodingId; }
    uint32_t GetPropColorRangeId() const { return mPropColorRangeId; }
    uint32_t GetPropLayerSplitId() const { return mPropLayerSplitId; }
private:
    uint32_t mId = 0;
    uint32_t mIndex = 0;
    uint32_t mPossibleCrtcs = 0;
    uint32_t mCrtcId = 0;
    uint32_t mPropFbId = 0;
    uint32_t mPropFenceInId = 0;
    uint32_t mPropCrtcId = 0;
    std::string mName;
    int mDrmFd = -1;

    uint32_t mPropCrtc_xId = 0;
    uint32_t mPropCrtc_yId = 0;
    uint32_t mPropCrtc_wId = 0;
    uint32_t mPropCrtc_hId = 0;

    uint32_t mPropSrc_xId = 0;
    uint32_t mPropSrc_yId = 0;
    uint32_t mPropSrc_wId = 0;
    uint32_t mPropSrc_hId = 0;

    uint32_t mPropZposId = 0;

    uint32_t mPropRotationId = 0;
    uint32_t mPropBlendId = 0;
    uint32_t mPropAlphaId = 0;

    uint32_t mPropDegammaLutId = 0;
    uint32_t mPropDegammaLutSizeId = 0;
    uint32_t mPropGammaLutId = 0;
    uint32_t mPropGammaLutSizeId = 0;
    uint32_t mPropCtmId = 0;
    uint32_t mPropCtmExtId = 0;
    uint32_t mPropColorEncodingId = 0;
    uint32_t mPropColorRangeId = 0;
    uint32_t mPropLayerSplitId = 0;

    uint32_t mPipe = 0;
    uint32_t mType = 0;
    std::vector<uint32_t> mFormats;
private:
    bool mSimpleOverlay = true;
    //bool mRgb2Rgb = false;
    uint32_t mScalerMask = 0;
    bool mMaster = true;
    bool mSplit = false;
    std::shared_ptr<DrmPlane> mSplitPlane;
    uint32_t mZorder;
};
} // namespace OHOS
} // namespace HDI
} // namespace DISPLAY

#endif // DRM_PLANE_H
