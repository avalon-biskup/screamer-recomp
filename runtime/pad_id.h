// What a controller is called in the settings: "vendor:product" (or SDL's GUID when it tells neither), with "#2" for the second of the same kind. Shared by the games and the Linux launcher.
#pragma once
#include <SDL3/SDL.h>
static inline void pad_kind(SDL_JoystickID id,char*o,size_t n){ int v=SDL_GetGamepadVendorForID(id),p=SDL_GetGamepadProductForID(id); if(v)SDL_snprintf(o,n,"%04x:%04x",(unsigned)v,(unsigned)p); else SDL_GUIDToString(SDL_GetGamepadGUIDForID(id),o,(int)n); }
/// The K-th of SDL_GetGamepads' list. Returns which one of its kind it is (1..).
static inline int pad_id(const SDL_JoystickID*id,int k,char*o,size_t n){ int nth=1; char q[40]; pad_kind(id[k],o,n); for(int i=0;i<k;i++){ pad_kind(id[i],q,sizeof q); nth+=!SDL_strcmp(o,q); } if(nth>1){ size_t l=SDL_strlen(o); SDL_snprintf(o+l,n-l,"#%d",nth); } return nth; }
