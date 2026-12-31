#include "hooks.h"
#include "shinki_emu.h"
#include "nact.h"
#include "config.h"
#include "texthook.h"
#include "fileio.h"
#include "game_id.h"
#include "ttf_compat.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>
#include <set>
#include <string_view>
#include <stdexcept>
#include <cstdarg>
#ifdef _WIN32
#undef ERROR
#include <windows.h>
#undef ERROR
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif

#ifdef __EMSCRIPTEN__
#include <emscripten/fiber.h>
#endif
namespace fs=std::filesystem;
using namespace std::chrono;
using B=ShinkiEmuBytes;
using E=ShinkiEmuError;
using S=ShinkiEmuSession;
using Pixels=std::vector<uint8_t>;
using Lease=std::shared_ptr<Pixels>;
static_assert(ShinkiEmuCORE_LAYOUT==0x53484b4900040002ULL);
SDL_Window* g_window;
SDL_Renderer* g_renderer;
uint32_t sdl_custom_event_type;
std::unique_ptr<NACT> g_nact;

static B bytes(const char* s){return {(const uint8_t*)s,strlen(s)};}
static std::string_view view(B x){return x.data?std::string_view((const char*)x.data,x.len):std::string_view();}
static fs::path path(B x){
    if(!x.data||!x.len||x.len>32768||view(x).find('\0')!=std::string_view::npos) throw std::invalid_argument("path");
    return fs::u8path(view(x));
}
static fs::path scoped(const fs::path& root,const char* name){
    auto rel=fs::u8path(name);
#ifdef _WIN32
    for(const auto& part:rel){
        auto& text=part.native();
        if(!text.empty()&&part!="."&&(text.back()==L'.'||text.back()==L' '))return {};
    }
#endif
    if(rel.empty()||rel.has_root_path()||strchr(name,':')) return {};
    auto p=root;
    for(const auto& part:rel){
        if(part=="..") return {};
        p/=part;
        std::error_code ec;
        if(fs::is_symlink(p,ec)) return {};
#ifndef _WIN32
        if(!fs::exists(p,ec)){
            for(auto& e:fs::directory_iterator(p.parent_path(),ec))
                if(!strcasecmp(e.path().filename().c_str(),part.c_str())&&!e.is_symlink()) {p=e.path();break;}
        }
#endif
    }
    return p;
}
static unsigned fingerprint(const fs::path& root,const char* name){
    unsigned char data[256];
    std::ifstream in(scoped(root,name),std::ios::binary);
    if(!in.read((char*)data,sizeof data)) return 0;
    unsigned c=~0u;
    for(auto v:data){
        c^=v;
        for(int i=0;i<8;++i)c=(c>>1)^((c&1)?0xedb88320u:0);
    }
    return ~c;
}
static const char* identify(const fs::path& p,int& game){
    auto a=fingerprint(p,"ADISK.DAT");
    return a?core_match(a,fingerprint(p,"BDISK.DAT"),&game):nullptr;
}
struct Runtime {
    fs::path root,save;
    const char* id;
    uint64_t epoch,generation=0,stamp=0;
    ShinkiEmuSurfaceInfo surface{};
    ShinkiEmuAudioOutputV1 audio{};
    ShinkiEmuCancellationService cancellation{};
    SDL_Surface* screen=nullptr;
    SDL_AudioStream* converter=nullptr;
    steady_clock::time_point start,clock;
    Lease pixels;
#ifdef __EMSCRIPTEN__
    emscripten_fiber_t host{},vm{};
    std::vector<char> stack=std::vector<char>(2<<20);
    std::vector<char> vmAsync=std::vector<char>(1<<20),hostAsync=std::vector<char>(1<<20);
    uint64_t tick=0;
    bool entered=false,done=false;
#else
    std::thread worker;
#endif
    std::mutex mutex;
    std::atomic<bool> stop{false};
    std::atomic<unsigned> state{ShinkiEmuSESSION_RUNNING};
    unsigned char keys[SDL_NUM_SCANCODES]{},snapshot[SDL_NUM_SCANCODES]{};
    int x=0,y=0,wheel=0;
    unsigned buttons=0,mouse=0;
    ShinkiEmuCaptionV1 captions{};
    std::string line;
    uint64_t sequence=1;
    E error{};
};
static std::atomic<bool> busy{false};
static thread_local Runtime* current;
struct Cancelled {};
static void checkpoint(){
    auto& r=*current;
    auto& c=r.cancellation;
    if(r.state==ShinkiEmuSESSION_PAUSED){
        auto before=steady_clock::now();
        while(!r.stop&&r.state==ShinkiEmuSESSION_PAUSED){
            if(c.is_cancelled&&c.is_cancelled(c.context,r.epoch))throw Cancelled{};
#ifdef __EMSCRIPTEN__
            emscripten_fiber_swap(&r.vm,&r.host);
#else
            std::this_thread::sleep_for(milliseconds(5));
#endif
        }
        r.clock+=steady_clock::now()-before;
    }
    if(r.stop||(c.is_cancelled&&c.is_cancelled(c.context,r.epoch)))throw Cancelled{};
}
void core_caption(int c){
    auto& r=*current;
    if(!r.captions.publish)return;
    if(c<0){
        if(!r.line.empty())r.captions.publish(r.captions.context,r.epoch,1,r.sequence++,bytes(r.line.c_str()),{});
        r.line.clear();
        return;
    }
    if(c>0xffff||(c>=0xd800&&c<=0xdfff)||!c)return;
    if(r.line.size()>=8192)core_caption(-1);
    if(c<128)r.line+=char(c);
    else{
        if(c>=2048){r.line+=char(224|(c>>12));r.line+=char(128|((c>>6)&63));}
        else r.line+=char(192|(c>>6));
        r.line+=char(128|(c&63));
    }
}
void core_cursor(int x,int y){
    std::lock_guard lock(current->mutex);
    current->x=current->surface.raster.width==582?x*582/512:x;current->y=y;
}
void core_input(int& x,int& y,int& wheel){
    checkpoint();
    auto& r=*current;
    std::lock_guard lock(r.mutex);
    x=r.surface.raster.width==582?r.x*512/582:r.x;y=r.y;wheel+=r.wheel;r.wheel=0;
    memcpy(r.snapshot,r.keys,sizeof r.keys);
    r.mouse=r.buttons;
}
unsigned core_mouse(){return current->mouse;}
const unsigned char* core_keys(){return current->snapshot;}
void core_present(){
    checkpoint();
    auto& r=*current;
    auto p=std::make_shared<Pixels>(r.surface.stride*r.surface.raster.height);
    SDL_RenderPresent(g_renderer);
    memcpy(p->data(),r.screen->pixels,p->size());
    std::lock_guard lock(r.mutex);
    r.pixels=std::move(p);
    ++r.generation;
    r.stamp=duration_cast<nanoseconds>(steady_clock::now()-r.start).count();
}
void core_wait(int ms){
    auto& r=*current;
#ifdef __EMSCRIPTEN__
    auto deadline=r.tick+uint64_t(std::max(0,ms))*1000000;
    do {
        emscripten_fiber_swap(&r.vm,&r.host);
        checkpoint();
    }while(r.tick<deadline);
#else
    auto end=steady_clock::now()+milliseconds(ms);
#endif
    do {
        checkpoint();
        auto now=steady_clock::now();
        if(now-r.clock>milliseconds(250))r.clock=now-milliseconds(250);
        while(now-r.clock>=milliseconds(10)){
            checkpoint();
            int16_t pcm[882];
            core_mix((Uint8*)pcm,sizeof pcm);
            r.clock+=milliseconds(10);
            if(SDL_AudioStreamPut(r.converter,pcm,sizeof pcm)<0)sys_error("PCM conversion");
            float output[2048];
            int n=SDL_AudioStreamGet(r.converter,output,sizeof output);
            if(n<0)sys_error("PCM conversion");
            while(n){
                int rc=r.audio.write(r.audio.context,output,n/8);
                if(!rc)break;
                checkpoint();
                if(rc!=ShinkiEmuCAPACITY)sys_error("Audio output");
#ifdef __EMSCRIPTEN__
                emscripten_fiber_swap(&r.vm,&r.host);
                checkpoint();
#else
                std::this_thread::sleep_for(milliseconds(1));
#endif
            }
        }
#ifdef __EMSCRIPTEN__
        break;
#else
        std::this_thread::sleep_until(std::min(end,now+milliseconds(5)));
#endif
    }while(
#ifdef __EMSCRIPTEN__
        false
#else
        steady_clock::now()<end
#endif
    );
}
std::string core_path(const char* s){return scoped(current->root,s).u8string();}
FILE* core_file(const char* name,const char* mode,bool save){
    if(!save&&mode[0]!='r')return nullptr;
    auto p=scoped(save?current->save:current->root,name);
    if(p.empty())return nullptr;
#ifdef _WIN32
    return _wfopen(p.c_str(),fs::path(mode).c_str());
#else
    return fopen(p.c_str(),mode);
#endif
}
sdl::IOStream* open_file(const char* name){return SDL_RWFromFile(core_path(name).c_str(),"rb");}
sdl::IOStream* open_resource(const char* name,const char* type){
    // Only the original engine's fixed resource names enter this path.
    if(!strcmp(type,"mda"))return open_file((std::string("mda/")+name).c_str());
    if(strcmp(type,"fonts")||strcmp(name,FONT_RESOURCE_NAME))return nullptr;
    if(auto file=open_file("fonts/" FONT_RESOURCE_NAME))return file;
    if(auto file=open_file(FONT_RESOURCE_NAME))return file;
#ifndef __EMSCRIPTEN__
    auto supplied=current->save.parent_path()/"fonts"/FONT_RESOURCE_NAME;
    if(fs::is_regular_file(supplied))return SDL_RWFromFile(supplied.u8string().c_str(),"rb");
#ifdef _WIN32
    wchar_t windows[MAX_PATH];
    auto n=GetWindowsDirectoryW(windows,MAX_PATH);
    if(n&&n<MAX_PATH){
        for(auto file:{"msgothic.ttc","meiryo.ttc","YuGothM.ttc","msyh.ttc"}){
            auto installed=fs::path(windows)/"Fonts"/file;
            if(auto stream=SDL_RWFromFile(installed.u8string().c_str(),"rb"))return stream;
        }
    }
#elif defined(__APPLE__)
    if(auto file=SDL_RWFromFile("/System/Library/Fonts/ヒラギノ角ゴシック W3.ttc","rb"))return file;
#else
    for(auto file:{"/system/fonts/NotoSansCJK-Regular.ttc",
                   "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
                   "/usr/share/fonts/truetype/takao-gothic/TakaoPGothic.ttf"})
        if(auto stream=SDL_RWFromFile(file,"rb"))return stream;
#endif
#endif
    sys_error("Supply a Japanese font via system3.ini fontfile or fonts/" FONT_RESOURCE_NAME);
}
[[noreturn]] void sys_error(const char* fmt,...){
    char buf[512];va_list args;va_start(args,fmt);vsnprintf(buf,sizeof buf,fmt,args);va_end(args);
    throw std::runtime_error(buf);
}
void sys_warning(const char* fmt,...){
    va_list args;va_start(args,fmt);SDL_LogMessageV(SDL_LOG_CATEGORY_APPLICATION,SDL_LOG_PRIORITY_WARN,fmt,args);va_end(args);
}
static void run(Runtime* r){
    current=r;
    auto size=r->surface.raster;
    try {
        checkpoint();
        FILEIO::set_savedir(r->save.u8string());
        Config config(0,nullptr);
        config.game_id=r->id;
#ifndef USE_MIDI
        if(!config.use_fm)sys_warning("Physical MIDI unavailable in this CoreKit build. Using upstream YMFM.");
#endif
        texthook_set_suppression_list(config.texthook_suppressions.c_str());
        GameId game(config);
        r->screen=SDL_CreateRGBSurfaceWithFormat(0,size.width,size.height,32,SDL_PIXELFORMAT_RGBA32);
        if(!r->screen||!(g_renderer=SDL_CreateSoftwareRenderer(r->screen)))sys_error("Software renderer");
        r->converter=SDL_NewAudioStream(AUDIO_S16SYS,2,44100,AUDIO_F32SYS,2,48000);
        if(!r->converter)sys_error("Audio converter");
        r->start=r->clock=steady_clock::now();
        int code;
        do {
            g_nact.reset(NACT::create(config,game));
            code=g_nact->mainloop();
            g_nact.reset();
            TTF_Quit();
        }while(code==NACT_RESTART);
        r->audio.flush(r->audio.context);
    } catch(Cancelled&) {
    } catch(const std::exception& error) {
        memcpy(r->error.code,"system3.vm",10);r->error.code_len=10;
        r->error.message_len=std::min(strlen(error.what()),sizeof r->error.message);
        memcpy(r->error.message,error.what(),r->error.message_len);
        r->state=ShinkiEmuSESSION_FAILED;
    } catch(...) {
        memcpy(r->error.code,"system3.vm",10);r->error.code_len=10;
        memcpy(r->error.message,"System3 execution failed",24);r->error.message_len=24;
        r->state=ShinkiEmuSESSION_FAILED;
    }
    g_nact.reset();
    if(TTF_WasInit())TTF_Quit();
    if(g_renderer)SDL_DestroyRenderer(g_renderer);
    g_renderer=nullptr;
    if(r->screen)SDL_FreeSurface(r->screen);
    if(r->converter)SDL_FreeAudioStream(r->converter);
    if(r->state!=ShinkiEmuSESSION_FAILED)r->state=ShinkiEmuSESSION_FINISHED;
    current=nullptr;
}
#ifdef __EMSCRIPTEN__
static void enterVM(void* data){
    auto r=(Runtime*)data;
    run(r);
    r->done=true;
    emscripten_fiber_swap(&r->vm,&r->host);
}
static int advance(S s,uint64_t tick,ShinkiEmuFrameIdentity* id,E*){
    if(!s||!id)return 2;
    auto& r=*(Runtime*)s;
    r.tick=tick;
    if(!r.done){
        r.entered=true;
        emscripten_fiber_init_from_current_context(&r.host,r.hostAsync.data(),r.hostAsync.size());
        emscripten_fiber_swap(&r.host,&r.vm);
    }
    *id={r.epoch,1,r.generation};
    return r.state==ShinkiEmuSESSION_FAILED?6:0;
}
#endif
static int behavior(B name, uint32_t version) {
    if (version && view(name) == "shinki.emu.caption_output")
        return version == 1 ? ShinkiEmuOK : ShinkiEmuINCOMPATIBLE;
    return shinki_cpu_behavior(name, version);
}
static int describe(ShinkiEmuDescriptor* d,E*){
    if(!d)return 2;
    static B format=bytes("adisk");
    *d={{sizeof(*d),4},bytes("alice-system123"),bytes("system3-sdl2"),bytes(SHINKI_ADAPTER_VERSION),
        behavior,&format,1,nullptr,0,bytes("System3-sdl2"),bytes("AliceSoft System 1/2/3"),{}};
    return 0;
}
static int probe(B directory,ShinkiEmuProbeResult* out,E*){
    if(!out)return 2;
    *out={};
    try {
        int game;
        auto id=identify(path(directory),game);
        if(!id)return 8;
        *out={bytes(id),bytes("adisk"),10000,0};
        return 0;
    }catch(...){return 2;}
}
static int startGame(const ShinkiEmuOpenRequest* q,ShinkiEmuOpenResult* out,E*){
    if(!out)return 2;
    *out={};
    if(!q||q->header.size<sizeof(*q)||q->header.version!=4||q->host.header.size<sizeof(q->host)||q->host.header.version!=4||!q->session_epoch||
       q->configuration_count||q->render_extent.width||q->render_extent.height||
       (q->service_count&&!q->services)||uintptr_t(q->services)%alignof(ShinkiEmuServiceEntry)||q->service_count>PTRDIFF_MAX/sizeof(*q->services))return 2;
    try{
        auto r=std::make_unique<Runtime>();
        r->root=fs::canonical(path(q->game_path));
        int game;
        r->id=identify(r->root,game);
        if(!r->id)return 8;
        r->epoch=q->session_epoch;
        r->cancellation=q->host.cancellation;
        std::set<std::pair<std::string_view,unsigned>> seen;
        for(size_t i=0;i<q->service_count;i++){
            auto& e=q->services[i];
            if(!shinki_valid_key(e.name,e.version)||!e.table||!e.size||
               !seen.emplace(view(e.name),e.version).second)return 2;
            if(e.version!=1)continue;
            if(view(e.name)=="shinki.emu.caption"){
                if(e.size<sizeof(r->captions)||uintptr_t(e.table)%alignof(ShinkiEmuCaptionV1))return 2;
                memcpy(&r->captions,e.table,sizeof r->captions);
                if(!r->captions.publish)return 2;
            }
            if(view(e.name)=="shinki.emu.directories"){
                if(uintptr_t(e.table)%alignof(ShinkiEmuHostDirectoriesV1))return 2;
                if(e.size<sizeof(ShinkiEmuHostDirectoriesV1))return 2;
                ShinkiEmuHostDirectoriesV1 dirs;
                memcpy(&dirs,e.table,sizeof dirs);
                r->save=path(dirs.data_directory)/"system3-sdl2"/r->id;
            }
            if(view(e.name)=="shinki.emu.audio_output"){
                if(e.size<sizeof(r->audio)||uintptr_t(e.table)%alignof(ShinkiEmuAudioOutputV1))return 2;
                memcpy(&r->audio,e.table,sizeof r->audio);
                if(r->audio.header.size<sizeof(r->audio)||r->audio.header.version!=1||
                   !r->audio.context||!r->audio.write||!r->audio.flush||!r->audio.progress||!r->audio.cancel)return 2;
            }
        }
#ifdef __EMSCRIPTEN__
        r->save="/save";
#else
        // Desktop Manager can omit the mobile directories service. No fallback
        // to game_path, CWD or the user-provided system3.ini save_dir.
        if(r->save.empty()){
#ifdef _WIN32
            wchar_t base[32768];
            auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",base,32768);
            if(!n||n>=32768)return 1;
            r->save=fs::path(base)/"ShinkiEMU"/"system3-sdl2"/r->id;
#else
            auto base=std::getenv("HOME");
            if(!base)return 1;
            r->save=fs::path(base)/".local"/"share"/"ShinkiEMU"/"system3-sdl2"/r->id;
#endif
        }
#endif
        if(!r->audio.write||!r->save.is_absolute())return 1;
        auto relative=fs::weakly_canonical(r->save).lexically_relative(r->root);
        if(!relative.empty()&&*relative.begin()!="..")return 2;
        fs::create_directories(r->save);
        ShinkiEmuExtent size=game==GameId::GAKUEN_SENKI?ShinkiEmuExtent{582,424}:ShinkiEmuExtent{640,400};
        r->surface={1,1,1,1,1,size,size,4u*size.width};
        if(busy.exchange(true))return 3;
#ifdef __EMSCRIPTEN__
        emscripten_fiber_init(&r->vm,enterVM,r.get(),r->stack.data(),r->stack.size(),r->vmAsync.data(),r->vmAsync.size());
#else
        try {r->worker=std::thread(run,r.get());}catch(...){busy=false;throw;}
#endif
        *out={r.get(),1,1,r->surface};
        r.release();
        return 0;
    }catch(...){return 6;}
}
static int input(S s,const ShinkiEmuInputEvent* events,size_t count,E*){
    if(!s||(!events&&count))return 2;
    auto& r=*(Runtime*)s;
    std::lock_guard lock(r.mutex);
    static const std::pair<const char*,int> keys[]={
        {"ArrowUp",SDL_SCANCODE_UP},{"ArrowDown",SDL_SCANCODE_DOWN},{"ArrowLeft",SDL_SCANCODE_LEFT},
        {"ArrowRight",SDL_SCANCODE_RIGHT},{"Enter",SDL_SCANCODE_RETURN},{"Space",SDL_SCANCODE_SPACE},
        {"Escape",SDL_SCANCODE_ESCAPE},{"Tab",SDL_SCANCODE_TAB}};
    for(size_t i=0;i<count;i++){
        auto& e=events[i];
        if(e.kind==1){
            for(auto& k:keys)if(view(e.physical_key)==k.first||view(e.logical_key)==k.first)r.keys[k.second]=!!e.pressed;
        }else if(e.kind==2||e.kind==3){
            if(e.displayed.session_epoch!=r.epoch||e.displayed.output_epoch!=1)continue;
            if(e.x>=0&&e.x<r.surface.raster.width&&e.y>=0&&e.y<r.surface.raster.height){r.x=int(e.x);r.y=int(e.y);}
            if(e.kind==3){
                unsigned mask=e.button==1?SDL_BUTTON_LMASK:e.button==2?SDL_BUTTON_RMASK:0;
                if(e.pressed)r.buttons|=mask;else r.buttons&=~mask;
            }
        }else if(e.kind==4)r.wheel=(e.y>0)-(e.y<0);
        else if(e.kind==6||(e.kind==5&&!e.window.focused)){r.buttons=0;memset(r.keys,0,sizeof r.keys);}
    }
    return 0;
}
static int state(S s,ShinkiEmuSessionState* out,E*){
    if(!s||!out)return 2;
    auto& r=*(Runtime*)s;
    *out={r.state.load(),0,1,1,{}};
    if(out->state==ShinkiEmuSESSION_FAILED)out->error=r.error;
    return 0;
}
static int frame(S s,ShinkiEmuFrameIdentity prev,ShinkiEmuFrameSurface* out,E*){
    if(!s||!out)return 2;
    auto& r=*(Runtime*)s;
    std::lock_guard lock(r.mutex);
    *out={};
    out->identity={r.epoch,1,r.generation};
    if(!r.pixels)return 0;
    if(prev.session_epoch==r.epoch&&prev.output_epoch==1&&prev.generation==r.generation){
        out->state=2;return 0;
    }
    auto lease=new(std::nothrow) Lease(r.pixels);
    if(!lease)return 6;
    out->state=1;out->info=r.surface;out->timestamp_ns=r.stamp;
    out->cpu={{r.pixels->data(),r.pixels->size()},lease,[](void* p){delete (Lease*)p;}};
    return 0;
}
static void cancel(S s){
    auto r=(Runtime*)s;
    if(r&&!r->stop.exchange(true))r->audio.cancel(r->audio.context);
}
static int closeGame(S s,E*){
    if(!s)return 2;
    cancel(s);
    auto r=(Runtime*)s;
#ifdef __EMSCRIPTEN__
    if(r->entered&&!r->done){
        ShinkiEmuFrameIdentity id{};
        advance(s,r->tick,&id,nullptr);
    }
#else
    r->worker.join();
#endif
    delete r;busy=false;return 0;
}
static int pauseGame(S s,uint32_t paused,E*){
    if(!s||paused>1)return 2;
    auto& r=*(Runtime*)s;
    unsigned old=r.state;
    do {
        if(old!=ShinkiEmuSESSION_RUNNING&&old!=ShinkiEmuSESSION_PAUSED)return 3;
    }while(!r.state.compare_exchange_weak(old,paused?ShinkiEmuSESSION_PAUSED:ShinkiEmuSESSION_RUNNING));
    return 0;
}
static int resolve(B key,uint32_t,const void** out){
    static const ShinkiEmuProbeV1 detector{{sizeof(detector),1},probe};
    static const ShinkiEmuCpuFrameV1 video{{sizeof(video),1},frame};
#ifdef __EMSCRIPTEN__
    static const ShinkiEmuCooperativePumpV1 pump{{sizeof(pump),1},advance};
    if(view(key)=="shinki.emu.cooperative_pump"){*out=&pump;return 0;}
#endif
    static const ShinkiEmuSessionPauseV1 pause{{sizeof(pause),1},pauseGame};
    if(view(key)=="shinki.emu.session_pause"){*out=&pause;return 0;}
    static const ShinkiEmuHeader marker{sizeof(marker),1};
    if(view(key)=="shinki.emu.audio_output")*out=&marker;
    else if(view(key)=="shinki.emu.probe")*out=&detector;
    else if(view(key)=="shinki.emu.cpu_frame")*out=&video;
    else return 1;
    return 0;
}
extern "C" EXPORT int shinki_emu_query(uint32_t version,const ShinkiEmuCoreApi** out){
    static const ShinkiEmuCoreApi api={{sizeof(api),4},ShinkiEmuCORE_LAYOUT,describe,startGame,input,state,cancel,closeGame,shinki_extensions_v1<resolve>};
    if(!out||uintptr_t(out)%alignof(void*))return 2;
    *out=version==4?&api:nullptr;
    return version==4?0:11;
}
