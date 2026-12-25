/* Test-only subset of SDL2's public C ABI. Production uses upstream SDL.h
 * from the firmware-matched SDK. No private SDL internals are used. */
#ifndef TEST_SDL_H
#define TEST_SDL_H
#include <stdint.h>
typedef uint8_t Uint8; typedef uint16_t Uint16; typedef uint32_t Uint32;
typedef int16_t Sint16; typedef int32_t Sint32; typedef int64_t Sint64;
typedef int SDL_bool;
#define SDL_FALSE 0
#define SDL_TRUE 1
#define SDL_INIT_AUDIO 0x10u
#define SDL_INIT_VIDEO 0x20u
#define SDL_INIT_GAMECONTROLLER 0x2000u
#define SDL_INIT_EVENTS 0x4000u
#define SDL_WINDOW_OPENGL 0x00000002u
#define SDL_WINDOW_FULLSCREEN 0x00000001u
#define SDL_WINDOW_SHOWN 0x00000004u
#define SDL_WINDOW_INPUT_FOCUS 0x00000200u
#define SDL_WINDOWPOS_UNDEFINED 0x1FFF0000
#define SDL_QUIT 0x100
#define SDL_WINDOWEVENT 0x200
#define SDL_MOUSEBUTTONDOWN 0x401
#define SDL_MOUSEBUTTONUP 0x402
#define SDL_BUTTON_LEFT 1
#define SDL_JOYAXISMOTION 0x600
#define SDL_CONTROLLERAXISMOTION 0x650
#define SDL_WINDOWEVENT_FOCUS_GAINED 12
#define SDL_WINDOWEVENT_FOCUS_LOST 13
#define SDL_JOYBUTTONDOWN 0x603
#define SDL_JOYBUTTONUP 0x604
#define SDL_CONTROLLERBUTTONDOWN 0x651
#define SDL_CONTROLLERBUTTONUP 0x652
#define SDL_CONTROLLERDEVICEADDED 0x653
#define SDL_CONTROLLERDEVICEREMOVED 0x654
#define SDL_FINGERDOWN 0x700
#define SDL_FINGERUP 0x701
#define SDL_FINGERMOTION 0x702
#define SDL_HINT_TOUCH_MOUSE_EVENTS "SDL_TOUCH_MOUSE_EVENTS"
#define SDL_HINT_MOUSE_TOUCH_EVENTS "SDL_MOUSE_TOUCH_EVENTS"
#define SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS "SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS"
#define SDL_GL_CONTEXT_PROFILE_ES 4
#define SDL_GL_RED_SIZE 0
#define SDL_GL_GREEN_SIZE 1
#define SDL_GL_BLUE_SIZE 2
#define SDL_GL_ALPHA_SIZE 3
#define SDL_GL_DOUBLEBUFFER 5
#define SDL_GL_DEPTH_SIZE 6
#define SDL_GL_CONTEXT_MAJOR_VERSION 17
#define SDL_GL_CONTEXT_MINOR_VERSION 18
#define SDL_GL_CONTEXT_PROFILE_MASK 21
#define SDL_GL_STENCIL_SIZE 7
#define AUDIO_S16SYS 0x8010
#define SDL_AUDIO_ALLOW_SAMPLES_CHANGE 0x00000008
#define SDL_CONTROLLER_AXIS_LEFTX 0
#define SDL_CONTROLLER_AXIS_LEFTY 1
#define SDL_CONTROLLER_AXIS_RIGHTX 2
#define SDL_CONTROLLER_AXIS_RIGHTY 3
#define SDL_CONTROLLER_AXIS_TRIGGERLEFT 4
#define SDL_CONTROLLER_AXIS_TRIGGERRIGHT 5
#define SDL_CONTROLLER_AXIS_MAX 6
#define SDL_CONTROLLER_BUTTON_A 0
#define SDL_CONTROLLER_BUTTON_B 1
#define SDL_CONTROLLER_BUTTON_X 2
#define SDL_CONTROLLER_BUTTON_Y 3
#define SDL_CONTROLLER_BUTTON_BACK 4
#define SDL_CONTROLLER_BUTTON_GUIDE 5
#define SDL_CONTROLLER_BUTTON_START 6
#define SDL_CONTROLLER_BUTTON_LEFTSHOULDER 9
#define SDL_CONTROLLER_BUTTON_RIGHTSHOULDER 10
#define SDL_CONTROLLER_BUTTON_DPAD_UP 11
#define SDL_CONTROLLER_BUTTON_DPAD_DOWN 12
#define SDL_CONTROLLER_BUTTON_DPAD_LEFT 13
#define SDL_CONTROLLER_BUTTON_DPAD_RIGHT 14
typedef enum SDL_JoystickType {
    SDL_JOYSTICK_TYPE_UNKNOWN,
    SDL_JOYSTICK_TYPE_GAMECONTROLLER
} SDL_JoystickType;
typedef struct SDL_Window SDL_Window;
typedef struct _SDL_GameController SDL_GameController;
typedef struct _SDL_Joystick SDL_Joystick;
typedef Sint32 SDL_JoystickID;
typedef struct SDL_JoystickGUID { Uint8 data[16]; } SDL_JoystickGUID;
typedef void *SDL_GLContext;
typedef Uint32 SDL_AudioDeviceID;
typedef Uint16 SDL_AudioFormat;
typedef void (*SDL_AudioCallback)(void *,Uint8 *,int);
typedef struct SDL_AudioSpec { int freq;SDL_AudioFormat format;Uint8 channels,silence;Uint16 samples,padding;Uint32 size;SDL_AudioCallback callback;void *userdata; } SDL_AudioSpec;
typedef struct SDL_DisplayMode { Uint32 format;int w,h,refresh_rate;void *driverdata; } SDL_DisplayMode;
typedef struct SDL_TouchFingerEvent { Uint32 type,timestamp;Sint64 touchId,fingerId;float x,y,dx,dy,pressure;Uint32 windowID; } SDL_TouchFingerEvent;
typedef struct SDL_WindowEvent { Uint32 type,timestamp,windowID;Uint8 event,padding1,padding2,padding3;Sint32 data1,data2; } SDL_WindowEvent;
typedef struct SDL_JoyAxisEvent { Uint32 type,timestamp;SDL_JoystickID which;Uint8 axis,padding1,padding2,padding3;Sint16 value;Uint16 padding4; } SDL_JoyAxisEvent;
typedef struct SDL_ControllerAxisEvent { Uint32 type,timestamp;SDL_JoystickID which;Uint8 axis,padding1,padding2,padding3;Sint16 value;Uint16 padding4; } SDL_ControllerAxisEvent;
typedef struct SDL_ControllerButtonEvent { Uint32 type,timestamp;SDL_JoystickID which;Uint8 button,state,padding1,padding2; } SDL_ControllerButtonEvent;
typedef struct SDL_JoyButtonEvent { Uint32 type,timestamp;SDL_JoystickID which;Uint8 button,state,padding1,padding2; } SDL_JoyButtonEvent;
typedef struct SDL_MouseButtonEvent { Uint32 type,timestamp,windowID,which;Uint8 button,state,clicks,padding1;Sint32 x,y; } SDL_MouseButtonEvent;
typedef union SDL_Event { Uint32 type;SDL_TouchFingerEvent tfinger;SDL_WindowEvent window;SDL_JoyAxisEvent jaxis;SDL_ControllerAxisEvent caxis;SDL_ControllerButtonEvent cbutton;SDL_JoyButtonEvent jbutton;SDL_MouseButtonEvent button;Uint8 padding[56]; } SDL_Event;
int SDL_Init(Uint32);int SDL_InitSubSystem(Uint32);void SDL_QuitSubSystem(Uint32);void SDL_Quit(void);const char *SDL_GetError(void);int SDL_setenv(const char *,const char *,int);SDL_bool SDL_SetHint(const char *,const char *);
SDL_Window *SDL_GL_GetCurrentWindow(void);
SDL_GLContext SDL_GL_GetCurrentContext(void);
int SDL_GetCurrentDisplayMode(int,SDL_DisplayMode *);int SDL_GL_SetAttribute(int,int);SDL_Window *SDL_CreateWindow(const char *,int,int,int,int,Uint32);void SDL_DestroyWindow(SDL_Window *);SDL_GLContext SDL_GL_CreateContext(SDL_Window *);int SDL_GL_MakeCurrent(SDL_Window *,SDL_GLContext);void SDL_GL_DeleteContext(SDL_GLContext);void *SDL_GL_GetProcAddress(const char *);int SDL_GL_SetSwapInterval(int);void SDL_GL_SwapWindow(SDL_Window *);void SDL_GL_GetDrawableSize(SDL_Window *,int *,int *);void SDL_GetWindowSize(SDL_Window *,int *,int *);int SDL_PollEvent(SDL_Event *);int SDL_PushEvent(SDL_Event *);
int SDL_NumJoysticks(void);SDL_bool SDL_IsGameController(int);SDL_GameController *SDL_GameControllerOpen(int);void SDL_GameControllerClose(SDL_GameController *);SDL_bool SDL_GameControllerGetAttached(SDL_GameController *);Uint8 SDL_GameControllerGetButton(SDL_GameController *,int);Sint16 SDL_GameControllerGetAxis(SDL_GameController *,int);
int SDL_JoystickAttachVirtual(SDL_JoystickType,int,int,int);SDL_Joystick *SDL_JoystickOpen(int);void SDL_JoystickClose(SDL_Joystick *);void SDL_JoystickUpdate(void);int SDL_JoystickSetVirtualAxis(SDL_Joystick *,int,Sint16);int SDL_JoystickSetVirtualButton(SDL_Joystick *,int,Uint8);
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *,int,const SDL_AudioSpec *,SDL_AudioSpec *,int);void SDL_CloseAudioDevice(SDL_AudioDeviceID);void SDL_PauseAudioDevice(SDL_AudioDeviceID,int);Uint32 SDL_GetQueuedAudioSize(SDL_AudioDeviceID);int SDL_QueueAudio(SDL_AudioDeviceID,const void *,Uint32);void SDL_ClearQueuedAudio(SDL_AudioDeviceID);void SDL_Delay(Uint32);
const char *SDL_GetCurrentAudioDriver(void);
const char *SDL_GetCurrentVideoDriver(void);
SDL_Window *SDL_GetKeyboardFocus(void);
Uint32 SDL_GetWindowFlags(SDL_Window *);
SDL_bool SDL_GetHintBoolean(const char *,SDL_bool);
int SDL_GameControllerAddMapping(const char *);
SDL_Joystick *SDL_GameControllerGetJoystick(SDL_GameController *);
SDL_JoystickGUID SDL_JoystickGetDeviceGUID(int);
SDL_JoystickGUID SDL_JoystickGetGUID(SDL_Joystick *);
void SDL_JoystickGetGUIDString(SDL_JoystickGUID,char *,int);
SDL_JoystickID SDL_JoystickInstanceID(SDL_Joystick *);
char *SDL_GameControllerMapping(SDL_GameController *);
const char *SDL_GameControllerName(SDL_GameController *);
void SDL_free(void *);
void *SDL_LoadObject(const char *);
void *SDL_LoadFunction(void *, const char *);
void SDL_UnloadObject(void *);
#endif
