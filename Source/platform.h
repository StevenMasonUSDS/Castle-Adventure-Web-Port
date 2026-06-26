#pragma once

#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <SDL2/SDL.h>

// Windows types
typedef uint32_t DWORD;

// Windows timing -> SDL2
#define GetTickCount()  SDL_GetTicks()
#define Sleep(ms)       SDL_Delay(ms)

// MSVC safe-string templates -> standard C
// All uses in Castle.cpp are the 2-arg (dest, src) template form
#define strcpy_s(dst, src)            strcpy(dst, src)
#define sprintf_s(dst, ...)           sprintf(dst, __VA_ARGS__)
#define strncat_s(dst, src, count)    strncat(dst, src, count)

// Windows parameter annotation macro
#define UNREFERENCED_PARAMETER(x)     ((void)(x))
