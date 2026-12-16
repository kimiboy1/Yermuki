/* Yermuki by kimi — 1.0.0 Alpha */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>
#include "libretro.h"
#include "font8.h"
#ifdef _WIN32
#include <windows.h>
#endif

int saturn_engine_open(const char *path);
void saturn_engine_close(void);
typedef struct {
#ifdef _WIN32
  HMODULE mod;
#else
  void *mod;
#endif
  pfn_retro_init init; pfn_retro_deinit deinit;
  pfn_retro_api_version api_version;
  pfn_retro_get_system_info get_system_info;
  pfn_retro_get_system_av_info get_system_av_info;
  pfn_retro_set_environment set_environment;
  pfn_retro_set_video_refresh set_video_refresh;
  pfn_retro_set_audio_sample set_audio_sample;
  pfn_retro_set_audio_sample_batch set_audio_sample_batch;
  pfn_retro_set_input_poll set_input_poll;
  pfn_retro_set_input_state set_input_state;
  pfn_retro_load_game load_game; pfn_retro_unload_game unload_game;
  pfn_retro_run run; pfn_retro_reset reset;
} core_api_t;
core_api_t *saturn_engine(void);

static SDL_Texture *g_tex, *g_bg, *g_themes[5], *g_cover_def;
static int g_theme = 0;
static int g_fps_show = 1;
static int g_fps_pos = 2; /* 0 left 1 center 2 right */
static int g_fps_val = 0;
static int g_fps_frames = 0;
static Uint32 g_fps_tick = 0;
static SDL_Renderer *g_ren;
static SDL_Window *g_win;
static int g_pixfmt = RETRO_PIXEL_FORMAT_RGB565;
static char g_sysdir[512]="system", g_savedir[512]="saves";
static int16_t g_pad[16];
static int g_rumble = 1;
static SDL_GameController *g_gc;

#define AQ 65536
static int16_t aq[AQ]; static volatile int aq_r, aq_w;
static SDL_AudioDeviceID adev;
static int g_audio_rate = 44100;
static int g_tex_w = 352, g_tex_h = 240;
static int g_frame_w = 352, g_frame_h = 240;
static void audio_cb(void *ud, Uint8 *stream, int len) {
  int16_t *out=(int16_t*)stream; int n=len/2; (void)ud;
  for(int i=0;i<n;i++){ if(aq_r!=aq_w){out[i]=aq[aq_r];aq_r=(aq_r+1)%AQ;} else out[i]=0; }
}
static void audio_push(const int16_t *s, size_t frames){
  for(size_t i=0;i<frames*2;i++){ int n=(aq_w+1)%AQ; if(n==aq_r)break; aq[aq_w]=s[i]; aq_w=n; }
}

static int g_res_h=720, g_fps=60; static Uint32 g_frame_ms=16;
static int lang=0; /* 0 eng 1 rus labels as latin */
static SDL_Texture *load_bmp_tex(SDL_Renderer *r, const char *path);
static void apply_window_res(void){
  int w = (g_res_h * 16) / 9;
  if(!g_win) return;
  /* real client resolution */
  SDL_SetWindowSize(g_win, w, g_res_h);
  SDL_SetWindowPosition(g_win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
  /* recreate renderer: VSync only when target is 60 (or display rate) */
  int use_vsync = (g_fps == 60) ? 1 : 0;
  if(g_ren) {
    if(g_tex) { SDL_DestroyTexture(g_tex); g_tex = NULL; }
    if(g_bg) { /* keep themes */ }
    SDL_DestroyRenderer(g_ren); g_ren = NULL;
  }
  Uint32 flags = SDL_RENDERER_ACCELERATED;
  if(use_vsync) flags |= SDL_RENDERER_PRESENTVSYNC;
  g_ren = SDL_CreateRenderer(g_win, -1, flags);
  /* reload theme textures on new renderer */
  for(int ti=0; ti<5; ti++){
    if(g_themes[ti]) { SDL_DestroyTexture(g_themes[ti]); g_themes[ti]=NULL; }
    char tp[64]; snprintf(tp,sizeof(tp),"assets/themes/theme%d.bmp", ti);
    g_themes[ti]=load_bmp_tex(g_ren, tp);
  }
  if(g_cover_def){ SDL_DestroyTexture(g_cover_def); g_cover_def=NULL; }
  g_cover_def=load_bmp_tex(g_ren,"assets/cover_default.bmp");
  g_frame_ms = g_fps > 0 ? (1000 / g_fps) : 16;
}

enum { MAP_A,MAP_B,MAP_C,MAP_X,MAP_Y,MAP_Z,MAP_START,MAP_N };
static int map_key[MAP_N]={SDL_SCANCODE_K,SDL_SCANCODE_L,SDL_SCANCODE_I,SDL_SCANCODE_J,SDL_SCANCODE_U,SDL_SCANCODE_O,SDL_SCANCODE_RETURN};
static int map_btn[MAP_N]={SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
  SDL_CONTROLLER_BUTTON_Y,SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_START};
static const char *map_names[MAP_N]={"A","B","C","X","Y","Z","START"};

static void draw_char(SDL_Renderer *r, int x, int y, int scale, char c, int R,int G,int B){
  const unsigned char *glyph=NULL; unsigned char dot[8]={0,0,0,0,0,0x18,0x18,0};
  unsigned char slash[8]={0x02,0x04,0x08,0x10,0x20,0x40,0,0};
  int idx=font8_index(c);
  if(c=='.') glyph=dot; else if(c=='/'||c=='-') glyph=slash;
  else if(idx>=0) glyph=font8_az[idx];
  else return;
  SDL_SetRenderDrawColor(r,R,G,B,255);
  for(int row=0;row<8;row++) for(int col=0;col<8;col++)
    if(glyph[row]&(0x80>>col)){ SDL_Rect p={x+col*scale,y+row*scale,scale,scale}; SDL_RenderFillRect(r,&p); }
}
static void draw_text(SDL_Renderer *r, int x, int y, int scale, const char *s, int R,int G,int B){
  int cx=x; for(; *s; s++){ if(*s==' '){cx+=6*scale;continue;} draw_char(r,cx,y,scale,*s,R,G,B); cx+=8*scale; }
}

static void cb_video(const void *data, unsigned width, unsigned height, size_t pitch){
  if(!data||!g_tex) return;
  void *px; int tp; if(SDL_LockTexture(g_tex,NULL,&px,&tp)!=0) return;
  if(g_pixfmt==RETRO_PIXEL_FORMAT_XRGB8888){
    for(unsigned y=0;y<height;y++) memcpy((uint8_t*)px+y*tp,(const uint8_t*)data+y*pitch,width*4);
  } else {
    for(unsigned y=0;y<height;y++){
      const uint16_t *s=(const uint16_t*)((const uint8_t*)data+y*pitch);
      uint32_t *d=(uint32_t*)((uint8_t*)px+y*tp);
      for(unsigned x=0;x<width;x++){
        uint16_t p=s[x];
        uint8_t r=(uint8_t)(((p>>11)&31)<<3), g=(uint8_t)(((p>>5)&63)<<2), b=(uint8_t)((p&31)<<3);
        d[x]=0xFF000000u|(r<<16)|(g<<8)|b;
      }
    }
  }
  SDL_UnlockTexture(g_tex);
  g_frame_w = (int)width; g_frame_h = (int)height;
}
static void open_pad(void){
  if(g_gc){ SDL_GameControllerClose(g_gc); g_gc=NULL; }
  for(int i=0;i<SDL_NumJoysticks();i++) if(SDL_IsGameController(i)){ g_gc=SDL_GameControllerOpen(i); break; }
}
static void cb_poll(void){
  const Uint8 *k=SDL_GetKeyboardState(NULL);
  memset(g_pad,0,sizeof(g_pad));
  if(k[map_key[MAP_A]]) g_pad[RETRO_DEVICE_ID_JOYPAD_A]=1;
  if(k[map_key[MAP_B]]) g_pad[RETRO_DEVICE_ID_JOYPAD_B]=1;
  if(k[map_key[MAP_C]]) g_pad[RETRO_DEVICE_ID_JOYPAD_R]=1;
  if(k[map_key[MAP_X]]) g_pad[RETRO_DEVICE_ID_JOYPAD_X]=1;
  if(k[map_key[MAP_Y]]) g_pad[RETRO_DEVICE_ID_JOYPAD_Y]=1;
  if(k[map_key[MAP_Z]]) g_pad[RETRO_DEVICE_ID_JOYPAD_L]=1;
  if(k[map_key[MAP_START]]) g_pad[RETRO_DEVICE_ID_JOYPAD_START]=1;
  if(k[SDL_SCANCODE_UP]||k[SDL_SCANCODE_W]) g_pad[RETRO_DEVICE_ID_JOYPAD_UP]=1;
  if(k[SDL_SCANCODE_DOWN]||k[SDL_SCANCODE_S]) g_pad[RETRO_DEVICE_ID_JOYPAD_DOWN]=1;
  if(k[SDL_SCANCODE_LEFT]) g_pad[RETRO_DEVICE_ID_JOYPAD_LEFT]=1;
  if(k[SDL_SCANCODE_RIGHT]) g_pad[RETRO_DEVICE_ID_JOYPAD_RIGHT]=1;
  if(!g_gc) open_pad();
  if(g_gc){
    for(int i=0;i<MAP_N;i++){
      if(SDL_GameControllerGetButton(g_gc, map_btn[i])){
        if(i==MAP_A) g_pad[RETRO_DEVICE_ID_JOYPAD_A]=1;
        if(i==MAP_B) g_pad[RETRO_DEVICE_ID_JOYPAD_B]=1;
        if(i==MAP_C) g_pad[RETRO_DEVICE_ID_JOYPAD_R]=1;
        if(i==MAP_X) g_pad[RETRO_DEVICE_ID_JOYPAD_X]=1;
        if(i==MAP_Y) g_pad[RETRO_DEVICE_ID_JOYPAD_Y]=1;
        if(i==MAP_Z) g_pad[RETRO_DEVICE_ID_JOYPAD_L]=1;
        if(i==MAP_START) g_pad[RETRO_DEVICE_ID_JOYPAD_START]=1;
      }
    }
    if(SDL_GameControllerGetButton(g_gc,SDL_CONTROLLER_BUTTON_DPAD_UP)) g_pad[RETRO_DEVICE_ID_JOYPAD_UP]=1;
    if(SDL_GameControllerGetButton(g_gc,SDL_CONTROLLER_BUTTON_DPAD_DOWN)) g_pad[RETRO_DEVICE_ID_JOYPAD_DOWN]=1;
    if(SDL_GameControllerGetButton(g_gc,SDL_CONTROLLER_BUTTON_DPAD_LEFT)) g_pad[RETRO_DEVICE_ID_JOYPAD_LEFT]=1;
    if(SDL_GameControllerGetButton(g_gc,SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) g_pad[RETRO_DEVICE_ID_JOYPAD_RIGHT]=1;
  }
}
static int16_t cb_state(unsigned port, unsigned device, unsigned index, unsigned id){
  (void)index; if(port||device!=RETRO_DEVICE_JOYPAD||id>15) return 0; return g_pad[id];
}
static size_t cb_audio_batch(const int16_t *d, size_t n){ audio_push(d,n); return n; }
static void cb_audio(int16_t l, int16_t r){ int16_t s[2]={l,r}; audio_push(s,1); }
static bool cb_env(unsigned cmd, void *data){
  if(cmd==RETRO_ENVIRONMENT_SET_PIXEL_FORMAT){ g_pixfmt=*(int*)data; return true; }
  if(cmd==RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY){ *(const char**)data=g_sysdir; return true; }
  if(cmd==RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY){ *(const char**)data=g_savedir; return true; }
  return false;
}

#define MAX_GAMES 256
#define MAX_BIOS 64
#define MAX_PATCH 64
#define MAX_CHEAT 64
static char g_games[MAX_GAMES][512], g_gname[MAX_GAMES][128];
static char g_region[MAX_GAMES][24], g_code[MAX_GAMES][32];
static long g_gsize[MAX_GAMES]; static time_t g_played[MAX_GAMES];
static char g_bios[MAX_BIOS][512], g_bname[MAX_BIOS][128];
static char g_patch[MAX_PATCH][512], g_pname[MAX_PATCH][128];
static char g_cheat[MAX_CHEAT][512], g_cname[MAX_CHEAT][128];
static int g_ngames, g_nbios, g_npatch, g_ncheat, g_bios_sel, g_info;

static void guess_meta(int i, const char *name){
  char low[256]; size_t n=strlen(name); if(n>255)n=255;
  for(size_t k=0;k<n;k++){ char c=name[k]; low[k]=(c>='A'&&c<='Z')?c+32:c; } low[n]=0;
  if(strstr(low,"japan")||strstr(low,"(j)")) snprintf(g_region[i],24,"Japan");
  else if(strstr(low,"usa")||strstr(low,"(u)")||strstr(low,"america")) snprintf(g_region[i],24,"USA");
  else if(strstr(low,"europe")||strstr(low,"(e)")||strstr(low,"eur")) snprintf(g_region[i],24,"Europe");
  else snprintf(g_region[i],24,"Unknown");
  /* code: first alnum chunk */
  int p=0; for(size_t k=0; name[k]&&p<15;k++){
    char c=name[k]; if((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')) g_code[i][p++]=c;
    else if(p>3) break;
  } g_code[i][p]=0; if(!p) snprintf(g_code[i],32,"N/A");
  g_played[i]=0;
}
static int is_disc(const char *n){ size_t L=strlen(n); if(L<4)return 0; const char *e=n+L-4;
  return !strcasecmp(e,".cue")||!strcasecmp(e,".iso")||!strcasecmp(e,".chd"); }
static int is_bios(const char *n){ size_t L=strlen(n); if(L<4)return 0;
  return !strcasecmp(n+L-4,".bin")||!strcasecmp(n+L-4,".rom"); }
static void scan_dir(const char *dir, int *count, char paths[][512], char names[][128], int max, int(*filt)(const char*)){
  *count=0; DIR *d=opendir(dir); if(!d)return; struct dirent *e;
  while((e=readdir(d))&&*count<max){ if(e->d_name[0]=='.'||!filt(e->d_name)) continue;
    snprintf(paths[*count],512,"%s/%s",dir,e->d_name);
    snprintf(names[*count],128,"%s",e->d_name); (*count)++; }
  closedir(d);
}
static int always(const char *n){ return n&&n[0]!='.'; }
static void scan_all(void){
  g_ngames=0; DIR *d=opendir("games"); if(d){ struct dirent *e;
    while((e=readdir(d))&&g_ngames<MAX_GAMES){ if(e->d_name[0]=='.'||!is_disc(e->d_name))continue;
      snprintf(g_games[g_ngames],512,"games/%s",e->d_name);
      {
        /* keep original path; display name ASCII-safe */
        int j=0; const unsigned char *s=(const unsigned char*)e->d_name;
        while(*s && j<126){
          if(*s < 0x80) g_gname[g_ngames][j++]= (char)*s;
          else { /* skip UTF-8 continuation, put mark once */
            g_gname[g_ngames][j++]='_';
            if((*s & 0xE0)==0xC0 && s[1]) s++;
            else if((*s & 0xF0)==0xE0 && s[1]&&s[2]) s+=2;
            else if((*s & 0xF8)==0xF0 && s[1]&&s[2]&&s[3]) s+=3;
          }
          s++;
        }
        g_gname[g_ngames][j]=0;
        if(!g_gname[g_ngames][0]) snprintf(g_gname[g_ngames],128,"GAME %d", g_ngames+1);
      }
      struct stat st; g_gsize[g_ngames]=0;
      if(stat(g_games[g_ngames],&st)==0) g_gsize[g_ngames]=(long)st.st_size;
      guess_meta(g_ngames, e->d_name); g_ngames++; }
    closedir(d); }
  scan_dir("system",&g_nbios,g_bios,g_bname,MAX_BIOS,is_bios);
  scan_dir("patches",&g_npatch,g_patch,g_pname,MAX_PATCH,always);
  scan_dir("cheats",&g_ncheat,g_cheat,g_cname,MAX_CHEAT,always);
}
static const char *pad_family(void){
  if(!g_gc) open_pad();
  if(!g_gc) return "Keyboard + Mouse";
  const char *nm=SDL_GameControllerName(g_gc); if(!nm) nm=SDL_JoystickNameForIndex(0);
  if(!nm) return "Gamepad";
  char a[256]; size_t i; for(i=0;nm[i]&&i<255;i++){char c=nm[i]; if(c>='A'&&c<='Z')c+=32; a[i]=c;} a[i]=0;
  if(strstr(a,"dualsense")||strstr(a,"ps5")) return "PlayStation 5";
  if(strstr(a,"dualshock 4")||strstr(a,"ps4")||strstr(a,"wireless controller")) return "PlayStation 4";
  if(strstr(a,"dualshock 3")||strstr(a,"ps3")||strstr(a,"playstation(r)3")) return "PlayStation 3";
  if(strstr(a,"xbox")||strstr(a,"xinput")||strstr(a,"x-box")) return "Xbox";
  return "Gamepad";
}

enum { ST_MENU,ST_GAMES,ST_BIOS,ST_PLAY,ST_ABOUT,ST_SETTINGS,ST_REMAP,ST_PATCH,ST_CHEAT,ST_GINFO };
static int state=ST_MENU, cursor=0, gsel=0, set_cursor=0, remap_i=0, waiting_key=0, remap_pad=0;
static const char *main_items_en[]={"GAMES","BIOS","PATCHES","CHEATS","SETTINGS","ABOUT","EXIT"};
#define NMAIN 7
static const int res_opts[]={480,720,1080,1440};
static const int fps_opts[]={30,60,90,120};
static int res_i=1, fps_i=1;

typedef struct{int x,y,w,h;} Hit;
static Hit hit_main[NMAIN], hit_list[24]; static int hit_n;

static void panel(SDL_Renderer *r,int x,int y,int w,int h,int hi){
  SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(r,hi?45:18,hi?100:32,hi?155:50, hi?230:200);
  SDL_Rect rc={x,y,w,h}; SDL_RenderFillRect(r,&rc);
  SDL_SetRenderDrawColor(r,hi?120:55,hi?190:85,hi?255:120,255);
  SDL_RenderDrawRect(r,&rc);
}
static int hit_test(int mx,int my,int *out){
  for(int i=0;i<hit_n;i++){ Hit *h=&hit_list[i];
    if(mx>=h->x&&mx<h->x+h->w&&my>=h->y&&my<h->y+h->h){*out=i;return 1;} } return 0;
}

static int activate_bios(void) {
  if (g_nbios <= 0 || g_bios_sel < 0 || g_bios_sel >= g_nbios) return 0;
  const char *src = g_bios[g_bios_sel];
  /* copy selected BIOS to names the engine probes */
  const char *dsts[] = {
    "system/saturn_bios.bin",
    "system/sega_101.bin",
    "system/mpr-17933.bin",
    "system/mpr-18811-mx.ic1",
    "system/mpr-19367-mx.ic1",
    NULL
  };
  FILE *in = fopen(src, "rb");
  if (!in) return -1;
  fseek(in, 0, SEEK_END);
  long sz = ftell(in);
  fseek(in, 0, SEEK_SET);
  if (sz <= 0 || sz > 2*1024*1024) { fclose(in); return -2; }
  unsigned char *buf = (unsigned char*)malloc((size_t)sz);
  if (!buf) { fclose(in); return -3; }
  if (fread(buf, 1, (size_t)sz, in) != (size_t)sz) { free(buf); fclose(in); return -4; }
  fclose(in);
  for (int i = 0; dsts[i]; i++) {
    FILE *out = fopen(dsts[i], "wb");
    if (!out) continue;
    fwrite(buf, 1, (size_t)sz, out);
    fclose(out);
  }
  free(buf);
  return 1;
}

static int start_game(core_api_t *core, const char *path){
  struct retro_game_info gi; struct retro_system_av_info avi;
  if (!core || !path || !path[0]) return 0;
  activate_bios();
  memset(&gi,0,sizeof(gi));
  gi.path = path;
  gi.data = NULL;
  gi.size = 0;
  gi.meta = NULL;
  /* soft fail — never abort process */
  if (!core->load_game) return 0;
  if (!core->load_game(&gi)) return 0;
  memset(&avi,0,sizeof(avi));
  if (core->get_system_av_info) core->get_system_av_info(&avi);
  if(g_tex) SDL_DestroyTexture(g_tex);
  g_tex_w = (int)(avi.geometry.base_width ? avi.geometry.base_width :
             (avi.geometry.max_width ? avi.geometry.max_width : 352));
  g_tex_h = (int)(avi.geometry.base_height ? avi.geometry.base_height :
             (avi.geometry.max_height ? avi.geometry.max_height : 240));
  if(g_tex_w < 160) g_tex_w = 352;
  if(g_tex_h < 160) g_tex_h = 240;
  g_tex=SDL_CreateTexture(g_ren,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING, g_tex_w, g_tex_h);
  SDL_SetTextureScaleMode(g_tex, SDL_ScaleModeLinear);
  /* match audio rate to core */
  {
    int rate = (int)avi.timing.sample_rate;
    if(rate < 8000 || rate > 96000) rate = 44100;
    if(rate != g_audio_rate || !adev) {
      if(adev) { SDL_CloseAudioDevice(adev); adev = 0; }
      g_audio_rate = rate;
      SDL_AudioSpec want, have; memset(&want,0,sizeof(want));
      want.freq = g_audio_rate; want.format = AUDIO_S16SYS; want.channels = 2;
      want.samples = 1024; want.callback = audio_cb;
      adev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
      if(adev) SDL_PauseAudioDevice(adev, 0);
    }
  }
  aq_r=aq_w=0; g_played[gsel]=time(NULL);
  if(g_rumble&&g_gc) SDL_GameControllerRumble(g_gc, 0x4000, 0x4000, 120);
  return 1;
}
static SDL_Texture *load_bmp_tex(SDL_Renderer *r, const char *path){
  SDL_Surface *s=SDL_LoadBMP(path); if(!s) return NULL;
  SDL_Texture *t=SDL_CreateTextureFromSurface(r,s); SDL_FreeSurface(s); return t;
}
static void fmt_size(char *buf, size_t n, long sz){
  if(sz>1024*1024) snprintf(buf,n,"%ld MB", sz/(1024*1024));
  else if(sz>1024) snprintf(buf,n,"%ld KB", sz/1024);
  else snprintf(buf,n,"%ld B", sz);
}
static void fmt_time(char *buf, size_t n, time_t t){
  if(!t){ snprintf(buf,n,"Never"); return; }
  struct tm *tm=localtime(&t); if(!tm){ snprintf(buf,n,"N/A"); return; }
  snprintf(buf,n,"%04d-%02d-%02d %02d:%02d", tm->tm_year+1900,tm->tm_mon+1,tm->tm_mday,tm->tm_hour,tm->tm_min);
}

int main(int argc, char **argv){
  (void)argc;(void)argv;
  core_api_t *core=NULL; int running=1; char engine_path[512]; Uint32 last_tick=0;
#ifdef _WIN32
  snprintf(engine_path,sizeof(engine_path),"cores\\saturn_engine.dll");
  if(GetFileAttributesA(engine_path)==INVALID_FILE_ATTRIBUTES)
    snprintf(engine_path,sizeof(engine_path),"cores\\mednafen_saturn_libretro.dll");
#else
  snprintf(engine_path,sizeof(engine_path),"cores/saturn_engine.so");
#endif
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
  if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMECONTROLLER|SDL_INIT_JOYSTICK|SDL_INIT_HAPTIC)!=0) return 1;
  g_win=SDL_CreateWindow("Yermuki",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,1280,720,SDL_WINDOW_RESIZABLE);
  g_ren=SDL_CreateRenderer(g_win,-1,SDL_RENDERER_ACCELERATED|SDL_RENDERER_PRESENTVSYNC);
  g_bg=load_bmp_tex(g_ren,"assets/menu_bg.bmp");
  for(int ti=0;ti<5;ti++){ char tp[64]; snprintf(tp,sizeof(tp),"assets/themes/theme%d.bmp",ti);
    g_themes[ti]=load_bmp_tex(g_ren,tp); }
  if(g_themes[0]) g_bg=g_themes[0];
  g_cover_def=load_bmp_tex(g_ren,"assets/cover_default.bmp");
  apply_window_res(); open_pad();
  { SDL_AudioSpec want,have; memset(&want,0,sizeof(want));
    want.freq=44100; want.format=AUDIO_S16SYS; want.channels=2; want.samples=1024; want.callback=audio_cb;
    adev=SDL_OpenAudioDevice(NULL,0,&want,&have,0); if(adev) SDL_PauseAudioDevice(adev,0); }
  if(saturn_engine_open(engine_path)==0){
    core=saturn_engine();
    core->set_environment(cb_env); core->set_video_refresh(cb_video);
    core->set_audio_sample(cb_audio); core->set_audio_sample_batch(cb_audio_batch);
    core->set_input_poll(cb_poll); core->set_input_state(cb_state); core->init();
  }
  scan_all();

  while(running){
    SDL_Event e;
    while(SDL_PollEvent(&e)){
      if(e.type==SDL_QUIT) running=0;
      if(e.type==SDL_CONTROLLERDEVICEADDED||e.type==SDL_JOYDEVICEADDED) open_pad();
      if(state==ST_REMAP && waiting_key && e.type==SDL_KEYDOWN && !remap_pad){
        map_key[remap_i]=e.key.keysym.scancode; waiting_key=0; continue; }
      if(state==ST_REMAP && waiting_key && remap_pad && e.type==SDL_CONTROLLERBUTTONDOWN){
        map_btn[remap_i]=e.cbutton.button; waiting_key=0; continue; }
      if(e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT){
        int id;
        if(state==ST_MENU){ hit_n=NMAIN; for(int i=0;i<NMAIN;i++) hit_list[i]=hit_main[i];
          if(hit_test(e.button.x,e.button.y,&id)){ cursor=id;
            if(id==6) running=0; else if(id==0){scan_all();state=ST_GAMES;gsel=0;}
            else if(id==1){scan_all();state=ST_BIOS;} else if(id==2){scan_all();state=ST_PATCH;}
            else if(id==3){scan_all();state=ST_CHEAT;} else if(id==4){state=ST_SETTINGS;set_cursor=0;}
            else if(id==5) state=ST_ABOUT; } }
        else if(state==ST_GAMES && hit_test(e.button.x,e.button.y,&id)){
          gsel=id; state=ST_GINFO; }
        else if(state==ST_BIOS && hit_test(e.button.x,e.button.y,&id)){ g_bios_sel=id; activate_bios(); state=ST_MENU; }
      }
      if(e.type==SDL_KEYDOWN){
        SDL_Keycode k=e.key.keysym.sym;
        if(state==ST_PLAY && k==SDLK_ESCAPE){ if(core&&core->unload_game)core->unload_game(); state=ST_GAMES; }
        else if(state==ST_MENU){
          if(k==SDLK_UP) cursor=(cursor+NMAIN-1)%NMAIN;
          if(k==SDLK_DOWN) cursor=(cursor+1)%NMAIN;
          if(k==SDLK_RETURN){
            if(cursor==6) running=0; else if(cursor==0){scan_all();state=ST_GAMES;gsel=0;}
            else if(cursor==1){scan_all();state=ST_BIOS;} else if(cursor==2){scan_all();state=ST_PATCH;}
            else if(cursor==3){scan_all();state=ST_CHEAT;} else if(cursor==4){state=ST_SETTINGS;set_cursor=0;}
            else if(cursor==5) state=ST_ABOUT; }
        } else if(state==ST_GAMES){
          if(k==SDLK_ESCAPE) state=ST_MENU;
          if(k==SDLK_UP&&g_ngames) gsel=(gsel+g_ngames-1)%g_ngames;
          if(k==SDLK_DOWN&&g_ngames) gsel=(gsel+1)%g_ngames;
          if(k==SDLK_RETURN&&g_ngames) state=ST_GINFO;
        } else if(state==ST_GINFO){
          if(k==SDLK_ESCAPE) state=ST_GAMES;
          if(k==SDLK_RETURN&&core&&g_ngames&&start_game(core,g_games[gsel])) state=ST_PLAY;
        } else if(state==ST_BIOS||state==ST_PATCH||state==ST_CHEAT){
          if(k==SDLK_ESCAPE) state=ST_MENU;
          if(state==ST_BIOS){ if(k==SDLK_UP&&g_nbios) g_bios_sel=(g_bios_sel+g_nbios-1)%g_nbios;
            if(k==SDLK_DOWN&&g_nbios) g_bios_sel=(g_bios_sel+1)%g_nbios; if(k==SDLK_RETURN){ activate_bios(); state=ST_MENU; } }
        } else if(state==ST_SETTINGS){
          if(k==SDLK_ESCAPE) state=ST_MENU;
          if(k==SDLK_UP) set_cursor=(set_cursor+8)%9;
          if(k==SDLK_DOWN) set_cursor=(set_cursor+1)%9;
          if(k==SDLK_LEFT||k==SDLK_RIGHT||k==SDLK_RETURN){
            int dir=(k==SDLK_LEFT)?-1:1;
            if(set_cursor==0){ res_i=(res_i+dir+4)%4; g_res_h=res_opts[res_i]; apply_window_res(); }
            else if(set_cursor==1){ fps_i=(fps_i+dir+4)%4; g_fps=fps_opts[fps_i]; apply_window_res(); }
            else if(set_cursor==2) g_fps_show=!g_fps_show;
            else if(set_cursor==3) g_fps_pos=(g_fps_pos+dir+3)%3;
            else if(set_cursor==4) g_theme=(g_theme+dir+5)%5;
            else if(set_cursor==5) lang=(lang+1)%2;
            else if(set_cursor==6) g_rumble=!g_rumble;
            else if(set_cursor==7){ state=ST_REMAP; remap_i=0; waiting_key=0; remap_pad=0; }
            else if(set_cursor==8) state=ST_MENU;
          }
        } else if(state==ST_REMAP){
          if(k==SDLK_ESCAPE) state=ST_SETTINGS;
          if(k==SDLK_TAB) remap_pad=!remap_pad;
          if(k==SDLK_UP) remap_i=(remap_i+MAP_N-1)%MAP_N;
          if(k==SDLK_DOWN) remap_i=(remap_i+1)%MAP_N;
          if(k==SDLK_RETURN) waiting_key=1;
        } else if(state==ST_ABOUT){ if(k==SDLK_ESCAPE||k==SDLK_RETURN) state=ST_MENU; }
      }
    }

    if(state==ST_PLAY && core && core->run){
      if(adev) SDL_PauseAudioDevice(adev, 0);
      core->run();
      SDL_SetRenderDrawColor(g_ren,0,0,0,255); SDL_RenderClear(g_ren);
      int ww,hh; SDL_GetRendererOutputSize(g_ren,&ww,&hh);
      if(g_tex){
        SDL_Rect src = {0, 0, g_frame_w > 0 ? g_frame_w : g_tex_w, g_frame_h > 0 ? g_frame_h : g_tex_h};
        SDL_Rect d = {0, 0, ww, hh};
        SDL_RenderCopy(g_ren, g_tex, &src, &d);
      }
      g_fps_frames++;
      { Uint32 now=SDL_GetTicks(); if(now-g_fps_tick>=1000){ g_fps_val=g_fps_frames; g_fps_frames=0; g_fps_tick=now; } }
      if(g_fps_show){ char fb[16]; snprintf(fb,sizeof(fb),"FPS %d", g_fps_val);
        int fx=12; if(g_fps_pos==1) fx=ww/2-50; if(g_fps_pos==2) fx=ww-130;
        draw_text(g_ren, fx, 10, 1, fb, 0,255,80); }
      SDL_RenderPresent(g_ren);
      {
        /* real frame pace: busy-wait last 1ms for accuracy when not using vsync */
        Uint64 freq = SDL_GetPerformanceFrequency();
        Uint64 target = freq / (Uint64)(g_fps > 0 ? g_fps : 60);
        static Uint64 acc = 0;
        Uint64 now = SDL_GetPerformanceCounter();
        if(acc == 0) acc = now;
        acc += target;
        Sint64 wait = (Sint64)(acc - now);
        if(wait > 0) {
          Uint32 ms = (Uint32)(wait * 1000 / (Sint64)freq);
          if(ms > 1) SDL_Delay(ms - 1);
          while((Sint64)(acc - SDL_GetPerformanceCounter()) > 0) { /* spin */ }
        } else {
          acc = now; /* frame took too long — resync */
        }
      }
    } else {
      if(adev) SDL_PauseAudioDevice(adev, 1);
      aq_r = aq_w = 0;
      int ww,hh; SDL_GetRendererOutputSize(g_ren,&ww,&hh);
      if(g_themes[g_theme]){ SDL_Rect d={0,0,ww,hh}; SDL_RenderCopy(g_ren,g_themes[g_theme],NULL,&d); }
      else if(g_bg){ SDL_Rect d={0,0,ww,hh}; SDL_RenderCopy(g_ren,g_bg,NULL,&d); }
      else { SDL_SetRenderDrawColor(g_ren,8,12,24,255); SDL_RenderClear(g_ren); }

      draw_text(g_ren, 40, 18, 3, "YERMUKI", 200,225,255);
      draw_text(g_ren, ww-200, 24, 1, "v1.0.0", 160,190,220);

      hit_n=0;
      if(state==ST_MENU){
        int top=95, bottom=hh-55, avail=bottom-top;
        int row_h=avail/NMAIN; if(row_h>58) row_h=58; if(row_h<40) row_h=40;
        for(int i=0;i<NMAIN;i++){
          int bx=48, by=top+i*(row_h+6), bw=(ww*48)/100, bh=row_h;
          hit_main[i]=(Hit){bx,by,bw,bh};
          panel(g_ren,bx,by,bw,bh,i==cursor);
          draw_text(g_ren,bx+24,by+bh/2-8,2, main_items_en[i], 240,248,255);
        }
        draw_text(g_ren,48, hh-32, 1, pad_family(), 150,180,210);
        char cnt[40]; snprintf(cnt,sizeof(cnt), "%d GAME(S)", g_ngames);
        draw_text(g_ren, ww/2, hh-32, 1, cnt, 140,170,200);
      } else if(state==ST_GAMES){
        draw_text(g_ren,40,88,2,"GAMES",210,230,255);
        int top=120, bottom=hh-40, avail=bottom-top; hit_n=0;
        if(!g_ngames){ panel(g_ren,40,140,ww-80,50,0); draw_text(g_ren,56,154,1,"NO GAMES IN games FOLDER",200,180,150); }
        else {
          int vis_max=avail/44; if(vis_max<1)vis_max=1; if(vis_max>14)vis_max=14;
          int start=gsel>vis_max-1?gsel-(vis_max-1):0; int row_h=avail/vis_max; if(row_h>52)row_h=52;
          for(int i=0;i<vis_max && start+i<g_ngames;i++){
            int idx=start+i; int by=top+i*row_h;
            hit_list[hit_n++]=(Hit){40,by,ww-80,row_h-4};
            panel(g_ren,40,by,ww-80,row_h-4,idx==gsel);
            draw_text(g_ren,56,by+(row_h-4)/2-6,1,g_gname[idx],235,245,255);
          }
        }
        draw_text(g_ren,40,hh-28,1,"ENTER INFO  ESC BACK",130,160,190);
      } else if(state==ST_GINFO && g_ngames){
        panel(g_ren, ww/8, hh/10, ww*3/4, hh*4/5, 0);
        draw_text(g_ren, ww/8+24, hh/10+20, 2, "GAME INFO", 210,230,255);
        draw_text(g_ren, ww/8+24, hh/10+80, 1, g_gname[gsel], 235,245,255);
        /* cover art right side */
        { int cw=ww/4, ch=cw*3/4; int cx=ww/8+ww*3/4-cw-30, cy=hh/10+70;
          if(g_cover_def){ SDL_Rect cr={cx,cy,cw,ch}; SDL_RenderCopy(g_ren,g_cover_def,NULL,&cr); }
          else { panel(g_ren,cx,cy,cw,ch,0); draw_text(g_ren,cx+20,cy+ch/2,1,"NO COVER",150,170,190); }
          draw_text(g_ren, cx, cy+ch+8, 1, "COVER", 140,160,180); }
        char line[96], sz[32], tm[40];
        fmt_size(sz,sizeof(sz), g_gsize[gsel]); fmt_time(tm,sizeof(tm), g_played[gsel]);
        snprintf(line,sizeof(line), "REGION  %s", g_region[gsel]);
        draw_text(g_ren, ww/8+24, hh/10+130, 1, line, 190,210,230);
        snprintf(line,sizeof(line), "SIZE  %s", sz);
        draw_text(g_ren, ww/8+24, hh/10+165, 1, line, 190,210,230);
        snprintf(line,sizeof(line), "CODE  %s", g_code[gsel]);
        draw_text(g_ren, ww/8+24, hh/10+200, 1, line, 190,210,230);
        snprintf(line,sizeof(line), "LAST PLAYED  %s", tm);
        draw_text(g_ren, ww/8+24, hh/10+235, 1, line, 190,210,230);
        snprintf(line,sizeof(line), "FORMAT  %s", strrchr(g_gname[gsel],'.')?strrchr(g_gname[gsel],'.')+1:"?");
        draw_text(g_ren, ww/8+24, hh/10+270, 1, line, 190,210,230);
        panel(g_ren, ww/8+24, hh/10+hh*4/5-100, 220, 48, 1);
        draw_text(g_ren, ww/8+48, hh/10+hh*4/5-88, 2, "PLAY", 255,255,255);
        draw_text(g_ren, ww/8+24, hh/10+hh*4/5-40, 1, "ENTER PLAY  ESC BACK", 130,160,190);
      } else if(state==ST_BIOS||state==ST_PATCH||state==ST_CHEAT){
        const char *title=state==ST_BIOS?"BIOS":(state==ST_PATCH?"PATCHES":"CHEATS");
        int n=state==ST_BIOS?g_nbios:(state==ST_PATCH?g_npatch:g_ncheat);
        char (*names)[128]=state==ST_BIOS?g_bname:(state==ST_PATCH?g_pname:g_cname);
        draw_text(g_ren,40,88,2,title,210,230,255); hit_n=0;
        if(!n){ panel(g_ren,40,140,ww-80,50,0); draw_text(g_ren,56,154,1,"FOLDER EMPTY",200,180,150); }
        else for(int i=0;i<n&&i<12;i++){ int by=130+i*48; hit_list[hit_n++]=(Hit){40,by,ww-80,42};
          panel(g_ren,40,by,ww-80,42, state==ST_BIOS && i==g_bios_sel);
          draw_text(g_ren,56,by+12,1,names[i],230,240,255); }
        draw_text(g_ren,40,hh-28,1,"ESC BACK",130,160,190);
      } else if(state==ST_SETTINGS){
        panel(g_ren, ww/8, hh/20, ww*3/4, hh*9/10, 0);
        draw_text(g_ren, ww/8+24, hh/20+16, 2, "SETTINGS", 210,230,255);
        char line[80];
        const char *posn[]={"LEFT","CENTER","RIGHT"};
        for(int i=0;i<9;i++){
          int by=hh/20+55+i*48; panel(g_ren, ww/8+28, by, ww*3/4-56, 42, i==set_cursor);
          if(i==0) snprintf(line,sizeof(line),"OUTPUT RES  %dx%d", (g_res_h*16)/9, g_res_h);
          else if(i==1) snprintf(line,sizeof(line),"FPS CAP  %d%s", g_fps, g_fps==60?" VSYNC":"");
          else if(i==2) snprintf(line,sizeof(line),"FPS COUNTER  %s", g_fps_show?"ON":"OFF");
          else if(i==3) snprintf(line,sizeof(line),"FPS POSITION  %s", posn[g_fps_pos]);
          else if(i==4) snprintf(line,sizeof(line),"MENU THEME  %d / 5", g_theme+1);
          else if(i==5) snprintf(line,sizeof(line),"LANGUAGE  %s", lang?"RU":"EN");
          else if(i==6) snprintf(line,sizeof(line),"VIBRATION  %s", g_rumble?"ON":"OFF");
          else if(i==7) snprintf(line,sizeof(line),"REMAP BUTTONS");
          else snprintf(line,sizeof(line),"BACK");
          draw_text(g_ren, ww/8+44, by+12, 1, line, 235,245,255);
        }
        draw_text(g_ren, ww/8+28, hh-36, 1, pad_family(), 150,180,210);
      } else if(state==ST_REMAP){
        panel(g_ren, ww/7, hh/12, ww*5/7, hh*5/6, 0);
        draw_text(g_ren, ww/7+24, hh/12+16, 2, "REMAP", 210,230,255);
        draw_text(g_ren, ww/7+24, hh/12+50, 1, remap_pad?"PAD MODE  TAB KEYBOARD":"KEY MODE  TAB PAD", 160,190,220);
        for(int i=0;i<MAP_N;i++){
          int by=hh/12+85+i*48; panel(g_ren, ww/7+36, by, ww*5/7-72, 40, i==remap_i);
          char line[80];
          if(waiting_key&&i==remap_i) snprintf(line,sizeof(line),"%s  PRESS...", map_names[i]);
          else if(remap_pad) snprintf(line,sizeof(line),"%s  BTN %d", map_names[i], map_btn[i]);
          else snprintf(line,sizeof(line),"%s  KEY %d", map_names[i], map_key[i]);
          draw_text(g_ren, ww/7+52, by+12, 1, line, 235,245,255);
        }
        draw_text(g_ren, ww/7+36, hh-48, 1, "ENTER BIND  TAB SWITCH  ESC BACK", 130,160,190);
      } else if(state==ST_ABOUT){
        panel(g_ren, ww/6, hh/6, ww*2/3, hh*2/3, 0);
        draw_text(g_ren, ww/6+28, hh/6+24, 2, "ABOUT", 210,230,255);
        draw_text(g_ren, ww/6+28, hh/6+90, 2, "YERMUKI", 235,245,255);
        draw_text(g_ren, ww/6+28, hh/6+140, 1, "SEGA SATURN EMULATOR", 180,200,220);
        draw_text(g_ren, ww/6+28, hh/6+175, 1, "AUTHOR  KIMI", 180,200,220);
        draw_text(g_ren, ww/6+28, hh/6+210, 1, "VERSION  1.0.0 ALPHA", 160,180,200);
        draw_text(g_ren, ww/6+28, hh/6+250, 1, "WINDOWS FRONTEND", 150,170,190);
        draw_text(g_ren, ww/6+28, hh/6+hh*2/3-50, 1, "ESC BACK", 130,160,180);
      }
      g_fps_frames++;
      { Uint32 now=SDL_GetTicks(); if(now-g_fps_tick>=1000){ g_fps_val=g_fps_frames; g_fps_frames=0; g_fps_tick=now; } }
      if(g_fps_show){ char fb[16]; snprintf(fb,sizeof(fb),"FPS %d", g_fps_val);
        int fx=12; if(g_fps_pos==1) fx=ww/2-50; if(g_fps_pos==2) fx=ww-130;
        draw_text(g_ren, fx, 10, 1, fb, 0,255,80); }
      SDL_RenderPresent(g_ren); SDL_Delay(16);
    }
  }
  if(g_gc) SDL_GameControllerClose(g_gc);
  if(adev) SDL_CloseAudioDevice(adev);
  if(core&&core->deinit) core->deinit();
  saturn_engine_close();
  if(g_tex) SDL_DestroyTexture(g_tex);
  if(g_bg) SDL_DestroyTexture(g_bg);
  SDL_DestroyRenderer(g_ren); SDL_DestroyWindow(g_win); SDL_Quit();
  return 0;
}
