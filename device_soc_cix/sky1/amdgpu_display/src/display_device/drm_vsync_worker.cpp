/*
 * Copyright (c) 2024 Phytium Technology Co., Ltd.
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

#include "drm_vsync_worker.h"
#include <chrono>
#include "phytium_display_log.h"
#include "drm_device.h"

namespace OHOS {
namespace HDI {
namespace DISPLAY {
DrmVsyncWorker::DrmVsyncWorker() {}

int32_t DrmVsyncWorker::Init(int fd)
{
    DISPLAY_CHK_RETURN((fd < 0), DISPLAY_FAILURE, DISPLAY_LOGE("the fd is invalid"));
    mDrmFd = fd;
    DISPLAY_LOGD("the drm fd is %{public}d", fd);
    mThread = std::make_unique<std::thread>([this]() { WorkThread(); });
    DISPLAY_CHK_RETURN((mThread == nullptr), DISPLAY_FAILURE, DISPLAY_LOGE("can not create thread"));
    mRunning = true;
    return DISPLAY_SUCCESS;
}

DrmVsyncWorker &DrmVsyncWorker::GetInstance()
{
    static DrmVsyncWorker instance;
    static std::once_flag once;
    std::call_once(once, [&]() {
        int ret = instance.Init(DrmDevice::GetDrmFd());
        if (ret != DISPLAY_SUCCESS) {
            DISPLAY_LOGE("Vsync Worker Init failed");
        }
    });
    return instance;
}

DrmVsyncWorker::~DrmVsyncWorker()
{
    DISPLAY_LOGD();
    {
        std::lock_guard<std::mutex> lg(mMutex);
        mRunning = false;
    }
    DISPLAY_LOGD();
    mCondition.notify_one();
    if (mThread != nullptr) {
        mThread->join();
    }
    DISPLAY_LOGD();
}

bool DrmVsyncWorker::WaitSignalAndCheckRuning()
{
    std::unique_lock<std::mutex> ul(mMutex);
    mCondition.wait(ul, [this]() { return (mEnable || !mRunning); });
    return mRunning;
}

uint32_t DrmVsyncWorker::GetVBlankPipe()
{
    auto drmDeviceInstance = DrmDevice::Create();
     uint32_t crtcPipe = PIPE_INVALID_ID;
    if (drmDeviceInstance == nullptr) {
        DISPLAY_LOGE("Failed to create DrmDevice instance");
        return 0;
    }

    const auto& connectors = drmDeviceInstance->GetConnectors();
    for (const auto& connectorPair : connectors) {
        auto connector = connectorPair.second;
        uint32_t id = connector->GetId();
        bool isConnected = connector->IsConnected();
        if(isConnected)
        {
          /* TODO: Currently, vblank is based on the signal displayed on the first detected connection, that is, it only supports mirroring.
           * The logic needs to be modified in the future to adjust for different refresh rates to provide the most accurate vblank signal
           */
          crtcPipe = connector->GetCrtcPipe();
          DISPLAY_LOGD("Connector ID: %{public}u, Connected: %{public}d, CRTC "
                       "Pipe: %{public}u",
                       id, isConnected, crtcPipe);
          break;
        }
    }
    return crtcPipe;
}

uint64_t DrmVsyncWorker::WaitNextVBlank(unsigned int &sq)
{
    constexpr uint64_t SEC_TO_NSEC = 1000 * 1000 * 1000;
    constexpr uint64_t USEC_TO_NSEC = 1000;
    constexpr uint64_t FRAME_INTERVAL_60HZ_NS = 16666667;

    uint64_t timestamp = 0;
    uint32_t index = GetVBlankPipe();
    uint32_t high_crtc = (index << DRM_VBLANK_HIGH_CRTC_SHIFT);
    drmVBlank vblank = {
        .request = {
            .type = (drmVBlankSeqType)( DRM_VBLANK_RELATIVE | (high_crtc & DRM_VBLANK_HIGH_CRTC_MASK)),
            .sequence = 1,
            .signal = 0,
        }
    };
    int ret = drmWaitVBlank(mDrmFd, &vblank);
    if (ret == 0) {
        sq = vblank.reply.sequence;
        timestamp = static_cast<uint64_t>(vblank.reply.tval_sec * SEC_TO_NSEC + vblank.reply.tval_usec * USEC_TO_NSEC);
        DISPLAY_LOGD("Hardware VBlank timestamp: %{public}lu", timestamp);
        return timestamp;
    } else {
        static unsigned int softwareSeq = 0;
        struct timespec req = {0, FRAME_INTERVAL_60HZ_NS};
        struct timespec rem = {0, 0};
        nanosleep(&req, &rem);
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        timestamp = static_cast<uint64_t>(now.tv_sec * SEC_TO_NSEC + now.tv_nsec);
        sq = ++softwareSeq;
        DISPLAY_LOGD("Software simulated timestamp: %{public}lu, sequence: %{public}u", timestamp, sq);
        return timestamp;
    }
}


void DrmVsyncWorker::EnableVsync(bool enable)
{
    DISPLAY_LOGD();
    {
        std::lock_guard<std::mutex> lg(mMutex);
        mEnable = enable;
    }
    mCondition.notify_one();
}

void DrmVsyncWorker::WorkThread()
{
    DISPLAY_LOGD();
    unsigned int seq = 0;
    while (WaitSignalAndCheckRuning()) {
        // wait the vblank
        uint64_t time = WaitNextVBlank(seq);
        if (mCallBack != nullptr) {
            mCallBack->Vsync(seq, time);
        } else {
            DISPLAY_LOGE("the callbac is nullptr");
        }
    }
}

void DrmVsyncWorker::ReqesterVBlankCb(const std::shared_ptr<VsyncCallBack> &cb)
{
    DISPLAY_LOGD();
    DISPLAY_CHK_RETURN_NOT_VALUE((cb == nullptr), DISPLAY_LOGE("the VBlankCallback is nullptr "));
    mCallBack = cb;
}
} // namespace OHOS
} // namespace HDI
} // namespace DISPLAY
