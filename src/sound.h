// sound.h - 音效系统（程序合成 WAV，完全离线）
#pragma once

void sfxInit();                    // 启动时生成所有音效文件
void sfx(const char* name);        // 异步播放（name 见 sound.cpp）
void sfxSetVolume(float v);        // 0~1，重新生成文件
void sfxShutdown();