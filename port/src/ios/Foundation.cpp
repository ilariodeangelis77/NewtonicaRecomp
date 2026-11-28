// Foundation / libc / UIKit helpers used by the game (see ios.h), plus the NSTimer run loop.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdarg>

#include "core/FileIO.h"
#include "core/Log.h"
#include "core/MachOData.h"
#include "core/Paths.h"
#include "core/Sha256.h"
#include "ios/ios.h"
#include "ios/platform_paths.h"
#include "ios/runloop.h"

extern const uint32_t kNtConstBase;
extern const uint32_t kNtConstSize;
extern const unsigned char kNtConst[];

namespace ios {
static std::string g_assets, g_docs, g_override;
static int g_randomMode = 0;
bool loadExecutableData(const std::string& exePath);
void setAssetsDir(const std::string& d) {
    g_assets = d.empty() || d.back() == '/' || d.back() == '\\' ? d : d + "/";
    loadExecutableData(g_assets + "newtonica");  // the original data tables (NTDATA)
}
void setDocumentsDir(const std::string& d) { g_docs = d.empty() || d.back() == '/' || d.back() == '\\' ? d : d + "/"; }
void setOverrideDir(const std::string& d) { g_override = d.empty() || d.back() == '/' || d.back() == '\\' ? d : d + "/"; }
const std::string& documentsDir() { return g_docs; }
std::string assetPath(const std::string& file) {
    if (!g_override.empty() && nt::fileExists(g_override + file)) return g_override + file;
    return g_assets + file;
}
void setRandomMode(int mode) { g_randomMode = mode; }
}  // namespace ios

std::string NSBundle_pathForResource(const char* name, const char* ext) {
    return ios::assetPath(std::string(name) + "." + ext);
}
std::string NSDocuments_path(const char* file) { return ios::documentsDir() + file; }

bool NSData_writeToFile(const std::string& path, const void* bytes, size_t len) {
    // atomically:YES -> write a temp file, then rename over the target
    std::string tmp = path + ".tmp";
    FILE* f = nt::fopenU8(tmp, "wb");
    if (!f) return false;
    bool ok = fwrite(bytes, 1, len, f) == len;
    ok = (fclose(f) == 0) && ok;
    if (!ok) return false;
    std::error_code ec;
    std::filesystem::rename(nt::u8p(tmp), nt::u8p(path), ec);
    if (ec) {
        std::filesystem::remove(nt::u8p(path), ec);
        std::filesystem::rename(nt::u8p(tmp), nt::u8p(path), ec);
    }
    return !ec;
}

bool NSData_readFile(const std::string& path, void* bytes, size_t len) {
    std::vector<uint8_t> d;
    if (!nt::readFile(path, d)) return false;
    memcpy(bytes, d.data(), std::min(len, d.size()));
    return true;
}

static bool (*g_openUrlHook)(const char*) = nullptr;
void ios_setOpenURLHook(bool (*fn)(const char*)) { g_openUrlHook = fn; }
void UIApplication_openURL(const char* url) {
    NSLog("openURL %s", url);
    if (g_openUrlHook && g_openUrlHook(url)) return;
    SDL_OpenURL(url);
}

static void (*g_exitHook)(int) = nullptr;
void ios_setExitHook(void (*fn)(int)) { g_exitHook = fn; }
void ios_exit(int code) {
    NSLog("exit(%d)", code);
    if (g_exitHook) g_exitHook(code);
    std::exit(code);
}

void NSLog(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    SDL_Log("newtonica: %s", buf);
}

// ---------------------------------------------------------------- random()
// Apple Libc random.c (FreeBSD): TYPE_3, degree 31, separation 3, Park-Miller seeding.
static uint32_t r_state[31];
static int r_f = 3, r_r = 0;
static uint32_t th_state = 1;  // touchHLE xorshift32 state

static uint32_t good_rand(int32_t x) {
    if (x == 0) x = 123459876;
    int32_t hi = x / 127773, lo = x % 127773;
    x = 16807 * lo - 2836 * hi;
    if (x < 0) x += 0x7fffffff;
    return (uint32_t)x;
}

static long apple_random() {
    r_state[r_f] += r_state[r_r];
    long i = (long)((r_state[r_f] >> 1) & 0x7fffffff);
    if (++r_f >= 31) {
        r_f = 0;
        ++r_r;
    } else if (++r_r >= 31) {
        r_r = 0;
    }
    return i;
}

static void apple_srandom(unsigned x) {
    r_state[0] = (uint32_t)x;
    for (int i = 1; i < 31; i++) r_state[i] = good_rand((int32_t)r_state[i - 1]);
    r_f = 3;
    r_r = 0;
    for (int i = 0; i < 10 * 31; i++) (void)apple_random();
}

static struct RandomInit { RandomInit() { apple_srandom(1); } } s_randomInit;

long ios_random() {
    if (ios::g_randomMode == 1) {
        uint32_t s = th_state ? th_state : 1;
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        th_state = s;
        return (long)(s & 0x7fffffff);
    }
    return apple_random();
}

void ios_srandom(unsigned seed) {
    NSLog("srandom(%u)", seed);
    th_state = seed;
    apple_srandom(seed);
}

// ---------------------------------------------------------------- NTDATA
// The original static data, vm 0x17be0..0x21970: __TEXT,__const (in the source, NtConst.cpp), then
// __DATA read at runtime from the user's own executable (ios::loadExecutableData, called by
// setAssetsDir), then zero-filled __bss/__common. The buffer is allocated on first use with a fixed
// size: game files cache NTDATA() pointers in their static initializers, before the data is loaded,
// and those pointers stay valid when the contents arrive.
static const uint32_t kNtBase = 0x17be0, kNtEnd = 0x21970;
static bool g_ntLoaded = false;
static std::vector<unsigned char>& ntdata() {
    static std::vector<unsigned char> d = [] {
        std::vector<unsigned char> v(kNtEnd - kNtBase, 0);
        memcpy(&v[kNtConstBase - kNtBase], kNtConst, kNtConstSize);
        return v;
    }();
    return d;
}
void* NTDATA(uint32_t vmaddr) {
    if (vmaddr < kNtBase || vmaddr >= kNtEnd) {
        NSLog("NTDATA: address 0x%x out of range", vmaddr);
        SDL_assert(!"NTDATA out of range");
        return nullptr;
    }
    return &ntdata()[vmaddr - kNtBase];
}

namespace ios {
bool loadExecutableData(const std::string& exePath) {
    std::vector<uint8_t> f, seg;
    if (!nt::readFile(exePath, f) || !nt::extractDataSegment(f, seg)) {
        NSLog("game data: cannot read the original executable (%s)", exePath.c_str());
        return false;
    }
    std::string h = nt::Sha256::hexOf(seg.data(), seg.size());
    if (h != nt::kDataSha256) NSLog("game data: unknown version of the executable (data hash differs)");
    memcpy(&ntdata()[nt::kDataVmStart - kNtBase], seg.data(), seg.size());
    g_ntLoaded = true;
    return true;
}
bool executableDataLoaded() { return g_ntLoaded; }
}  // namespace ios

CGRect EAGLView_layerBounds(EAGLView*) { return CGRectMake(0, 0, 320, 480); }

// ---------------------------------------------------------------- NSTimer / run loop
namespace ios {
static std::vector<NSTimer*> g_timers;  // every timer ever created (kept alive, see ios.h)
static double g_now = 0;
double runLoopNow() { return g_now; }

void runTimersUntil(double t) {
    for (;;) {
        NSTimer* next = nullptr;
        for (NSTimer* tm : g_timers)
            if (tm->valid && tm->fireDate <= t && (!next || tm->fireDate < next->fireDate)) next = tm;
        if (!next) break;
        if (next->fireDate > g_now) g_now = next->fireDate;
        if (next->repeats) {
            next->fireDate += next->interval;
            if (next->fireDate <= g_now) {  // missed fires are skipped (CFRunLoop behaviour)
                double n = std::floor((g_now - next->fireDate) / next->interval) + 1;
                next->fireDate += n * next->interval;
            }
        } else {
            next->valid = false;
        }
        next->fire();
    }
    if (t > g_now) g_now = t;
}

double nextTimerFireDate() {
    double best = 1e300;
    for (NSTimer* tm : g_timers)
        if (tm->valid && tm->fireDate < best) best = tm->fireDate;
    return best;
}
}  // namespace ios

NSTimer* NSTimer::scheduledTimerWithTimeInterval(double ti, std::function<void()> fn, bool repeats) {
    NSTimer* t = new NSTimer();
    if (ti <= 0) ti = 0.0001;  // NSTimer clamps non-positive intervals to 0.1 ms
    t->interval = ti;
    t->fireDate = ios::g_now + ti;
    t->repeats = repeats;
    t->fire = std::move(fn);
    ios::g_timers.push_back(t);
    return t;
}
