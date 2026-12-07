#include "pch.h"
#include "tribes_140.h"
#include "plugin.h"

const char* Tribes::False = "False";
const char* Tribes::True = "True";
const char* Tribes::Zero = "0";
const char* Tribes::One = "1";
const char* Tribes::NegOne = "-1";
const char* Tribes::Blank = "";
char Tribes::sBuffer[2048];

#define CONSOLEOBJECT 0x006e284c

__declspec(noinline) void* TribesObjectManager::GetClientObject(const char* obj_id) {
	_asm {
		push ecx
	}
	typedef void* (__stdcall* FINDOBJ)(const char*);
	FINDOBJ findobject = ((FINDOBJ*)(*Tribes_Mananger))[26]; //Hardcoded offset goodness, grab the vftable function

	_asm {
		mov ecx, Tribes_Mananger;
	}
	void* ret = findobject(obj_id);
	_asm {
		pop ecx
	}
	return ret;
}

//Easy to find a call 0053b3b4
__declspec(noinline) const char* TribesObjectManager::GetTribesClassName(void* obj) {
	typedef const char* (__stdcall* TRIBESCLASSNAME)();
	TRIBESCLASSNAME fun_classname = (TRIBESCLASSNAME)0x00413420; //Hardcoded offset goodness, grab the vftable function

	_asm {
		mov eax, obj;
	}
	auto ret = fun_classname();
	return ret;
}

static void* Tribes_Eval_Jump = (void*)0x00403850;
const char* Tribes::Eval(const char* fmt, ...) {
	char buffer[2048];
	va_list args;
	va_start(args, fmt);
	vsprintf_s(buffer, 2048, fmt, args);
	va_end(args);

	return(Tribes::Static_Eval(buffer));
}

const char* Tribes::Static_Eval(const char* statement) {
	_asm {
		push ecx
	}
	//const char* string, bool echo, const char *fileName, int privilegeLevel, int
	typedef const char* (__stdcall* EVALFUN)(const char*, bool, const char*, int, int);
	EVALFUN eval = (EVALFUN)0x00403aa0;
	_asm {
		mov ecx, dword ptr ds : [CONSOLEOBJECT] ;
	}
	eval(statement, false, NULL, 0, NULL);
	_asm {
		pop ecx
	}
}

//Verified working
static void* Tribes_Echo_Jump = (void*)0x00403850;
void Tribes::Echo(const char* fmt, ...) {
	_asm {
		push ecx
	}
	typedef void (__stdcall *ECHOFUN)(int, const char*, va_list, int);
	ECHOFUN dbprint = (ECHOFUN)Tribes_Echo_Jump;
	va_list argptr;
	va_start(argptr, fmt);
	_asm {
		mov ecx, dword ptr ds:[CONSOLEOBJECT];
	}
	dbprint(1, fmt, argptr, 0);
	va_end(argptr);

	_asm {
		pop ecx
	}
}

//Verified working
static void* Tribes_AddVariable_Jump = (void*)0x00403560;
__declspec(naked) void Tribes::AddVariable(const char* name, const void* address, int var_type) {
	//id name, type, address
	_asm {
		mov ecx, esp;
		push[ecx + 0x08];
		push[ecx + 0x0c];
		push[ecx + 0x04];
		push 0;

		mov ecx, dword ptr ds:[CONSOLEOBJECT];

		call dword ptr[Tribes_AddVariable_Jump]
		retn;
	}
}

//Verified working
static void* Tribes_AddFunc_Jump = (void*)0x00403600;
__declspec(naked) void Tribes::AddFunction(const char* name, const void* address) {
	_asm {
		mov ecx, esp;
		push 0;
		push[ecx + 0x08];
		push[ecx + 0x04];
		push 0;

		mov ecx, dword ptr ds:[CONSOLEOBJECT];

		call dword ptr[Tribes_AddFunc_Jump]
		retn;
	}
}
