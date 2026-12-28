// Random programs, printed the way Unreal's disassembler prints a Blueprint. The same program printed twice, with blocks, values and
// independent calculations in different places, has to count as the same. A program with one planted fault must not.
#include "Unspaghetti/Program.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <set>

using namespace unspaghetti;
static int failures = 0, checks = 0;
#define CHECK(c, ...) do { ++checks; if (!(c)) { if (++failures <= 20) { std::printf("FAILED line %d: %s  ", __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } } while (0)

struct Dice { uint32_t s; uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; } int to(int n) { return int(next() % uint32_t(n)); } bool one(int n) { return to(n) == 0; } };
struct Calc { int kind = 0, number = 0; std::vector<int> from; };       // kind 0 Add_DoubleDouble, 1 RandomFloatInRange, 2 BreakVector with two results, 3 GetHealth: a pure function of the Blueprint
struct Step { std::vector<Calc> calcs; std::vector<int> args; bool quiet = false; int kind = 0, id = 0, next[2] = {-1, -1}; };      // kind 0 goes on, 1 branch, 2 sequence, 3 the end. quiet: works something out and does nothing else
struct Made { std::vector<Step> steps; std::vector<int> events; bool same = true; };

static Made make(Dice& d)
{
	Made m; const int n = 3 + d.to(14);
	for (int i = 0; i < n; ++i)
	{
		Step s; s.id = i; s.quiet = d.one(3); const int k = 1 + d.to(6);
		for (int c = 0; c < k; ++c) { Calc x; x.kind = d.one(4) ? 1 : d.one(4) ? 2 : d.one(6) ? 3 : 0; x.number = d.one(2) ? i * 100 + c : d.to(3); if (x.kind == 0 || x.kind == 2) for (int q = 0; q < 2; ++q) if (c && d.one(2)) x.from.push_back(d.to(c)); s.calcs.push_back(x); }
		for (int c = 0; c < k; ++c) s.args.push_back(c);
		s.kind = i + 1 >= n ? 3 : d.one(4) ? 1 : d.one(5) ? 2 : d.one(8) ? 3 : 0; for (int q = 0; q < 2; ++q) s.next[q] = i + 1 < n ? i + 1 + d.to(std::min(4, n - i - 1)) : i;
		m.steps.push_back(s);
	}
	m.events.push_back(0); if (n > 6) m.events.push_back(n / 2); return m;
}

/** What the events reach. */
static std::vector<int> reached(const Made& m)
{
	std::set<int> seen; std::vector<int> todo = m.events; while (!todo.empty()) { const int i = todo.back(); todo.pop_back(); if (!seen.insert(i).second) continue; const Step& s = m.steps[size_t(i)]; if (s.kind != 3) todo.push_back(s.next[0]); if (s.kind == 1 || s.kind == 2) todo.push_back(s.next[1]); }
	return std::vector<int>(seen.begin(), seen.end());
}

/** mixed: calculations in another order as far as they allow it. Random numbers keep theirs. */
static std::string print(const Made& m, Dice& d, bool blocks, bool mixed, bool sites)
{
	const int n = int(m.steps.size()); std::vector<int> order(static_cast<size_t>(n)); std::iota(order.begin(), order.end(), 0); if (blocks) for (int i = n - 1; i > 0; --i) std::swap(order[size_t(i)], order[size_t(d.to(i + 1))]);
	const int shift = d.to(50), key = 3 + d.to(40); struct Out { std::string text; int target; int label; }; std::vector<Out> out; std::vector<int> labelOf(size_t(n) + 1, -1);
	auto hex = [](int v) { char b[16]; std::snprintf(b, sizeof b, "%X", unsigned(v)); return std::string(b); };
	auto add = [&](const std::string& t, int target = -1) { if (sites && d.one(3)) out.push_back({"     $5E: .. debug site ..\n", -1, 0}); out.push_back({t, target, 0}); };
	auto name = [&](int step, int c, int part) { const Calc& x = m.steps[size_t(step)].calcs[size_t(c)]; const char* f[] = {"CallFunc_Add_DoubleDouble_ReturnValue", "CallFunc_RandomFloatInRange_ReturnValue", part ? "CallFunc_BreakVector_Y" : "CallFunc_BreakVector_X", "CallFunc_GetHealth_ReturnValue"}; return std::string(f[x.kind]) + "_" + std::to_string((step * 17 + c + shift) % 1000); };
	auto local = [](const std::string& v) { return "$0: Local variable of type double named " + v + ".\n"; };
	add("     $4C: FlowStack.Push(0x", n); add("     $4E: Computed Jump, offset specified by expression:\n         $0: Local variable of type int32 named EntryPoint. Parameter flags: (Parameter).\n");
	for (size_t b = 0; b < order.size(); ++b)
	{
		const int i = order[b]; const Step& s = m.steps[size_t(i)]; const size_t first = out.size(); std::vector<int> left(s.calcs.size()); std::iota(left.begin(), left.end(), 0); std::set<int> done;
		while (!left.empty())
		{
			std::vector<size_t> free; for (size_t q = 0; q < left.size(); ++q)
			{
				const Calc& x = s.calcs[size_t(left[q])]; bool ok = true; for (int f : x.from) ok = ok && done.count(f); if (x.kind == 1) for (size_t e = 0; e < q; ++e) ok = ok && s.calcs[size_t(left[e])].kind != 1; if (ok) free.push_back(q);
			}
			const size_t pick = mixed ? free[size_t(d.to(int(free.size())))] : free[0]; const int c = left[pick]; left.erase(left.begin() + long(pick)); done.insert(c); const Calc& x = s.calcs[size_t(c)];
			std::string in; for (int f : x.from) in += "           " + local(name(i, f, s.calcs[size_t(f)].kind == 2 && x.number % 2)); in += "           $37: literal double " + std::to_string(x.number) + ".000000\n           $16: EX_EndFunctionParms\n";
			// Functions of a library of its own, like the ones for arrays, are called through an object.
			if (x.kind == 2 && x.number % 3 == 0) add("     $19: Context\n       ObjectExpression:\n         $20: EX_ObjectConst (00000" + hex(0x1000000 + d.to(1 << 20)) + "B600:VectorLibrary /Script/Engine.Default__VectorLibrary)\n       Skip 0x25 bytes to offset 0x" + hex(d.to(999)) + "\n       R-Value Property: (null)\n       ContextExpression:\n         $1C: Final Function (stack node VectorLibrary::BreakVector)\n" + in + "           " + local(name(i, c, 0)) + "           " + local(name(i, c, 1)));
			else if (x.kind == 2) add("     $68: Call Math (stack node KismetMathLibrary::BreakVector)\n" + in + "       " + local(name(i, c, 0)) + "       " + local(name(i, c, 1)));
			else add("     $F: Let (Variable = Expression)\n       Variable:\n         " + local(name(i, c, 0)) + "       Expression:\n         " + (x.kind == 1 ? "$68: Call Math (stack node KismetMathLibrary::RandomFloatInRange)\n" : x.kind == 3 ? "$1B: Virtual Function named GetHealth\n" : "$68: Call Math (stack node KismetMathLibrary::Add_DoubleDouble)\n") + in);
		}
		std::string args; for (int a : s.args) args += "         " + local(name(i, a, 0));
		if (!s.quiet) add("     $1C: Final Function (stack node Actor::DoSomething)\n         $1D: literal int32 " + std::to_string(s.id) + "\n         $20: EX_ObjectConst (00000" + hex(0x1000000 + d.to(1 << 20)) + "B600:Class /Script/Engine.Actor)\n" + args + "         $16: EX_EndFunctionParms\n");
		if (s.kind == 1) add("     $7: Jump to offset 0x", s.next[1]); if (s.kind == 2) add("     $4C: FlowStack.Push(0x", s.next[1]);
		if (s.kind == 3) add("     $4D: if (FlowStack.Num()) { jump to statement at FlowStack.Pop(); } else { ERROR!!! }\n"); else if (b + 1 >= order.size() || order[b + 1] != s.next[0]) add("     $6: Jump to offset 0x", s.next[0]);
		labelOf[size_t(i)] = int(first);
	}
	labelOf[size_t(n)] = int(out.size()); add("     $4: Return expression\n       $B: EX_Nothing\n"); add("     $53: EX_EndOfScript\n");
	int at = 0; for (Out& o : out) { o.label = at; at += 1 + int(o.text.size() % 40) + d.to(3); }
	std::string t = "== ExecuteUbergraph_BP, " + std::to_string(at) + " bytes\n";
	for (const Out& o : out) { t += "Label_0x" + hex(o.label) + ":\n" + o.text; if (o.target >= 0) t += hex(out[size_t(labelOf[size_t(o.target)])].label) + (o.text.find("Push") != std::string::npos ? ");\n" : o.text.find("$7:") != std::string::npos ? " if not expr:\n       $27: EX_True\n" : "\n"); }
	for (size_t e = 0; e < m.events.size(); ++e) t += std::string("== InpActEvt_") + (e ? "F" : "E") + "_K2Node_InputKeyEvent_" + std::to_string(key + int(e)) + ", 20 bytes\nLabel_0x0:\n     $46: Local Final Script Function (stack node BP_C::ExecuteUbergraph_BP)\n       $1D: literal int32 " + std::to_string(out[size_t(labelOf[size_t(m.events[e])])].label) + "\n       $16: EX_EndFunctionParms\nLabel_0xF:\n     $4: Return expression\n       $B: EX_Nothing\nLabel_0x11:\n     $53: EX_EndOfScript\n";
	return t;
}

int main(int c, char** v)
{
	const int rounds = c > 1 ? std::atoi(v[1]) : 1500; const WhatDoes pure = [](const std::string& f) { return f == "Actor::DoSomething" || f == "BP_C::ExecuteUbergraph_BP" || f == "?" ? Does::Act : f == "KismetMathLibrary::RandomFloatInRange" ? Does::Random : Does::Calculate; }, native = [&](const std::string& f) { return f == "::GetHealth" ? Does::Act : pure(f); }, lucky = [&](const std::string& f) { return f == "::GetHealth" ? Does::Random : pure(f); }; int found[6] = {}, planted[6] = {};
	for (int i = 0; i < rounds; ++i)
	{
		Dice d{uint32_t(i + 1) * 2654435761u + 1}; const Made m = make(d); const std::string a = print(m, d, false, false, i % 2 == 0);
		CHECK(comparePrograms(a, a, pure).same == Sameness::Text, "round %d", i);
		{ const ProgramCheck r = comparePrograms(a, print(m, d, true, false, i % 3 == 0), pure); CHECK(r.same == Sameness::Steps || r.same == Sameness::Text, "round %d, blocks: %s | %s | %s", i, r.function.c_str(), r.before.c_str(), r.after.c_str()); }
		{ const ProgramCheck r = comparePrograms(a, print(m, d, true, true, i % 3 == 0), pure); CHECK(r.same != Sameness::Different, "round %d, values: %s | %s | %s", i, r.function.c_str(), r.before.c_str(), r.after.c_str()); }
		// One fault at a time, in something that runs.
		for (int kind = 0; kind < 6; ++kind)
		{
			Made x = m; const std::vector<int> run = reached(m); Step& s = x.steps[size_t(run[size_t(d.to(int(run.size())))])]; bool is = false;
			if (kind == 0) { s.calcs[size_t(d.to(int(s.calcs.size())))].number += 7; is = true; }                                                                                        // a value
			if (kind == 1 && s.kind != 3 && x.steps.size() > 2) { int& to = s.next[s.kind ? d.to(2) : 0]; const int old = to; to = d.to(int(x.steps.size())); is = to != old; }            // a jump
			if (kind == 2 && !s.quiet) { const size_t p = size_t(d.to(int(s.args.size()))); const int old = s.args[p]; s.args[p] = d.to(int(s.calcs.size())); is = s.args[p] != old; }                  // a value from somewhere else
			if (kind == 3) { std::vector<size_t> r; for (size_t q = 0; q < s.calcs.size(); ++q) if (s.calcs[q].kind == 1) r.push_back(q); if (r.size() > 1 && s.calcs[r[0]].number != s.calcs[r[1]].number) { std::swap(s.calcs[r[0]].number, s.calcs[r[1]].number); is = true; } }      // two random numbers change places
			if (kind == 4 && run.size() > 1) { Step& o = x.steps[size_t(run[size_t(d.to(int(run.size())))])]; is = &o != &s && !o.quiet && !s.quiet; std::swap(o.id, s.id); }                                        // two actions change places
			if (kind == 5) { int& e = x.events[size_t(d.to(int(x.events.size())))]; const int old = e; e = run[size_t(d.to(int(run.size())))]; is = e != old; }                                // an event starts somewhere else
			if (!is) continue; ++planted[kind]; const bool caught = comparePrograms(a, print(x, d, i % 2 == 0, i % 3 == 0, false), pure).same == Sameness::Different; found[kind] += caught; CHECK(caught, "round %d, fault %d", i, kind);
		}
	}
	// A function that is not known to be pure is an action: nothing moves across it.
	const std::string add = "Label_0x%:\n     $F: Let (Variable = Expression)\n       Variable:\n         $0: Local variable of type double named CallFunc_Add_DoubleDouble_ReturnValue.\n       Expression:\n         $68: Call Math (stack node KismetMathLibrary::Add_DoubleDouble)\n           $16: EX_EndFunctionParms\n",
		health = "Label_0x%:\n     $F: Let (Variable = Expression)\n       Variable:\n         $0: Local variable of type double named CallFunc_GetHealth_ReturnValue.\n       Expression:\n         $1B: Virtual Function named GetHealth\n           $16: EX_EndFunctionParms\n", store = "Label_0x%:\n     $F: Let (Variable = Expression)\n       Variable:\n         $1: Instance variable of type double named Health.\n       Expression:\n         $37: literal double 1.000000\n";
	auto listing = [](std::vector<std::string> s) { std::string t = "== Do, 9 bytes\n"; for (size_t i = 0; i < s.size(); ++i) { s[i].replace(8, 1, std::to_string(i)); t += s[i]; } return t; };
	CHECK(comparePrograms(listing({add, health}), listing({health, add}), pure).same == Sameness::Values, "pure"); CHECK(comparePrograms(listing({add, health}), listing({health, add}), native).same == Sameness::Different, "not pure"); CHECK(comparePrograms(listing({health, store}), listing({store, health}), pure).same == Sameness::Different, "across an action");
	CHECK(whatDoes(listing({add, health}), pure) == Does::Calculate && whatDoes(listing({add, health}), lucky) == Does::Random && whatDoes(listing({add, health}), native) == Does::Act && whatDoes(listing({add, store}), pure) == Does::Act, "functions made of nodes");
	// The class of the object is handed over, also with another call around it, and nothing when it is not known.
	auto on = [](const std::string& object) { return "Label_0x%:\n     $14: LetBool (Variable = Expression)\n       Variable:\n         $0: Local variable of type bool named CallFunc_IsVisible_ReturnValue.\n       Expression:\n         $19: Context\n           ObjectExpression:\n             " + object + "\n           Skip 0xE bytes to offset 0x5AB\n           R-Value Property: CallFunc_IsVisible_ReturnValue\n           ContextExpression:\n             $1B: Virtual Function named IsVisible\n               $16: EX_EndFunctionParms\n"; };
	auto asked = [&](const std::string& s) { std::string all; comparePrograms(listing({s}), listing({s, s}), [&](const std::string& f) { if (all.find(f + ";") == std::string::npos) all += f + ";"; return Does::Calculate; }); return all; };
	CHECK(asked(on("$0: Local variable of type ULightComponent* named CallFunc_Array_Get_Item_1.")) == "LightComponent*::IsVisible;", "a value"); CHECK(asked(on("$1: Instance variable of type TObjectPtr<ALamp_C> named Lamp.")) == "Lamp_C*::IsVisible;", "a variable");
	CHECK(asked(on("$19: Context\n               ObjectExpression:\n                 $1: Instance variable of type ALamp* named Lamp.\n               Skip 0xE bytes to offset 0x5AB\n               R-Value Property: Light\n               ContextExpression:\n                 $1: Instance variable of type ULightComponent* named Light.")) == "::IsVisible;", "a variable of another object");
	CHECK(asked(health) == "::GetHealth;" && asked(on("$1: Instance variable of type FString named Name.")) == "::IsVisible;", "not known");
	// Input events: the number in their name changes with every compile, the order in which they are bound must not.
	const std::string jump = "InpActEvt_IA_Jump_K2Node_EnhancedInputActionEvent_", look = "InpActEvt_IA_Look_K2Node_EnhancedInputActionEvent_", touch = "InpTchEvt_K2Node_InputTouchEvent_"; using List = std::vector<std::pair<std::string, int>>;
	auto inputs = [](const List& bound, const List& code) { std::string t; for (const auto& e : code) t += "== " + e.first + std::to_string(e.second) + ", 9 bytes\nLabel_0x0:\n     $1D: literal int32 " + std::to_string(e.first.size() + size_t(e.second % 2)) + "\n"; t += "== inputs in this order, 0 bytes\n"; for (const auto& e : bound) t += "     Bindings (FunctionNameToBind=\"" + e.first + std::to_string(e.second) + "\")\n"; return t; };
	const List first = {{jump, 6}, {jump, 7}, {look, 9}, {touch, 1}}, renamed = {{jump, 12}, {jump, 13}, {look, 11}, {touch, 3}}, swapped = {{look, 11}, {jump, 12}, {jump, 13}, {touch, 3}}, twice = {{jump, 13}, {jump, 12}, {look, 11}, {touch, 3}}; const std::string old = inputs(first, first);
	CHECK(comparePrograms(old, inputs(renamed, renamed), pure).same == Sameness::Text, "other numbers"); CHECK(comparePrograms(old, inputs(swapped, renamed), pure).same == Sameness::Different, "two actions bound in another order"); CHECK(comparePrograms(old, inputs(twice, renamed), pure).same == Sameness::Different, "one action bound in another order");
	CHECK(comparePrograms(old.substr(0, old.find("== inputs")), inputs(swapped, renamed), pure).same != Sameness::Different, "a listing from before inputs were listed");
	CHECK(comparePrograms(old, "nothing that can be read", pure).same == Sameness::Different, "no functions");
	std::printf("faults found: value %d of %d, jump %d of %d, source %d of %d, random numbers %d of %d, actions %d of %d, events %d of %d\n", found[0], planted[0], found[1], planted[1], found[2], planted[2], found[3], planted[3], found[4], planted[4], found[5], planted[5]);
	std::printf("%d checks, %d failed\n", checks, failures); return failures ? 1 : 0;
}
