#pragma once

#include "pch.h"

//This file is from Andrew's basic mem.dll file.  Reutilizing it for the 140 as I hack into it
/*
	Minimal vector class
*/

#define NULL 0

template< class type >
class List {
public:
	List() {
		mHead = (NULL);
		mItemCount = 0;
		mCurAlloc = 0;
	}

	List(size_t reserve) {
		mHead = (NULL);
		mItemCount = 0;
		mCurAlloc = 0;
		Resize(reserve);
	}

	~List() {
		Free();
	}

	void Clear() {
		mItemCount = 0;
	}

	void Free() {
		if (!mHead)
			return;

		Clear();
		free(mHead);
		mHead = (NULL);
		mCurAlloc = 0;
	}

	void Compact() {
		Resize(mItemCount);
	}

	size_t Count() const {
		return (mItemCount);
	}

	bool Push(const type& item) {
		if (!ResizeUp(mItemCount + 1))
			return (false);

		mHead[mItemCount++] = item;
		return (true);
	}

	bool Resize(size_t new_size) {
		type* tmp = (type*)realloc(mHead, new_size * sizeof(type));
		if (tmp) {
			mHead = tmp;
			mCurAlloc = new_size;
		}

		return (tmp != NULL);
	}

	bool ResizeUp(size_t new_size) {
		if (new_size <= mCurAlloc)
			return (true);
		return (Resize(new_size << 1));
	}

	type& operator[](size_t index) const {
		return (*(mHead + index));
	}

protected:
	type* mHead;
	size_t mItemCount, mCurAlloc;
};
