/*
 * Copyright (c) 2022 Huawei Device Co., Ltd.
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

#include "alsa_snd_render.h"
#include "common.h"

#define HDF_LOG_TAG HDF_AUDIO_HAL_RENDER

typedef struct _RENDER_DATA_ {
    struct AlsaMixerCtlElement ctrlLeftVolume;
    struct AlsaMixerCtlElement ctrlRightVolume;
    long tempVolume;
}RenderData;

static bool isRenderStart = false;

static int32_t RenderInitImpl(struct AlsaRender *renderIns)
{
    AUDIO_FUNC_LOGE("RenderInitImpl");
    if (renderIns->priData != NULL) {
        return HDF_SUCCESS;
    }
    CHECK_NULL_PTR_RETURN_DEFAULT(renderIns);

    RenderData *priData = (RenderData *)OsalMemCalloc(sizeof(RenderData));
    if (priData == NULL) {
        AUDIO_FUNC_LOGE("Failed to allocate memory!");
        return HDF_FAILURE;
    }

    SndElementItemInit(&priData->ctrlLeftVolume);
    SndElementItemInit(&priData->ctrlRightVolume);
    priData->ctrlLeftVolume.numid = SND_NUMID_MASTER_PLAYBACK_VOLUME;
    priData->ctrlLeftVolume.name = SND_ELEM_MASTER_PLAYBACK_VOLUME;
    priData->ctrlRightVolume.numid = SND_NUMID_MASTER_PLAYBACK_VOLUME;
    priData->ctrlRightVolume.name = SND_ELEM_MASTER_PLAYBACK_VOLUME;
    RenderSetPriData(renderIns, (RenderPriData)priData);

    return HDF_SUCCESS;
}

static int32_t RenderSelectSceneImpl(struct AlsaRender *renderIns, enum AudioPortPin descPins,
                                     const struct PathDeviceInfo *deviceInfo)
{
    renderIns->descPins = descPins;
    return HDF_SUCCESS;
}

static int32_t RenderGetVolThresholdImpl(struct AlsaRender *renderIns, long *volMin, long *volMax)
{
    int32_t ret;
    long _volMin = 0;
    long _volMax = 0;
    struct AlsaSoundCard *cardIns = (struct AlsaSoundCard *)renderIns;
    RenderData *priData = RenderGetPriData(renderIns);
    CHECK_NULL_PTR_RETURN_DEFAULT(cardIns);
    CHECK_NULL_PTR_RETURN_DEFAULT(priData);

    ret = SndElementReadRange(cardIns, &priData->ctrlLeftVolume, &_volMin, &_volMax);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("SndElementReadRange fail!");
        *volMin = 0;
        *volMax = 100;
        return HDF_SUCCESS;
    }
    *volMin = _volMin;
    *volMax = _volMax;
    
    return HDF_SUCCESS;
}

static int32_t RenderGetVolumeImpl(struct AlsaRender *renderIns, long *volume)
{
    int32_t ret;
    long volLeft = 0;
    long volRight = 0;
    struct AlsaSoundCard *cardIns = (struct AlsaSoundCard *)renderIns;
    RenderData *priData = RenderGetPriData(renderIns);
    CHECK_NULL_PTR_RETURN_DEFAULT(cardIns);
    CHECK_NULL_PTR_RETURN_DEFAULT(priData);

    ret = SndElementReadInt(cardIns, &priData->ctrlLeftVolume, &volLeft);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Read left volume fail!");
        *volume = 50;
        return HDF_SUCCESS;
    }
    ret = SndElementReadInt(cardIns, &priData->ctrlRightVolume, &volRight);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Read right volume fail!");
        *volume = 50;
        return HDF_SUCCESS;
    }
    *volume = (volLeft + volRight) >> 1;

    return HDF_SUCCESS;
}

static int32_t RenderSetVolumeImpl(struct AlsaRender *renderIns, long volume)
{
    int32_t ret;
    struct AlsaSoundCard *cardIns = (struct AlsaSoundCard *)renderIns;
    RenderData *priData = RenderGetPriData(renderIns);
    CHECK_NULL_PTR_RETURN_DEFAULT(cardIns);
    CHECK_NULL_PTR_RETURN_DEFAULT(priData);

    ret = SndElementWriteInt(cardIns, &priData->ctrlLeftVolume, volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Write left volume fail!");
        return HDF_SUCCESS;
    }
    ret = SndElementWriteInt(cardIns, &priData->ctrlRightVolume, volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Write right volume fail!");
        return HDF_SUCCESS;
    }
    
    return HDF_SUCCESS;
}

static bool RenderGetMuteImpl(struct AlsaRender *renderIns)
{
    return renderIns->muteState;
}

static int32_t RenderSetMuteImpl(struct AlsaRender *renderIns, bool muteFlag)
{
    int32_t ret;
    long vol, setVol;
    RenderData *priData = RenderGetPriData(renderIns);
    CHECK_NULL_PTR_RETURN_DEFAULT(renderIns);
    CHECK_NULL_PTR_RETURN_DEFAULT(priData);

    ret = renderIns->GetVolume(renderIns, &vol);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("GetVolume failed!");
        return HDF_FAILURE;
    }
    
    if (muteFlag) {
        priData->tempVolume = vol;
        setVol = 0;
    } else {
        setVol = priData->tempVolume;
    }
    
    renderIns->SetVolume(renderIns, setVol);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("SetVolume failed!");
        return HDF_FAILURE;
    }
    renderIns->muteState = muteFlag;
    
    return HDF_SUCCESS;
}

static int32_t RenderStartImpl(struct AlsaRender *renderIns)
{
    AUDIO_FUNC_LOGI("RenderStartImpl %d", renderIns->descPins);
    struct AlsaSoundCard *cardIns = (struct AlsaSoundCard *)renderIns;
    struct AlsaMixerCtlElement elem[6];
    for (int i = 0; i < 6; i++)
    {
        SndElementItemInit(&elem[i]);
    }
    elem[0].numid = SND_NUMID_MASTER_PLAYBACK_SWITCH;
    elem[0].name = SND_ELEM_MASTER_PLAYBACK_SWITCH;
    elem[0].value = "on";
    elem[1].numid = SND_NUMID_MASTER_PLAYBACK_VOLUME;
    elem[1].name = SND_ELEM_MASTER_PLAYBACK_VOLUME;
    elem[1].value = "87";
    elem[2].numid = SND_NUMID_SPEAKER_PLAYBACK_SWITCH;
    elem[2].name = SND_ELEM_SPEAKER_PLAYBACK_SWITCH;
    elem[2].value = "on,on";
    elem[3].numid = SND_NUMID_SPEAKER_PLAYBACK_VOLUME;
    elem[3].name = SND_ELEM_SPEAKER_PLAYBACK_VOLUME;
    elem[3].value = "87,87";
    elem[4].numid = SND_NUMID_HEADPHONE_PLAYBACK_SWITCH;
    elem[4].name = SND_ELEM_HEADPHONE_PLAYBACK_SWITCH;
    elem[4].value = "on,on";
    elem[5].numid = SND_NUMID_HEADPHONE_PLAYBACK_VOLUME;
    elem[5].name = SND_ELEM_HEADPHONE_PLAYBACK_VOLUME;
    elem[5].value = "87,87";

    SndElementGroupWrite(cardIns, elem, 6);

    isRenderStart = true;
    return HDF_SUCCESS;
}

static int32_t RenderStopImpl(struct AlsaRender *renderIns)
{
    CHECK_NULL_PTR_RETURN_DEFAULT(renderIns);
    isRenderStart = false;
    CHECK_NULL_PTR_RETURN_DEFAULT(renderIns->soundCard.pcmHandle);

    struct AlsaSoundCard *cardIns = (struct AlsaSoundCard *)renderIns;
    struct AlsaMixerCtlElement elem[6];
    for (int i = 0; i < 6; i++)
    {
        SndElementItemInit(&elem[i]);
    }
    elem[0].numid = SND_NUMID_MASTER_PLAYBACK_SWITCH;
    elem[0].name = SND_ELEM_MASTER_PLAYBACK_SWITCH;
    elem[0].value = "off";
    elem[1].numid = SND_NUMID_MASTER_PLAYBACK_VOLUME;
    elem[1].name = SND_ELEM_MASTER_PLAYBACK_VOLUME;
    elem[1].value = "0";
    elem[2].numid = SND_NUMID_SPEAKER_PLAYBACK_SWITCH;
    elem[2].name = SND_ELEM_SPEAKER_PLAYBACK_SWITCH;
    elem[2].value = "off,off";
    elem[3].numid = SND_NUMID_SPEAKER_PLAYBACK_VOLUME;
    elem[3].name = SND_ELEM_SPEAKER_PLAYBACK_VOLUME;
    elem[3].value = "0,0";
    elem[4].numid = SND_NUMID_HEADPHONE_PLAYBACK_SWITCH;
    elem[4].name = SND_ELEM_HEADPHONE_PLAYBACK_SWITCH;
    elem[4].value = "off,off";
    elem[5].numid = SND_NUMID_HEADPHONE_PLAYBACK_VOLUME;
    elem[5].name = SND_ELEM_HEADPHONE_PLAYBACK_VOLUME;
    elem[5].value = "0,0";

    SndElementGroupWrite(cardIns, elem, 6);

    snd_pcm_drain(renderIns->soundCard.pcmHandle);
    return HDF_SUCCESS;
}

static int32_t RenderGetGainThresholdImpl(struct AlsaRender *renderIns, float *gainMin, float *gainMax)
{
    AUDIO_FUNC_LOGI("Not support gain operation");
    return HDF_SUCCESS;
}

static int32_t RenderGetGainImpl(struct AlsaRender *renderIns, float *volume)
{
    AUDIO_FUNC_LOGI("Not support gain operation");
    return HDF_SUCCESS;
}

static int32_t RenderSetGainImpl(struct AlsaRender *renderIns, float volume)
{
    AUDIO_FUNC_LOGI("Not support gain operation");
    return HDF_SUCCESS;
}

static int32_t RenderGetChannelModeImpl(struct AlsaRender *renderIns, enum AudioChannelMode *mode)
{
    return HDF_SUCCESS;
}

static int32_t RenderSetChannelModeImpl(struct AlsaRender *renderIns, enum AudioChannelMode mode)
{
    return HDF_SUCCESS;
}

int32_t RenderOverrideFunc(struct AlsaRender *renderIns)
{
    struct AlsaSoundCard *cardIns = (struct AlsaSoundCard *)renderIns;

    if (cardIns->cardType == SND_CARD_PRIMARY) {
        renderIns->Init = RenderInitImpl;
        renderIns->SelectScene = RenderSelectSceneImpl;
        renderIns->Start = RenderStartImpl;
        renderIns->Stop = RenderStopImpl;
        renderIns->GetVolThreshold = RenderGetVolThresholdImpl;
        renderIns->GetVolume = RenderGetVolumeImpl;
        renderIns->SetVolume = RenderSetVolumeImpl;
        renderIns->GetGainThreshold = RenderGetGainThresholdImpl;
        renderIns->GetGain = RenderGetGainImpl;
        renderIns->SetGain = RenderSetGainImpl;
        renderIns->GetMute = RenderGetMuteImpl;
        renderIns->SetMute = RenderSetMuteImpl;
        renderIns->GetChannelMode = RenderGetChannelModeImpl;
        renderIns->SetChannelMode = RenderSetChannelModeImpl;
    }

    return HDF_SUCCESS;
}
