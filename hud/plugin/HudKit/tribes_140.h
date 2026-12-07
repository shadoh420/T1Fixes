#pragma once

#include "pch.h"
#include "delayed.h"
#include "plugin.h"

class TribesObjectManager {
public:
	static void* GetClientObject(const char* obj_id);
	static const char* GetTribesClassName(void* obj);
};

class Tribes {
public:
	static const char* Static_Eval(const char* statement);
	static const char* Eval(const char* fmt, ...);
	static void Echo(const char* fmt, ...);
	static void AddVariable(const char* name, const void* address, int var_type);
	static void AddFunction(const char* name, const void* address);

	enum Variable_Type {
		Default,
		Bool,
		Int,
		Float,
		Double,
		Unit,
		Point3F,
	};

	static const char *True, *False, *Zero, *One, *NegOne, *Blank;
	static char sBuffer[2048];
};

#define BuiltInVariable( __scripted__, __type__, __name__, __default__ ) \
__type__ __name__ = __default__; \
static const VariableConstructor vc##__name__( __scripted__, &__name__, VAR_##__type__ );

#define BuiltInFunction( __scripted__, __name__ ) \
const char * __cdecl __name__( void *, int, int argc, const char **argv ); \
static const ConsoleConstructor cc##__name__( __scripted__, __name__ ); \
const char * __cdecl __name__( void *, int, int argc, const char **argv )

#define BuiltInFunctionGetArgs( )    \
	const char *self = argv[ 0 ];    \
	argc--;	                         \
	argv++;                          \

#define GetArgs( )    \
	int argc;                        \
	__asm { mov [ argc ], ecx }      \
	                                 \
	const char *self = argv[ 0 ];    \
	argc--;	                         \
	argv++;                          \

#define BuiltInFunctionReturn( __return__ )    \
	__asm { add esp, 0xc }      \
	                                 \
	const char *self = argv[ 0 ];    \
	argc--;	                         \
	argv++;                          \

class ConsoleConstructor {
public:
	ConsoleConstructor(const char* name, const void* address) {
		Delayed::AddFunction(name, address);
	}
};

class VariableConstructor {
public:
	VariableConstructor(const char* name, const void* address, int type) {
		Delayed::AddVariable(name, address, type);
	}
};
