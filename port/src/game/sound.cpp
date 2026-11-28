// sound.m: CSfx (18 effects) and CBgm (7 music slots) on top of the binary's (modified) SoundEngine.
#include "game/CBgm.h"
#include "game/CSfx.h"

// [[[NSBundle mainBundle] pathForResource:name ofType:@"caf"] UTF8String]
static std::string cafPath(const char* name) { return NSBundle_pathForResource(name, "caf"); }

// ================================================================ CSfx

// -[CSfx init]  0xe2d8
CSfx* CSfx::init()
{
    setup();
    return this;
}

// -[CSfx setup]  0xe310
void CSfx::setup()
{
    SoundEngine_LoadEffect(cafPath("nc_SE_start").c_str(), &mIdx[0]);
    SoundEngine_LoadEffect(cafPath("nc_SE_quit").c_str(), &mIdx[1]);
    SoundEngine_LoadEffect(cafPath("nc_SE_kettei").c_str(), &mIdx[2]);
    SoundEngine_LoadEffect(cafPath("nc_SE_OKhit").c_str(), &mIdx[3]);
    SoundEngine_LoadEffect(cafPath("nc_SE_NGhit").c_str(), &mIdx[4]);
    SoundEngine_LoadEffect(cafPath("nc_SE_levelup2").c_str(), &mIdx[5]);
    SoundEngine_LoadEffect(cafPath("nc_SE_levelup_nomiss").c_str(), &mIdx[6]);
    SoundEngine_LoadEffect(cafPath("nc_SE_lifeup").c_str(), &mIdx[7]);
    SoundEngine_LoadEffect(cafPath("nc_SE_gameover").c_str(), &mIdx[10]);
    SoundEngine_LoadEffect(cafPath("nc_SE_hiyokorocket2").c_str(), &mIdx[9]);
    SoundEngine_LoadEffect(cafPath("nc_SE_touch2").c_str(), &mIdx[11]);
    SoundEngine_LoadEffect(cafPath("nc_SE_spin_NW").c_str(), &mIdx[12]);
    SoundEngine_LoadEffect(cafPath("nc_SE_spin_NE_2").c_str(), &mIdx[13]);
    SoundEngine_LoadEffect(cafPath("nc_SE_spin_SE_2").c_str(), &mIdx[14]);
    SoundEngine_LoadEffect(cafPath("nc_SE_spin_SW").c_str(), &mIdx[15]);
    SoundEngine_LoadEffect(cafPath("nc_SE_pinchinout").c_str(), &mIdx[16]);
    SoundEngine_LoadEffect(cafPath("nc_SE_text2").c_str(), &mIdx[17]);
    SoundEngine_LoadLoopingEffect(cafPath("nc_SE_almostdead(short)").c_str(), nullptr, nullptr, &mIdx[8]);
}

// -[CSfx dealloc]  0xe598
void CSfx::dealloc()
{
    for (int i = 0; i != 18; i++) SoundEngine_UnloadEffect(mIdx[i]);
}

// -[CSfx play:]  0xe5e4
int CSfx::play(int a1)
{
    return SoundEngine_StartEffect(mIdx[a1]);
}

// -[CSfx play:volume:]  0xe5fc
int CSfx::play_volume(int a1, float a2)
{
    SoundEngine_SetEffectLevel(mIdx[a1], a2);
    return play(a1);
}

// -[CSfx play:position:]  0xe62c
int CSfx::play_position(int a1, Vec3 a2)
{
    SoundEngine_SetEffectPosition(mIdx[a1], a2.x, a2.y, a2.z);
    return play(a1);
}

// -[CSfx play:position:volume:]  0xe668
int CSfx::play_position_volume(int a1, Vec3 a2, float a3)
{
    SoundEngine_SetEffectPosition(mIdx[a1], a2.x, a2.y, a2.z);
    SoundEngine_SetEffectLevel(mIdx[a1], a3);
    return play(a1);
}

// -[CSfx stop:]  0xe6b8
int CSfx::stop(int a1)
{
    return SoundEngine_StopEffect(mIdx[a1], 1);
}

// -[CSfx stop::]  0xe6d4
int CSfx::stop(int a1, uint8_t a2)
{
    return SoundEngine_StopEffect(mIdx[a1], a2);
}

// -[CSfx pause]  0xe6f0
void CSfx::pause()
{
    for (int i = 0; i != 18; i++) SoundEngine_UnloadEffect(mIdx[i]);
    SoundEngine_TeardownOpenAL();
}

// -[CSfx resume]  0xe714
void CSfx::resume()
{
    SoundEngine_InitializeOpenAL(44100.0f);
    setup();
}

// -[CSfx isPlaying:]  0xe734
int CSfx::isPlaying(int a1)
{
    return SoundEngine_IsPlayingEffect(mIdx[a1]);
}

// ================================================================ CBgm

// -[CBgm init]  0xe74c
CBgm* CBgm::init()
{
    std::string names[7] = {
        cafPath("nc_title_fine"),   cafPath("nc_count(short)"), cafPath("bgm_gameover"),
        cafPath("nc_BGM_Track1_n"), cafPath("nc_BGM_Track2_n"), cafPath("nc_BGM_Track3_n"),
        cafPath("nc_BGM_Track4_n"),
    };
    for (int i = 0; i != 7; i++) {
        const char* s = names[i].c_str();
        mNames[i] = (char*)malloc(::strlen(s) + 1);
        strcpy(mNames[i], s);
    }
    load();
    unload();
    return this;
}

// -[CBgm dealloc]  0xe8d0
void CBgm::dealloc()
{
    for (int i = 0; i != 7; i++) free(mNames[i]);
    unload();  // (after the free: unload: only uses the track index)
}

// -[CBgm load]  0xe928
void CBgm::load()
{
    for (int i = 0; i != 7; i++) load(i);
}

// -[CBgm unload]  0xe948
void CBgm::unload()
{
    for (int i = 0; i != 7; i++) unload(i);
}

// -[CBgm load:]  0xe968
int CBgm::load(int a1)
{
    return SoundEngine_LoadBackgroundMusicTrack(mNames[a1], a1, 0, 0);
}

// -[CBgm unload:]  0xe988
int CBgm::unload(int a1)
{
    return SoundEngine_UnloadBackgroundMusicTrack(a1);
}

// -[CBgm play:]  0xe994
int CBgm::play(int a1)
{
    load(a1);
    return SoundEngine_StartBackgroundMusic(a1);
}

// -[CBgm play:volume:]  0xe9b0
int CBgm::play_volume(int a1, float a2)
{
    load(a1);
    setVolume_volume(a1, a2);
    return SoundEngine_StartBackgroundMusic(a1);
}

// -[CBgm stop:]  0xe9e0
int CBgm::stop(int a1)
{
    return unload(a1);
}

// -[CBgm pause:]  0xe9f4
int CBgm::pause(int a1)
{
    return SoundEngine_PauseBackgroundMusic(a1);
}

// -[CBgm resume:]  0xea00
int CBgm::resume(int a1)
{
    return SoundEngine_ResumeBackgroundMusic(a1);
}

// -[CBgm setVolume:volume:]  0xea0c
int CBgm::setVolume_volume(int a1, float a2)
{
    return SoundEngine_SetBackgroundMusicVolume(a1, a2);
}
