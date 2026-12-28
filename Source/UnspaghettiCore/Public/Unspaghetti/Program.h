// Is it still the same program? Compares two compiled Blueprints as Unreal's disassembler prints them, by what runs after what.
// Text alone is too strict: a new comment box can make the compiler put blocks in another place, and work out values that do not need each other in another order.
#pragma once
#include "Unspaghetti/Core.h"
#include <functional>

namespace unspaghetti
{
enum class Sameness : uint8_t
{
	Text,        // letter by letter, apart from numbers that change with every compile
	Steps,       // the same steps in the same order, only the blocks lie elsewhere
	Values,      // the same steps, only calculations that do not need each other changed places
	Different
};

struct ProgramCheck
{
	Sameness same = Sameness::Text;
	std::string function, before, after;     // Different: where, and the first step that is not the same
};

/** What a function does, as far as the order of calls is concerned. */
enum class Does : uint8_t
{
	Act,           // changes something, or nobody knows
	Calculate,     // changes nothing but its results
	Random         // the same, but every call gives another result, so such calls keep their order among each other
};

/** Asked for every function: "Class::Function", "self::Function" for one of the Blueprint itself, "Class*::Function" when it is called on an object of this class
 *  or of one made from it, "::Function" when only the name is known. */
using WhatDoes = std::function<Does(const std::string&)>;

/** Both listings: "== name, 123 bytes" before every function, then what FKismetBytecodeDisassembler prints. "== inputs in this order, 0 bytes" stands before the events
 *  that are bound to keys and actions, one in a line. Their order counts when several of them answer the same key, for the actions of Enhanced Input that come in the same frame, and for axes. */
UNSPAGHETTICORE_API ProgramCheck comparePrograms(const std::string& before, const std::string& after, const WhatDoes& does);

/** The same question for a function made of Blueprint nodes: it only calculates when it writes to nothing but its own variables and calls nothing that acts. */
UNSPAGHETTICORE_API Does whatDoes(const std::string& listing, const WhatDoes& does);
}
