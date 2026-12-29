#include "game/compass_tip.h"
#include "game/menu_return.h"
#include "game/portraits.h"
#include "game/save_picture.h"
#include "game/frame_hooks.h"
#include "game/background_pause.h"
#include "game/freeze_watch.h"
#include "game/build.h"
#include "game/controller.h"
#include "game/d3d_stats.h"
#include "game/discord_presence.h"
#include "game/effects_bar.h"
#include "game/ground_items.h"
#include "game/item_sounds.h"
#include "game/trade.h"
#include "game/hero_sets.h"
#include "game/device_proxy.h"
#include "game/focus.h"
#include "game/gpu_skin.h"
#include "game/ground_mesh.h"
#include "game/granny_async.h"
#include "game/granny_parallel.h"
#include "game/lobby_select.h"
#include "net/lobby_cancel.h"
#include "game/low_health.h"
#include "game/night_light.h"
#include "game/repeat_art.h"
#include "game/save_check.h"
#include "game/spark_limit.h"
#include "game/rain_snow.h"
#include "game/resolution.h"
#include "game/sacred_addr.h"
#include "game/screenshot.h"
#include "game/text_edit.h"
#include "game/ui_canvas.h"
#include "game/ui_state.h"
#include "game/ui_windows.h"
#include "game/version_label.h"
#include "game/voice_end.h"
#include "game/world_align.h"
#include "config/ddraw.h"
#include "config/debug.h"
#include "config/display.h"
#include "config/render.h"
#include "ddraw9/smaa.h"
#include "log.h"
#include "patch.h"
#include "profiler.h"
#include "sacred/engine.h"
#include "sacred/render.h"
#include "sacred/ui.h"

#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>

namespace
{
    using namespace Sacred;

    // Hooked without EDX: it is a plain fastcall (engine) in the exe.
    using ThreadRunFn = void(__fastcall*)(cEngine* engine);

    decltype(Addr::dxDriver7_init)::Ptr g_origInit = nullptr;
    decltype(Addr::dxDriver7_flip)::Ptr g_origFlip = nullptr;
    decltype(Addr::dxDriver7_lockBack)::Ptr g_origLockBack = nullptr;
    decltype(Addr::cWorldView0_render)::Ptr g_origWorldRender = nullptr;
    decltype(Addr::cUI_Manager_render)::Ptr g_origUiRender = nullptr;
    decltype(Addr::weatherRender)::Ptr g_origWeatherRender = nullptr;
    ThreadRunFn g_origRenderThreadRun = nullptr;
    cEngine* volatile g_engine = nullptr;
    volatile DWORD g_engineThread = 0;
    dxDriver7* volatile g_dxDriver = nullptr;

    // Logs changes of the engine's fade/loading flags and the UI manager's mode (once per frame, on change).
    void logGameState()
    {
        static uint32_t lastEngine = ~0u, lastUi = ~0u;
        cEngine* engine = g_engine;
        const uint32_t engineFlags = engine ? engine->flags & 0xF0000 : 0;
        const cUI_Manager* ui = cUI_Manager::instance();
        const uint32_t uiFlags = ui ? ui->flags & 0x7F : 0;
        if (engineFlags != lastEngine || uiFlags != lastUi)
        {
            lastEngine = engineFlags;
            lastUi = uiFlags;
            LOG("State: engine {}{}{}{} | ui flags {:02x}{}", engineFlags & cEngine::loading ? "loading " : "",
                engineFlags & cEngine::fadeOut ? "fade-out " : "", engineFlags & cEngine::fadeIn ? "fade-in " : "",
                engineFlags & cEngine::black ? "black " : "", uiFlags,
                uiFlags & cUI_Manager::cinematic ? " cinematic" : "");
        }
    }

    // The engine is only valid while its render thread runs: leaving a game for the main menu ends the thread and the
    // game then frees the engine, while the menus go on presenting frames from the main thread (logGameState,
    // Controller and the others ask FrameHooks::engine() every frame). A pointer left behind read freed memory there.
    void __fastcall hookRenderThreadRun(cEngine* engine)
    {
        g_engine = engine;
        g_engineThread = GetCurrentThreadId();
        g_origRenderThreadRun(engine);
        g_engineThread = 0;
        g_engine = nullptr;
    }

    int64_t qpcNow()
    {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        return now.QuadPart;
    }

    // The timer the frame waits sleep on. A high-resolution one (Windows 10 1803+) fires within a fraction of a
    // millisecond whatever the system timer resolution; without it, the system timer is set to its finest interval
    // (usually 0.5 ms) for a plain one.
    HANDLE createFrameTimer()
    {
        if (HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS))
        {
            return timer;
        }
        static const ULONG resolution = [] {
            using QueryFn = LONG(NTAPI*)(PULONG minimum, PULONG maximum, PULONG current);
            using SetFn = LONG(NTAPI*)(ULONG desired, BOOLEAN set, PULONG current);
            const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
            const auto query = reinterpret_cast<QueryFn>(GetProcAddress(ntdll, "NtQueryTimerResolution"));
            const auto set = reinterpret_cast<SetFn>(GetProcAddress(ntdll, "NtSetTimerResolution"));
            ULONG minimum = 0, maximum = 0, current = 0;
            return query && set && query(&minimum, &maximum, &current) == 0 && set(maximum, TRUE, &current) == 0
                ? current : 0ul;
        }();
        LOG("Frame limiter: no high-resolution timer, system timer {}",
            resolution ? std::to_string(resolution / 10) + " us" : std::string("unchanged"));
        return CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    }

    // Waits for the next frame at `fps`, in place of the game's limiter, which spun on Sleep(0) for the whole wait and
    // kept a core busy. Sleeps on the timer in 100 ns units, without a final spin: waking a little off costs less
    // than a busy core. Each frame is due one period after the previous one was due, so the next wait makes up for
    // that and the rate averages out exactly; a late frame doesn't wait, and one more than a period late restarts the
    // cadence from now instead of catching up. Per thread: the menus and the game pace their own loops.
    void paceFrame(int fps)
    {
        static const int64_t freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart; }();
        thread_local const HANDLE timer = createFrameTimer();
        thread_local int64_t due = 0;
        const int64_t period = freq / std::clamp(fps, 1, 1000);
        const int64_t now = qpcNow();
        due = due == 0 ? now : due + period;
        if (now - due > period)
        {
            due = now;
        }
        const int64_t wait = due - now;
        if (wait <= 0)
        {
            return;
        }
        LARGE_INTEGER relative;
        relative.QuadPart = -(wait * 10000000 / freq);
        if (timer && SetWaitableTimer(timer, &relative, 0, nullptr, nullptr, FALSE))
        {
            WaitForSingleObject(timer, INFINITE);
        }
        else
        {
            Sleep(static_cast<DWORD>(wait * 1000 / freq));
        }
    }

    // The game's frame limiter, called by the menus and the game once per frame (both pass 60), replaced by
    // paceFrame: [Display] FpsLimit, and [Display] FpsLimitInactive in the background.
    using LimiterFn = void(__cdecl*)(double unused, uint32_t fps);
    LimiterFn g_origLimiter = nullptr;

    // Set by the limiter hook, cleared by each flip: tells hookFlip whether the frame was paced already.
    thread_local bool t_limiterCalled = false;

    // The limit for this frame: [Display] FpsLimit for the frames the menus and the game present, `passed` (the
    // game's own) for its other loops; [Display] FpsLimitInactive in the background when that is lower.
    int frameLimit(int passed, bool presented)
    {
        int limit = presented ? Config::display.fpsLimit : passed;
        if (Config::display.fpsLimitInactive > 0 && !Focus::foreground() &&
            (limit <= 0 || Config::display.fpsLimitInactive < limit))
        {
            limit = Config::display.fpsLimitInactive;
        }
        return limit;
    }

    // The menus' water steps its waves once per call, which made them as fast as the menu's frame rate: stepped at the
    // rate the original menus ran (~30 fps, Sleep(20) at the default 15.6 ms timer) instead, each step with its share
    // of the time. A long stall catches up a few steps, not all of them.
    decltype(Addr::menuWater_update)::Ptr g_origWaterUpdate = nullptr;

    void __fastcall hookWaterUpdate(void* self, void* edx, float seconds)
    {
        constexpr float kStep = 1.0f / 30.0f;
        static float pending = 0.0f;    // the menu thread's only
        pending = std::min(pending + std::max(seconds, 0.0f), 4.0f * kStep);
        while (pending >= kStep)
        {
            pending -= kStep;
            g_origWaterUpdate(self, edx, kStep);
        }
    }

    void __cdecl hookLimiter(double, uint32_t fps)
    {
        t_limiterCalled = true;
        // The menu loop presents while no engine runs, the engine's render loop in game.
        const bool presented = g_engine == nullptr ||
            reinterpret_cast<uintptr_t>(_ReturnAddress()) == Addr::renderLimiterReturn;
        const int limit = frameLimit(static_cast<uint16_t>(fps), presented);   // the game reads the low word only
        if (limit > 0)
        {
            paceFrame(limit);
        }
    }

    uint32_t __fastcall hookInit(dxDriver7* self, void* edx, void* devices, void* deviceDesc, void* mode)
    {
        const uint32_t ok = g_origInit(self, edx, devices, deviceDesc, mode);
        g_dxDriver = self;
        IDirect3DDevice7*& device = self->device;
        LOG("dxDriver7::init -> {} ({}x{} {}bpp, {}, device {})", ok & 0xFF, self->width, self->height, self->bpp,
            self->windowed == 1 ? "fullscreen" : "windowed", static_cast<void*>(device));
        if ((ok & 0xFF) && device && (Config::debug.d3dStats || Config::render.batch || UiCanvas::enabled()))
        {
            device = DeviceProxy::wrap(device, self->ddraw);
        }
        return ok;
    }

    int __fastcall hookFlip(dxDriver7* self, void* edx)
    {
        // Menus flip from the UI thread, the game world from the engine render thread.
        static DWORD lastThread = 0;
        const DWORD thread = GetCurrentThreadId();
        if (thread != lastThread)
        {
            lastThread = thread;
            LOG("Frames now presented by thread {}", thread);
            D3DStats::setRenderThread(thread);
            if (Config::debug.profiler)
            {
                Profiler::retarget(thread);
            }
        }
        // The menus' own frames that bypassed the game's limiter (a loop that waits some other way) are paced here,
        // so the frame and background limits hold there too.
        if (g_engine == nullptr && !t_limiterCalled)
        {
            if (const int limit = frameLimit(0, true); limit > 0)
            {
                paceFrame(limit);
            }
        }
        t_limiterCalled = false;
        D3DStats::mark(D3DStats::TimerCount);
        Resolution::beforeFlip(self);
        Screenshot::beforeFlip(self);
        int hr;
        {
            D3DStats::Scope s{D3DStats::TFlip};
            hr = g_origFlip(self, edx);
        }
        D3DStats::mark(D3DStats::TOwnAfterFlip);
        // Texture memory the texture manager loaded during this frame.
        if (cTextureManager* textures = cTextureManager::instance())
        {
            static uint32_t lastUsed = 0;
            const uint32_t used = textures->usedBytes;
            if (used > lastUsed)
            {
                D3DStats::count(D3DStats::CTextureKB, (used - lastUsed) >> 10);
            }
            lastUsed = used;
        }
        if (Config::debug.d3dStats)
        {
            D3DStats::onFrame();
        }
        GrannyAsync::onFrame();
        GrannyParallel::onFrame();
        GpuSkin::onFrame();
        Focus::onFrame();
        BackgroundPause::onFrame();
        RepeatArt::onFrame();
        SparkLimit::onFrame();
        FreezeWatch::onFrame();
        Controller::onFrame();
        DiscordPresence::onFrame();
        logGameState();
        if (DeviceProxy* proxy = DeviceProxy::instance())
        {
            proxy->onPresent(thread);
        }
        // Every 5 s, the texture memory in use.
        static DWORD nextTextureLog = GetTickCount() + 5000;
        if (Config::debug.d3dStats && static_cast<int>(GetTickCount() - nextTextureLog) >= 0)
        {
            nextTextureLog = GetTickCount() + 5000;
            if (cTextureManager* textures = cTextureManager::instance())
            {
                LOG("Textures: {} / {} MB loaded | {}", textures->usedBytes >> 20, textures->budgetBytes >> 20,
                    D3DStats::memorySummary());
            }
        }
        D3DStats::mark(D3DStats::TGameBeforeWorld);
        return hr;
    }

    void* __fastcall hookLockBack(dxDriver7* self, void* edx, void* desc)
    {
        D3DStats::count(D3DStats::CLockBack);
        D3DStats::Scope s{D3DStats::TLockBack};
        if (DeviceProxy* proxy = DeviceProxy::instance())
        {
            proxy->syncBatch();     // the CPU must see everything drawn so far
        }
        void* bits = g_origLockBack(self, edx, desc);
        if (bits && reinterpret_cast<uintptr_t>(_ReturnAddress()) == Addr::captureLockBackReturn)
        {
            SavePicture::take(desc);
        }
        // The savegame thumbnail copies desc.dwHeight rows into a 1024x768 buffer: hand it the centered 1024x768.
        if (bits && Resolution::active() && reinterpret_cast<uintptr_t>(_ReturnAddress()) == Addr::captureLockBackReturn)
        {
            auto* d = static_cast<DDSURFACEDESC2*>(desc);
            const int bytesPerPixel = static_cast<int>(d->ddpfPixelFormat.dwRGBBitCount / 8);
            d->lpSurface = static_cast<uint8_t*>(d->lpSurface) + Resolution::centerY() * d->lPitch +
                Resolution::centerX() * bytesPerPixel;
            d->dwWidth = 1024;
            d->dwHeight = 768;
            bits = d->lpSurface;
        }
        return bits;
    }

    // The weather manager keeps the screen size it saw when it was constructed (`+0x14` width, `+0x18` height, floats)
    // and spreads its rain drops over it: built before the display mode reached its final size (a window that was
    // resized afterwards, Wine/Lutris) the rain covered only part of the screen. Keep it at the real size.
    void __fastcall hookWeatherRender(void* self, void* edx, void* device, uint32_t a, uint32_t b, uint32_t c)
    {
        if (dxDriver7* driver = g_dxDriver)
        {
            auto* size = static_cast<float*>(self);
            size[0x14 / 4] = static_cast<float>(driver->width);
            size[0x18 / 4] = static_cast<float>(driver->height);
        }
        auto* weather = static_cast<uint8_t*>(self);
        auto* d3d = static_cast<IDirect3DDevice7*>(device);
        RainSnow::before(weather, d3d);
        g_origWeatherRender(self, edx, device, a, b, c);
        RainSnow::after(weather, d3d, static_cast<int>(a), static_cast<int>(b), std::bit_cast<float>(c));
    }

    bool g_worldDrawn = false;      // the world view was drawn since the last UI render (SMAA)

    void __fastcall hookWorldRender(cWorldView* self, void* edx, IDirect3DDevice7* device)
    {
        D3DStats::mark(D3DStats::TimerCount);
        D3DStats::Scope s{D3DStats::TWorld};
        D3DStats::PassScope pass{D3DStats::PWorld};
        // In game only Z is cleared: the ground covers 1024x768, but anything it leaves uncovered at larger
        // sizes (map edges, extreme zoom) would show old frames.
        if (Resolution::active() && device)
        {
            Resolution::refresh();
            device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF000000, 1.0f, 0);
        }
        NightLight::frame();
        DeviceProxy* proxy = DeviceProxy::instance();
        const int64_t proxyTime = D3DStats::total(D3DStats::TProxy);
        if (proxy && device == proxy)
        {
            proxy->beginBatch();
        }
        // Bilinear sampling bleeds across the edges of the sprite pieces cut from their sheets (a grid of thin lines);
        // the game's FSAA_FILTER option pulls their texture coordinates in against that, so it counts as on then.
        if (Config::render.textureFilter == 2 || (Config::render.textureFilter == 1 && Config::ddraw.d3d9))
        {
            if (Addr::g_gameSettings.address)
            {
                (*Addr::g_gameSettings)[2] = 1;
            }
        }
        WorldAlign::beginFrame(self);
        GroundMesh::beginFrame(self, device);
        g_origWorldRender(self, edx, device);
        if (proxy && device == proxy)
        {
            proxy->endBatch();
            g_worldDrawn = true;
        }
        WorldAlign::endFrame();
        D3DStats::addTime(D3DStats::TWorldProxy, D3DStats::total(D3DStats::TProxy) - proxyTime);
        D3DStats::mark(D3DStats::TGameAfterWorld);
    }

    // SacredBild's own drawing over the game's UI. Sacred Gear's top layer (the mod screens) goes over it: Gear draws
    // that layer near the end of the UI's render and asks for these right before it (SacredBild_UiDrawOverlays);
    // without Gear they are drawn after the UI.
    thread_local cUI_Manager* t_overlaysPending = nullptr;     // the UI frame's manager while they are not drawn yet
    thread_local IDirect3DDevice7* t_overlaysDevice = nullptr;

    void drawOverlays()
    {
        cUI_Manager* self = std::exchange(t_overlaysPending, nullptr);
        if (!self)
        {
            return;
        }
        IDirect3DDevice7* device = t_overlaysDevice;
        VersionLabel::draw(self, device);
        Screenshot::draw(device);
        TextEdit::drawOverlay(device);
        LobbySelect::draw(self, device);
        LobbyCancel::draw(self, device);
        HeroSets::draw(self, device);
        EffectsBar::draw(self, device);
        BackgroundPause::draw(device);
    }

    void __fastcall hookUiRender(cUI_Manager* self, void* edx, IDirect3DDevice7* device)
    {
        D3DStats::mark(D3DStats::TimerCount);
        D3DStats::Scope s{D3DStats::TUi};
        UiWindows::sync();
        UiCanvas::updateCursorFilter();
        SaveCheck::frame();
        // The world view antialiased before the interface goes on top of it.
        if (g_worldDrawn)
        {
            g_worldDrawn = false;
            DeviceProxy* proxy = DeviceProxy::instance();
            if (Config::render.smaa > 0 && proxy && device == proxy)
            {
                DDraw9::Smaa::apply(proxy->real(), static_cast<DDraw9::Smaa::Preset>(Config::render.smaa - 1));
            }
            LowHealth::draw(device);
        }
        // The manager draws a window alone (savegame, options, character, world map): the original screen showed
        // nothing else, so keep the world beside the canvas hidden.
        if (UiCanvas::enabled() && device && UiState::exclusiveWindow())
        {
            const LONG l = std::lround(UiCanvas::left()), t = std::lround(UiCanvas::top());
            const LONG r = std::lround(UiCanvas::right()), b = std::lround(UiCanvas::bottom());
            const LONG w = Resolution::width(), h = Resolution::height();
            D3DRECT bars[4] = {{0, 0, l, h}, {r, 0, w, h}, {l, 0, r, t}, {l, b, r, h}};
            D3DRECT used[4];
            DWORD count = 0;
            for (const D3DRECT& bar : bars)
            {
                if (bar.x2 > bar.x1 && bar.y2 > bar.y1)
                {
                    used[count++] = bar;
                }
            }
            if (count)
            {
                device->Clear(count, used, D3DCLEAR_TARGET, 0xFF000000, 1.0f, 0);
            }
        }
        {
            UiCanvas::Scope ui;
            EffectsBar::requestTooltip(self);
            CompassTip::requestTooltip(self);
            Portraits::requestTooltip(self);
            GroundItems::requestTooltip(self);
            ItemSounds::frame();
            Trade::frame();
            MenuReturn::frame();
            VoiceEnd::frame();
            t_overlaysPending = self;
            t_overlaysDevice = device;
            g_origUiRender(self, edx, device);
            drawOverlays();     // Sacred Gear did not ask for them
        }
        UiWindows::publishDrawn();
        D3DStats::mark(D3DStats::TGameAfterUi);
    }
}

bool FrameHooks::flip()
{
    dxDriver7* dxDriver = g_dxDriver;
    if (!dxDriver)
    {
        return false;
    }
    hookFlip(dxDriver, nullptr);
    return true;
}

dxDriver7* FrameHooks::dxDriver()
{
    return g_dxDriver;
}

cEngine* FrameHooks::engine()
{
    return g_engine;
}

unsigned long FrameHooks::engineThread()
{
    return g_engineThread;
}

void FrameHooks::install()
{
    Patch::hook(g_origInit, Addr::dxDriver7_init, &hookInit, "dxDriver7::init");
    Patch::hook(g_origFlip, Addr::dxDriver7_flip, &hookFlip, "dxDriver7::flip");
    Patch::hook(g_origLockBack, Addr::dxDriver7_lockBack, &hookLockBack, "dxDriver7::lockBack");
    Patch::hook(g_origWorldRender, Addr::cWorldView0_render, &hookWorldRender, "cWorldView0::render");
    Patch::hook(g_origUiRender, Addr::cUI_Manager_render, &hookUiRender, "cUI_Manager::render");
    Patch::hook(g_origWeatherRender, Addr::weatherRender, &hookWeatherRender, "weather::render");
    Patch::hook(g_origRenderThreadRun, Addr::cEngine_renderThreadRun, &hookRenderThreadRun, "cEngine::renderThreadRun");
    Patch::hook(g_origLimiter, Addr::frameLimiter, &hookLimiter, "frameLimiter");
    Patch::hook(g_origWaterUpdate, Addr::menuWater_update, &hookWaterUpdate, "menu water update");
    // The menu loop sleeps 20 ms every frame before drawing (jz over `push 14h; call Sleep` -> jmp), which at the
    // default timer resolution is ~31 ms: the menus ran at ~30 fps whatever [Display] FpsLimit said. paceFrame
    // paces them now. Not on ReBorn: without the Sleep its menu crashes in the image loader at ~40 % of the starts.
    if (!Sacred::reBorn() && Patch::verify(Addr::menuLoopSleepJump, {0x74, 0x04, 0x6A, 0x14}) &&
        Patch::value<uint8_t>(Addr::menuLoopSleepJump, 0xEB))
    {
        LOG("Menu loop: 20 ms sleep removed");
    }
    LOG("Frame limit: {}, in the background: {}",
        Config::display.fpsLimit > 0 ? std::to_string(Config::display.fpsLimit) : std::string("off"),
        Config::display.fpsLimitInactive > 0 ? std::to_string(Config::display.fpsLimitInactive) : std::string("off"));
}

// For Sacred Gear (gear/ui/ui.cpp), right before it draws its top layer inside the UI's render: SacredBild's own
// drawing over the game's UI (version label, lobby and hero set choices, effects bar) goes there, under the mod
// screens. Nothing outside the UI's render or once they are drawn.
extern "C" void __cdecl SacredBild_UiDrawOverlays()
{
    drawOverlays();
}
