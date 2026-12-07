#pragma once

#include "list.h"
//This file is from Andrew's basic mem.dll file.  Reutilizing it for the 140 as I hack into it
/*
	Simple class to queue up variables/functions in vectors until it's ok
	to add them to Tribes. They're only called with static strings so it's
	ok to save them..
*/

class DelayedFunction {
public:
	DelayedFunction(const char* name, const void* address) : mName(name), mAddress(address) {}
	void Process();
private:
	const char* mName;
	const void* mAddress;
};

class DelayedVariable {
public:
	DelayedVariable(const char* name, const void* address, int type) : mName(name), mAddress(address), mType(type) {}
	void Process();
private:
	const char* mName;
	const void* mAddress;
	int mType;
};

class Delayed {
public:
	static void AddFunction(const char* name, const void* address) {
		mFunctions.Push(DelayedFunction(name, address));
	}

	static void AddVariable(const char* name, const void* address, int type) {
		mVariables.Push(DelayedVariable(name, address, type));
	}

	static void Process() {
		for (size_t i = 0; i < mFunctions.Count(); i++)
			mFunctions[i].Process();
		mFunctions.Free();

		for (size_t i = 0; i < mVariables.Count(); i++)
			mVariables[i].Process();
		mVariables.Free();
	}

private:
	static List< DelayedFunction > mFunctions;
	static List< DelayedVariable > mVariables;
};
