//From Andrew's mem.dll code
#include "pch.h"
#include "delayed.h"
#include "tribes_140.h"

List< DelayedFunction > Delayed::mFunctions(26);
List< DelayedVariable > Delayed::mVariables(8);

void DelayedFunction::Process() {
	Tribes::AddFunction(mName, mAddress);
}

void DelayedVariable::Process() {
	Tribes::AddVariable(mName, mAddress, mType);
}