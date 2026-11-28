// Minimal stand-ins for the iPhone OS 2.0 APIs that Newtonica's game code uses.
// The game classes (src/game) are ported 1:1 from the original Objective-C; everything they call
// on the system side is declared here and implemented in src/ios + src/platform.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "ios/gles1.h"

#ifndef _WIN32
typedef signed char BOOL;  // (on Windows, windows.h already defines BOOL as int)
#endif
#define YES ((BOOL)1)
#define NO ((BOOL)0)
typedef int32_t OSStatus;
typedef uint32_t UInt32;
typedef float Float32;
typedef unsigned char Boolean;
typedef void* Class;
typedef const char* SEL;

struct CGPoint { float x, y; };
struct CGSize { float width, height; };
struct CGRect { CGPoint origin; CGSize size; };
inline CGPoint CGPointMake(float x, float y) { return CGPoint{x, y}; }
inline CGSize CGSizeMake(float w, float h) { return CGSize{w, h}; }
inline CGRect CGRectMake(float x, float y, float w, float h) { return CGRect{{x, y}, {w, h}}; }

// The binary's anonymous structs {x,y,z} / {r,g,b,a}
struct Vec3 { float x, y, z; };
struct Color4f { float r, g, b, a; };
struct Color4ub { uint8_t r, g, b, a; };

// ---------------------------------------------------------------- NSObject
// Reference counted like ObjC (alloc/init -> 1, retain/release). dealloc() releases the ivars,
// then release() deletes the object (that replaces [super dealloc]).
class NSObject {
public:
    int retainCount_ = 1;
    virtual ~NSObject() {}
    virtual void dealloc() {}
    NSObject* init() { return this; }  // -[NSObject init] (classes that override it hide this)
    NSObject* retain() { retainCount_++; return this; }
    void release() {
        if (--retainCount_ == 0) {
            dealloc();
            delete this;
        }
    }
};
// [obj release] with ObjC nil semantics
template <class T> inline void objc_release(T* o) { if (o) o->release(); }

// ---------------------------------------------------------------- UIKit stand-ins
class EAGLView;  // opaque: the platform layer plays the role of the view

// One finger. Objects stay alive (same pointer) from touchesBegan to touchesEnded/Cancelled, like
// UIKit, so the game can keep UITouch* in mTouches and compare pointers.
class UITouch : public NSObject {
public:
    CGPoint loc{0, 0}, prev{0, 0};
    int phase = 0;  // 0 began, 1 moved, 2 stationary, 3 ended, 4 cancelled
    int tapCount = 1;
    CGPoint locationInView(NSObject* view = nullptr) const { (void)view; return loc; }
    CGPoint previousLocationInView(NSObject* view = nullptr) const { (void)view; return prev; }
};
// NSSet* touches (and [event allTouches]): fast enumeration order = vector order.
class NSSet : public NSObject {
public:
    std::vector<UITouch*> objects;
    unsigned count() const { return (unsigned)objects.size(); }
    UITouch* anyObject() const { return objects.empty() ? nullptr : objects[0]; }
    std::vector<UITouch*>::const_iterator begin() const { return objects.begin(); }
    std::vector<UITouch*>::const_iterator end() const { return objects.end(); }
};
class UIEvent : public NSObject {
public:
    NSSet* all = nullptr;
    NSSet* allTouches() const { return all; }
};

// [mView layer].bounds: the EAGL layer is the full iPhone screen in points, {0,0,320,480}.
CGRect EAGLView_layerBounds(EAGLView* view);

// ---------------------------------------------------------------- NSTimer
// [NSTimer scheduledTimerWithTimeInterval:t target:obj selector:@selector(foo) userInfo:nil repeats:r]
//   -> NSTimer::scheduledTimerWithTimeInterval(t, [obj]{ obj->foo(); }, r)
// Timers fire from the platform run loop (virtual clock, see platform/RunLoop), in fire-date order,
// interleaved with the 30 Hz display timer exactly like a CFRunLoop. The run loop keeps every timer
// object alive forever, so a stale pointer after -invalidate stays safe to message (isValid == NO).
#include <functional>
class NSTimer : public NSObject {
public:
    double interval = 0, fireDate = 0;
    bool repeats = false, valid = true;
    std::function<void()> fire;
    static NSTimer* scheduledTimerWithTimeInterval(double ti, std::function<void()> fn, bool repeats);
    void invalidate() { valid = false; }
    BOOL isValid() const { return valid ? YES : NO; }
};

// ---------------------------------------------------------------- Texture2D (Apple sample code)
// [[Texture2D alloc] initWithImage:[UIImage imageNamed:@"name.png"]]  ->  Texture2D::initWithImage("name.png")
// Image drawn into a power-of-two premultiplied RGBA8888 buffer, top row first; GL_LINEAR.
class Texture2D : public NSObject {
public:
    unsigned _name = 0;
    CGSize _size{0, 0};
    unsigned _width = 0, _height = 0;
    int _format = 0;
    float _maxS = 0, _maxT = 0;

    static Texture2D* initWithImage(const char* imageName);  // nullptr if the image is missing
    void dealloc() override;
    unsigned name() const { return _name; }
    CGSize contentSize() const { return _size; }
    unsigned pixelsWide() const { return _width; }
    unsigned pixelsHigh() const { return _height; }
    float maxS() const { return _maxS; }
    float maxT() const { return _maxT; }
    void drawAtPoint(CGPoint point);
    void drawInRect(CGRect rect);  // NOTE: this binary's version is centered on rect.origin
    void draw();                   // texcoords only (caller set the vertex pointer)
};

// ---------------------------------------------------------------- SoundEngine.cpp (Apple sample, modified)
// This binary's SoundEngine has MULTIPLE background-music slots indexed by track (an AudioQueue per
// slot; each slot loops its file). Return 1 when the slot/engine is empty, 2 for an unknown effect.
// Effects are OpenAL sources (stereo files, so positions have no audible effect).
// Implemented on SDL3 audio in src/ios/SoundEngine.cpp.
OSStatus SoundEngine_Initialize(Float32 inMixerOutputRate);
OSStatus SoundEngine_Teardown();
OSStatus SoundEngine_InitializeOpenAL(Float32 inMixerOutputRate);  // (re)creates the effect engine: all effects unloaded
OSStatus SoundEngine_TeardownOpenAL();                              // deletes the effect engine and its effects
OSStatus SoundEngine_SetMasterVolume(Float32 inValue);
OSStatus SoundEngine_SetListenerPosition(Float32 inX, Float32 inY, Float32 inZ);
OSStatus SoundEngine_LoadBackgroundMusicTrack(const char* inPath, int track, Boolean inAddToQueue, Boolean inLoadAtOnce);
OSStatus SoundEngine_UnloadBackgroundMusicTrack(int track);
OSStatus SoundEngine_StartBackgroundMusic(int track);   // prime + start (resumes where paused)
OSStatus SoundEngine_PauseBackgroundMusic(int track);
OSStatus SoundEngine_ResumeBackgroundMusic(int track);
OSStatus SoundEngine_SetBackgroundMusicVolume(int track, Float32 inValue);
OSStatus SoundEngine_LoadEffect(const char* inPath, UInt32* outEffectID);
OSStatus SoundEngine_LoadLoopingEffect(const char* inLoopFilePath, const char* inAttackFilePath,
                                       const char* inDecayFilePath, UInt32* outEffectID);
OSStatus SoundEngine_UnloadEffect(UInt32 inEffectID);
OSStatus SoundEngine_StartEffect(UInt32 inEffectID);
OSStatus SoundEngine_StopEffect(UInt32 inEffectID, Boolean inDoDecay);
OSStatus SoundEngine_SetEffectLevel(UInt32 inEffectID, Float32 inValue);
OSStatus SoundEngine_SetEffectPosition(UInt32 inEffectID, Float32 inX, Float32 inY, Float32 inZ);
Boolean SoundEngine_IsPlayingEffect(UInt32 inEffectID);

// ---------------------------------------------------------------- Foundation-ish helpers
// [[NSBundle mainBundle] pathForResource:name ofType:ext] UTF8String  (imported assets dir)
std::string NSBundle_pathForResource(const char* name, const char* ext);
// NSSearchPathForDirectoriesInDomains(NSDocumentDirectory..)[0] stringByAppendingPathComponent:file
std::string NSDocuments_path(const char* file);
// [[NSData dataWithBytes:len:] writeToFile:atomically:YES]
bool NSData_writeToFile(const std::string& path, const void* bytes, size_t len);
// [[NSData alloc] initWithContentsOfFile:] + getBytes:length: (copies min(len, file size));
// returns false when the file does not exist (initWithContentsOfFile returned nil).
bool NSData_readFile(const std::string& path, void* bytes, size_t len);
// [[UIApplication sharedApplication] openURL:[NSURL URLWithString:url]]
void UIApplication_openURL(const char* url);
// exit(0) as called by the game's QUIT button
[[noreturn]] void ios_exit(int code);
void NSLog(const char* fmt, ...);

// libc random()/srandom() exactly as on the device (FreeBSD/Apple algorithm). In lock-step test
// mode (NEWTONICA_RNG=touchhle) the touchHLE xorshift32 implementation is used instead.
long ios_random();
void ios_srandom(unsigned seed);

// ---------------------------------------------------------------- original static data
// Writable copy of the original binary's __const/__data/__bss/__common, addressed by the
// original virtual address (see re/clean/symbols.txt and re/data_tables.txt). Example:
//   static const float* meteoParams = (const float*)NTDATA(0x18fec);
void* NTDATA(uint32_t vmaddr);
