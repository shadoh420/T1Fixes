#pragma once
#include "pch.h"

void registerPlugin();
extern UINT* Tribes_Return_Param;
extern UINT* Tribes_Mananger;
extern UINT Plugin_Object[7];

void __stdcall plugin_init();
void __stdcall plugin_endframe();
