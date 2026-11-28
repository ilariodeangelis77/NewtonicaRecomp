// PC-side controls of the SoundEngine replacement (not part of the original API).
#pragma once
bool SoundEngineExt_open(const char* deviceName);  // nullptr/"default" = default device
void SoundEngineExt_close();
void SoundEngineExt_setUserVolumes(float master, float music, float sfx);
void SoundEngineExt_setMuted(bool muted);
