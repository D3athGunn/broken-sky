#pragma once

#include "BSText.h"

/** A price inside a sentence. The icon travels with the number when the line wraps or changes word order. */
struct FBSPrice
{
	static constexpr TCHAR Coin = 0xE032;

	static FBSArg Amount(int32 Silver)
	{
		FString Number = FString::FromInt(Silver);
		Number.AppendChar(Coin);
		return FBSArg::Typed(TEXT("Price"), Number);
	}
};
