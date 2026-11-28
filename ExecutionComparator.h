#ifndef EXECUTION_COMPARATOR
#define EXECUTION_COMPARATOR

#include <utility>
#include <array>
#include <algorithm>
#include <iostream>

#include "stdEx/bitsetEx.h"

#ifdef DISABLE_STRICT_BOOL_ARGS
#define STRICT_BOOL_ARGS 0
#else
#define STRICT_BOOL_ARGS 1
#endif

namespace _ExecutionComparatorHelpers
{
	template<typename Type>
	struct FunctionTraits : FunctionTraits<decltype(&std::remove_reference_t<Type>::operator())> {};

	template<typename Arg>
	constexpr void AssertCurrentArgIsBool()
	{
		static_assert(std::is_same_v<Arg, bool>, "Not all arguments are bools");
	}

	template<typename Arg, typename... Args>
	constexpr void AssertArgsAreBools()
	{
		AssertCurrentArgIsBool<Arg>();

		if constexpr (sizeof...(Args) != 0)
		{
			AssertArgsAreBools<Args...>();
		}
	}

	template<typename... Bools>
	constexpr size_t GetAmountOfBoolArgs()
	{
		if constexpr (STRICT_BOOL_ARGS)
		{
			AssertArgsAreBools<Bools...>();
		}

		return sizeof...(Bools);
	}

	template<size_t boolAmount, typename Func>
	constexpr void AssertCurrentBoolAmount(Func&& func)
	{
		static_assert(
			(boolAmount == FunctionTraits<Func>::boolAmount),
			"Boolean amount is not the same for all functions"
		);
	}

	template<size_t boolAmount, typename Func>
	constexpr void AssertBoolAmountImpl(Func&& func)
	{
		AssertCurrentBoolAmount<boolAmount>(std::forward<Func>(func));
	}

	template<size_t boolAmount, typename Func, typename... Funcs>
	constexpr void AssertBoolAmountImpl(Func&& func, Funcs&&... funcs)
	{
		AssertCurrentBoolAmount<boolAmount>(std::forward<Func>(func));
		AssertBoolAmountImpl<boolAmount>(std::forward<Funcs>(funcs)...);
	}

	template<size_t boolAmount, typename... Funcs>
	constexpr void AssertBoolAmount(Funcs&&... funcs)
	{
		static_assert(boolAmount <= 64, "Algorithm limits amount of bool params to 64");
		AssertBoolAmountImpl<boolAmount>(std::forward<Funcs>(funcs)...);
	}

	template<std::equality_comparable RetType, typename CallableStructType, typename... Bools>
	struct FunctionTraits<RetType(CallableStructType::*)(Bools...) const>
	{
		using ReturnType = RetType;
		constexpr static size_t boolAmount = GetAmountOfBoolArgs<Bools...>();
	};

	template<std::equality_comparable RetType, typename CallableStructType, typename... Bools>
	struct FunctionTraits<RetType(CallableStructType::*)(Bools...)>
	{
		using ReturnType = RetType;
		constexpr static size_t boolAmount = GetAmountOfBoolArgs<Bools...>();
	};

	template<std::equality_comparable RetType, typename... Bools>
	struct FunctionTraits<RetType(&)(Bools...)>
	{
		using ReturnType = RetType;
		constexpr static size_t boolAmount = GetAmountOfBoolArgs<Bools...>();
	};

}

template<typename Type, size_t funcAmount>
struct FuncsReturns : public std::array<Type, funcAmount>
{
	/*
	* The reason simple == 0 to == funcAmount cannot be reused for new "non bool return type" idea
	* is simply because it was dependent on sum of bool returns and since we can return size_t values now,
	* a simple sum of two max bound values will cause an overflow.
	* Storing each return for biset fixes the issue. I will miss that pretty solution.
	*/
	constexpr operator bool() const
	{
		if (this->size() > 1)
		{
			auto& firstValue = this->operator[](0);

			for (size_t i = 1; i < this->size(); ++i)
			{
				if (firstValue != this->operator[](i)) return false;
			}
		}

		return true;
	}
};

// Note that resulting array has size of 2^boolAmount since the intent is to hold all combinations under the bool amount
template<typename Type, size_t funcAmount, size_t boolAmount>
struct ExecutionResult : 
	public std::array<FuncsReturns<Type, funcAmount>, stdEx::Pow2(boolAmount)>
{
	constexpr operator bool() const
	{
		return !std::any_of(this->begin(), this->end(), [](bool value) { return !value; });
	}
};


namespace _ExecutionComparatorHelpers
{
	template<size_t boolAmount, size_t funcAmount, typename Func, size_t... Indices>
	constexpr void CheckWithBoolSet(
		Func&& func, stdEx::PocketBitset<boolAmount> bitset,
		FuncsReturns<typename FunctionTraits<Func>::ReturnType, funcAmount>& executionRets, size_t i,
		std::index_sequence<Indices...>
	)
	{
		executionRets[i] = std::forward<Func>(func)(bitset[Indices]...);
	}

	template<size_t boolAmount, size_t funcAmount, typename Func>
	constexpr void CallCheckWithBoolSet(
		stdEx::PocketBitset<boolAmount> bitset, 
		FuncsReturns<typename FunctionTraits<Func>::ReturnType, funcAmount>& executionRets, size_t i, 
		Func&& func
	)
	{
		CheckWithBoolSet(std::forward<Func>(func), bitset, executionRets, i, std::make_index_sequence<boolAmount>{});
	}

	template<size_t boolAmount, size_t funcAmount, typename Func, typename... Funcs>
	constexpr void CallCheckWithBoolSet(
		stdEx::PocketBitset<boolAmount> bitset, 
		FuncsReturns<typename FunctionTraits<Func>::ReturnType, funcAmount>& executionRets, size_t i, 
		Func&& func, Funcs&&... funcs
	)
	{
		CheckWithBoolSet(std::forward<Func>(func), bitset, executionRets, i, std::make_index_sequence<boolAmount>{});
		CallCheckWithBoolSet<boolAmount>(bitset, executionRets, i + 1, std::forward<Funcs>(funcs)...);
	}
}

template<bool evaluateAll = false, typename Func, typename... Funcs>
constexpr auto ExecutionComparator(Func&& func, Funcs&&... funcs)
{
	using namespace _ExecutionComparatorHelpers;

	constexpr size_t funcAmount = sizeof...(Funcs) + 1;
	constexpr size_t boolAmount = FunctionTraits<Func>::boolAmount;
	AssertBoolAmount<boolAmount>(std::forward<Funcs>(funcs)...);

	ExecutionResult<typename FunctionTraits<Func>::ReturnType, funcAmount, boolAmount> executionRes{};

	for (typename stdEx::PocketBitset<boolAmount>::UnderlyingType i{}; i < executionRes.size(); ++i)
	{
		CallCheckWithBoolSet(
			stdEx::PocketBitset<boolAmount>{i}, executionRes[i], 0, std::forward<Func>(func), std::forward<Funcs>(funcs)...
		);

		if constexpr (!evaluateAll)
		{
			if (!executionRes[i]) return false;
		}
	}

	if constexpr (evaluateAll)
	{
		return executionRes;
	}
	else
	{
		return true;
	}
}

/*
* For now only runtime version of ExecutionResult processing for std::cout out of the box.
* Alter. version would include fixed string collecting the result but that seems only interesting to do
* once C++26 comes along so it can be displayed in static_assert and would also require
* adding my FixedString implementation (or different one) from another repo, which is also an overkill, I feel.
*/
template<typename Type, size_t funcAmount, size_t boolAmount>
void DisplayExecutionResult(const ExecutionResult<Type, funcAmount, boolAmount>& executionRes)
{
	using namespace _ExecutionComparatorHelpers;

	for (typename stdEx::PocketBitset<boolAmount>::UnderlyingType i{}; i < executionRes.size(); ++i)
	{
		std::cout << i << " - ";

		stdEx::PocketBitset<boolAmount> bitset{ i };
		for (typename stdEx::PocketBitset<boolAmount>::UnderlyingType j = 0; j < boolAmount; ++j)
		{
			std::cout << (bitset[j] ? '1' : '0') << ' ';
		}

		std::cout << "- ";

		for (size_t j = 0; j < executionRes[i].size(); ++j)
		{
			std::cout << executionRes[i][j] << ' ';
		}

		std::cout << '\n';
	}
}

#endif 