// A listing is read into statements. From every place where something can start, the program is followed: over jumps, and into everything a
// statement points at. Steps and temporary values are numbered in the order they are met, so it does not matter where a block lies or which
// number the compiler gave to a value. For the last comparison, neighbouring calculations are first put into an order that follows from
// what they work out and what it is used for, not from the order they came in.
#include "Unspaghetti/Program.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <set>
#include <unordered_map>

namespace unspaghetti
{
namespace
{
bool starts(const std::string& s, size_t at, const char* with) { const std::string w(with); return s.compare(at, w.size(), w) == 0; }
bool isWord(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

/** One line, with the parts taken out that say nothing by themselves. */
struct Line
{
	std::string text;
	size_t gap = 0;            // where the value or the target belongs
	std::string value;         // name of a temporary value, with its number
	long target = -1;          // offset of the statement it points at
	bool slot = false;         // the value has a place that lives on between events
};

struct Statement
{
	long at = 0;
	std::vector<Line> lines;
	std::vector<std::string> calls;
	std::vector<std::string> own, unclear;   // results that the called functions hand to values of their own; and those that may be results or not
	bool random = false;
	bool calm = false;                       // only works something out; the rest is only filled then
	std::vector<std::string> writes, reads;
};

struct Function { std::string name; std::vector<Statement> steps; long entry = -1; std::vector<std::string> inputs; };       // entry: where in the event graph this event starts
const char* const Inputs = "inputs in this order";       // not a function: the events that are bound to keys and actions
using Program = std::vector<Function>;

bool isTemporary(const std::string& n) { return starts(n, 0, "CallFunc_") || starts(n, 0, "K2Node_") || starts(n, 0, "Temp_"); }
std::string plain(const std::string& n) { size_t e = n.size(); while (e && isDigit(n[e - 1])) --e; return e && e < n.size() && n[e - 1] == '_' ? n.substr(0, e - 1) : n; }

/** Functions made for input events get a new number with every compile. In the text they are called by their rank among those with the same name. */
std::string steady(const std::string& text)
{
	struct Place { size_t from, to; long number; const std::set<long>* all; }; std::vector<Place> places; std::map<std::string, std::set<long>> numbers;
	for (size_t p = text.find("Inp"); p != std::string::npos; p = text.find("Inp", p + 1))
	{
		size_t end = p, word = p; while (word < text.size() && text[word] != '_' && isWord(text[word])) ++word;
		if ((p && isWord(text[p - 1])) || word < p + 6 || text.compare(word - 3, 4, "Evt_") != 0) continue;       // InpActEvt_, InpAxisEvt_, InpTchEvt_ ...
		while (end < text.size() && isWord(text[end])) ++end;
		const size_t node = text.find("K2Node_", p); if (node == std::string::npos || node >= end) continue;
		for (size_t q = text.find("Event_", node); q != std::string::npos && q < end; q = text.find("Event_", q + 1)) if (isDigit(text[q + 6]))
		{
			size_t e = q + 6; while (e < end && isDigit(text[e])) ++e;
			std::set<long>& same = numbers[text.substr(p, q + 6 - p)]; const long number = std::strtol(text.c_str() + q + 6, nullptr, 10); same.insert(number); places.push_back({q + 6, e, number, &same}); break;
		}
	}
	std::string out; out.reserve(text.size()); size_t done = 0;
	for (const Place& p : places) { out.append(text, done, p.from - done); out += "r" + std::to_string(std::distance(p.all->begin(), p.all->find(p.number))); done = p.to; }
	out.append(text, done, std::string::npos); return out;
}

/** Cuts a hexadecimal number out of the text. */
long cutHex(std::string& s, size_t at) { size_t e = at; while (e < s.size() && std::isxdigit(static_cast<unsigned char>(s[e]))) ++e; const long v = std::strtol(s.substr(at, e - at).c_str(), nullptr, 16); s.erase(at, e - at); return v; }

Line readLine(const std::string& raw)
{
	Line l; l.text = raw; std::string& t = l.text; size_t b = t.find_first_not_of(' '); if (b == std::string::npos) b = 0;
	if (t[b] == '$') { const size_t c = t.find(": ", b); if (c != std::string::npos) b = c + 2; }
	auto value = [&](size_t at, size_t end) { const std::string n = t.substr(at, end - at); if (isTemporary(n)) { l.value = n; l.gap = at; t.erase(at, end - at); } };
	for (const char* jump : {"Jump to offset 0x", "FlowStack.Push(0x", "literal CodeSkipSizeType 0x"}) if (starts(t, b, jump)) { l.gap = b + std::string(jump).size(); l.target = cutHex(t, l.gap); return l; }
	if (starts(t, b, "AutoRtfmTransact ")) { const size_t p = t.find("to offset 0x", b); if (p != std::string::npos) { l.gap = p + 12; l.target = cutHex(t, l.gap); } return l; }
	if (starts(t, b, "Local variable of type ") || starts(t, b, "Local out variable of type "))
	{
		size_t end = t.rfind(". Parameter flags:"); if (end == std::string::npos) end = t.size() - (t.back() == '.' ? 1 : 0);
		const size_t n = t.rfind(" named ", end); if (n != std::string::npos) value(n + 7, end); return l;
	}
	if (starts(t, b, "R-Value Property: ")) { value(b + 18, t.size()); return l; }
	if (starts(t, b, "Destination variable: ")) { const size_t e = t.rfind(", offset: "); if (e != std::string::npos) { t.erase(e); l.slot = true; value(b + 22, e); } return l; }
	// Places in memory and distances inside of a statement: they follow from where the block lies.
	if (starts(t, b, "EX_ObjectConst (") || starts(t, b, "EX_PropertyConst (")) { const size_t p = t.find('(', b) + 1, e = t.find(':', p); if (e != std::string::npos && t.find_first_not_of("0123456789abcdefABCDEFx", p) == e) t.erase(p, e - p); return l; }
	for (const char* mark : {"bytes to offset 0x", "cases, end in 0x", "Offset to the next case: 0x", "(label: 0x"})
	{
		const std::string first = std::string(mark) == "bytes to offset 0x" ? "Skip 0x" : std::string(mark) == "cases, end in 0x" ? "Switch Value " : std::string(mark) == "(label: 0x" ? "" : "[";
		if (!starts(t, b, first.c_str()) || (first.empty() && !starts(t, b, "[") && !starts(t, b, "Default result") && !starts(t, b, "(label"))) continue;
		const size_t p = t.find(mark, b); if (p != std::string::npos) cutHex(t, p + std::string(mark).size());
	}
	return l;
}

/** What a line calls, or nothing. */
std::string callOf(const std::string& t)
{
	size_t b = t.find('$'); if (b == std::string::npos) return std::string(); b = t.find(": ", b); if (b == std::string::npos) return std::string(); b += 2;
	for (const char* k : {"Call Math (stack node ", "Final Function (stack node ", "Local Final Script Function (stack node "}) if (starts(t, b, k)) { const size_t p = b + std::string(k).size(); return t.substr(p, t.rfind(')') - p); }
	if (starts(t, b, "Local Virtual Script Function named ")) return "self::" + t.substr(b + 36);
	if (starts(t, b, "Virtual Function named ")) return "::" + t.substr(b + 23);
	if (starts(t, b, "CallMulticastDelegate ")) return "?";
	return std::string();
}

/** A virtual function is listed by its name only. When it is called on an object, the class of that object stands a few lines above: "LightComponent*", or nothing. */
std::string objectOf(const std::vector<Line>& above, const std::string& call)
{
	auto depth = [](const std::string& t) { return t.find_first_not_of(' '); };
	size_t i = above.size(), d = depth(call); while (i && depth(above[i - 1].text) >= d) --i;
	if (!i || above[i - 1].text.find("ContextExpression:") == std::string::npos) return std::string();
	d = depth(above[--i].text); while (i && !(depth(above[i - 1].text) == d && above[i - 1].text.find("ObjectExpression:") != std::string::npos)) if (depth(above[--i].text) < d) return std::string();
	if (!i) return std::string();
	const std::string& t = above[i].text; size_t a = t.find(" of type "); if (a == std::string::npos) return std::string();
	a += 9; const bool wrapped = starts(t, a, "TObjectPtr<"); if (wrapped) a += 11;
	size_t e = a; while (e < t.size() && isWord(t[e])) ++e;
	return e > a + 1 && e < t.size() && (t[a] == 'U' || t[a] == 'A') && t[e] == (wrapped ? '>' : '*') ? t.substr(a + 1, e - a - 1) + "*" : std::string();
}

/** What stands behind "$F: " in a line. */
std::string say(const Line& l) { size_t b = l.text.find_first_not_of(' '); if (b == std::string::npos) return std::string(); if (l.text[b] == '$') { const size_t c = l.text.find(": ", b); b = c == std::string::npos ? b : c + 2; } return l.text.substr(b); }
bool isLocal(const std::string& t) { return starts(t, 0, "Local variable ") || starts(t, 0, "Local out variable "); }

/** The value that a statement assigns to: its line, 0 = none. */
size_t targetOf(const std::vector<Line>& L)
{
	const std::string head = L.empty() ? std::string() : say(L[0]); size_t to = 0;
	if (starts(head, 0, "Let (") || starts(head, 0, "Let Obj ") || starts(head, 0, "Let WeakObjPtr ") || starts(head, 0, "LetBool ") || starts(head, 0, "LetDelegate ")) { if (L.size() > 2 && say(L[1]) == "Variable:") to = 2; }
	else if (starts(head, 0, "BindDelegate ")) { if (L.size() > 2 && say(L[1]) == "Delegate:") to = 2; }
	else if (head == "set array" || head == "set set" || head == "set map") to = 1;
	return to < L.size() && to && isLocal(say(L[to])) ? to : 0;
}

/** A call hands every further result to a value named after the function and the result. When the same function also feeds the call, the listing does
 *  not say which of the two is the result. But every value is the result of one node only, so what is a result elsewhere is an input here. */
void sortResults(Function& f)
{
	struct Group { Statement* s; std::vector<std::string> values; }; std::vector<Group> open; std::set<std::string> taken; std::map<std::vector<std::string>, std::string> decided;
	for (Statement& s : f.steps)
	{
		const size_t to = targetOf(s.lines); const std::string target = to ? s.lines[to].value : std::string(); if (!target.empty()) taken.insert(target);
		std::map<std::string, std::set<std::string>> named;
		for (const std::string& c : s.calls) { const std::string n = "CallFunc_" + c.substr(c.rfind("::") == std::string::npos ? 0 : c.rfind("::") + 2) + "_"; for (const Line& l : s.lines) if (starts(l.value, 0, n.c_str()) && isLocal(say(l)) && (target.empty() || plain(l.value) != plain(target))) named[plain(l.value)].insert(l.value); }
		for (const auto& n : named) { if (n.second.size() == 1) { s.own.push_back(*n.second.begin()); taken.insert(*n.second.begin()); } else open.push_back({&s, std::vector<std::string>(n.second.begin(), n.second.end())}); }
	}
	for (bool any = true; any;)
	{
		any = false;
		for (Group& g : open) if (g.s && !decided.count(g.values)) { std::vector<std::string> left; for (const std::string& v : g.values) if (!taken.count(v)) left.push_back(v); if (left.size() == 1) { decided[g.values] = left[0]; taken.insert(left[0]); any = true; } }
	}
	for (Group& g : open) { const auto d = decided.find(g.values); if (d != decided.end()) g.s->own.push_back(d->second); else g.s->unclear.insert(g.s->unclear.end(), g.values.begin(), g.values.end()); }
}

/** Whether the statement only fills temporary values, which ones, and which it reads. */
void weigh(Statement& s, const WhatDoes& does)
{
	const std::vector<Line>& L = s.lines; if (L.empty()) return; const size_t to = targetOf(L); if (to ? L[to].value.empty() : callOf(L[0].text).empty() && say(L[0]) != "Context") return;
	for (const std::string& c : s.calls) { const Does d = does(c); if (d == Does::Act) return; s.random |= d == Does::Random; }
	for (const Line& l : L) if (l.target >= 0) return;
	std::set<std::string> w(s.own.begin(), s.own.end()), r; w.insert(s.unclear.begin(), s.unclear.end()); if (to) w.insert(L[to].value); if (w.empty()) return;
	for (size_t i = to + 1; i < L.size(); ++i) if (!L[i].value.empty() && std::find(s.own.begin(), s.own.end(), L[i].value) == s.own.end()) r.insert(L[i].value);
	s.writes.assign(w.begin(), w.end()); s.reads.assign(r.begin(), r.end()); s.calm = true;
}

/** Sites for the debugger do nothing. */
bool isDebugSite(const std::vector<Line>& l) { if (l.size() != 1) return false; const std::string t = say(l[0]); return starts(t, 0, ".. ") || starts(t, 0, "<<< BREAKPOINT"); }
bool isJump(const Statement& s) { return s.lines.size() == 1 && starts(say(s.lines[0]), 0, "Jump to offset ") && s.lines[0].target >= 0; }
bool isEnd(const Statement& s) { const std::string t = s.lines.empty() ? std::string() : say(s.lines[0]); return starts(t, 0, "Return expression") || starts(t, 0, "Computed Jump") || starts(t, 0, "EX_EndOfScript") || starts(t, 0, "if (FlowStack.Num())"); }

Program read(const std::string& text, const WhatDoes& does)
{
	Program p; Statement* now = nullptr; std::vector<std::map<long, long>> aliases; std::vector<long> waiting;       // from a site for the debugger to the statement after it
	auto close = [&] { if (now && isDebugSite(now->lines)) { waiting.push_back(now->at); p.back().steps.pop_back(); } else if (now) { for (long w : waiting) aliases.back()[w] = now->at; waiting.clear(); } now = nullptr; };
	for (size_t a = 0; a < text.size();)
	{
		size_t e = text.find('\n', a); if (e == std::string::npos) e = text.size(); std::string l = text.substr(a, e - a); a = e + 1; if (!l.empty() && l.back() == '\r') l.pop_back();
		if (l.find_first_not_of(" \t") == std::string::npos) continue;
		if (starts(l, 0, "== ") && l.size() > 6 && l.compare(l.size() - 6, 6, " bytes") == 0) { close(); waiting.clear(); p.emplace_back(); aliases.emplace_back(); p.back().name = l.substr(3, l.rfind(", ") - 3); continue; }
		if (p.empty()) continue;
		if (p.back().name == Inputs) { p.back().inputs.push_back(l); continue; }
		if (starts(l, 0, "Label_0x")) { close(); p.back().steps.emplace_back(); now = &p.back().steps.back(); now->at = std::strtol(l.c_str() + 8, nullptr, 16); continue; }
		if (!now) continue;
		std::string c = callOf(l); if (starts(c, 0, "::")) c = objectOf(now->lines, l) + c; if (!c.empty()) now->calls.push_back(c);
		// The number that an event hands to the event graph is the place where it starts.
		if (now->lines.size() && now->calls.size() && now->calls.back().find("::ExecuteUbergraph_") != std::string::npos && callOf(now->lines.back().text) == now->calls.back())
		{
			const size_t n = l.find("literal int32 "); if (n != std::string::npos) { p.back().entry = std::strtol(l.c_str() + n + 14, nullptr, 10); l.erase(n + 14); }
		}
		now->lines.push_back(readLine(l));
	}
	close();
	for (Function& f : p) sortResults(f);
	for (size_t f = 0; f < p.size(); ++f) for (Statement& s : p[f].steps) { for (Line& l : s.lines) if (l.target >= 0) { const auto at = aliases[f].find(l.target); if (at != aliases[f].end()) l.target = at->second; } weigh(s, does); }
	// Events can start at a site for the debugger too.
	for (size_t u = 0; u < p.size(); ++u) if (starts(p[u].name, 0, "ExecuteUbergraph")) for (Function& f : p) { const auto at = aliases[u].find(f.entry); if (at != aliases[u].end()) f.entry = at->second; }
	return p;
}

bool isEventGraph(const Function& f) { return starts(f.name, 0, "ExecuteUbergraph"); }

using Marks = std::unordered_map<std::string, uint64_t>;
uint64_t mix(uint64_t h, uint64_t v) { h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2); h *= 0xff51afd7ed558ccdull; return h ^ (h >> 33); }
uint64_t mix(uint64_t h, const std::string& s) { uint64_t v = 1469598103934665603ull; for (char c : s) { v ^= static_cast<unsigned char>(c); v *= 1099511628211ull; } return mix(h, v); }
uint64_t markOf(const Statement& s, const Marks& marks) { uint64_t h = s.lines.size(); for (const Line& l : s.lines) { h = mix(h, l.text); if (!l.value.empty()) h = mix(h, marks.find(l.value)->second); } return h; }

/** A mark for every temporary value that says what fills it and what reads it, and what fills and reads those, and so on. Two values with the same name, apart
 *  from the number, get the same mark only when nothing tells them apart. It does not matter in which order the statements stand. */
Marks marksOf(const Function& f)
{
	Marks marks; for (const Statement& s : f.steps) for (const Line& l : s.lines) if (!l.value.empty()) marks.emplace(l.value, mix(0, plain(l.value)));
	size_t kinds = 0;
	for (int round = 0; round < 64; ++round)
	{
		Marks sum; for (const Statement& s : f.steps) { const uint64_t h = markOf(s, marks); for (size_t i = 0; i < s.lines.size(); ++i) if (!s.lines[i].value.empty()) sum[s.lines[i].value] += mix(h, i); }
		std::set<uint64_t> all; for (auto& m : marks) { m.second = mix(m.second, sum[m.first]); all.insert(m.second); } if (all.size() == kinds) break; kinds = all.size();
	}
	return marks;
}

/** Every statement of a run only works something out. They are sorted by their marks, as far as they do not need each other. The places stay, the contents move. */
void settle(const std::vector<Statement*>& s, const Marks& marks)
{
	const size_t n = s.size(); if (n < 2) return; std::vector<std::vector<char>> need(n, std::vector<char>(n, 0)); std::vector<uint64_t> key(n); std::vector<size_t> dice;
	auto both = [](const std::vector<std::string>& a, const std::vector<std::string>& b) { for (const std::string& x : a) if (std::binary_search(b.begin(), b.end(), x)) return true; return false; };
	for (size_t j = 0; j < n; ++j)
	{
		const Statement& S = *s[j]; for (size_t i = 0; i < j; ++i) need[j][i] = both(s[i]->writes, S.reads) || both(s[i]->writes, S.writes) || both(s[i]->reads, S.writes);
		key[j] = markOf(S, marks); if (S.random) { for (size_t i : dice) need[j][i] = 1; dice.push_back(j); }      // one random number after another: their order counts
	}
	std::vector<Statement> out; std::vector<char> used(n, 0);
	for (size_t round = 0; round < n; ++round)
	{
		size_t best = n; for (size_t j = 0; j < n; ++j) { if (used[j]) continue; bool free = true; for (size_t i = 0; i < j && free; ++i) free = !need[j][i] || used[i]; if (free && (best == n || key[j] < key[best])) best = j; }
		used[best] = 1; out.push_back(*s[best]);
	}
	for (size_t i = 0; i < n; ++i) { out[i].at = s[i]->at; *s[i] = std::move(out[i]); }
}

/** Finds the runs along the way the program takes, not along the listing: whether a block follows directly or after a jump makes no difference. */
void loosen(Program& p)
{
	for (Function& f : p)
	{
		std::vector<Statement>& S = f.steps; if (S.empty()) continue; std::unordered_map<long, size_t> at; for (size_t i = 0; i < S.size(); ++i) at.emplace(S[i].at, i);
		const size_t none = S.size(); std::vector<int> ways(S.size() + 1, 0);
		auto real = [&](long o) { for (size_t turn = 0; turn <= S.size(); ++turn) { const auto i = at.find(o); if (i == at.end()) return none; if (!isJump(S[i->second])) return i->second; o = S[i->second].lines[0].target; } return none; };
		auto next = [&](size_t i) { return isEnd(S[i]) || i + 1 >= S.size() ? none : real(S[i + 1].at); };
		++ways[real(S[0].at)]; if (isEventGraph(f)) for (const Function& e : p) if (e.entry >= 0) ++ways[real(e.entry)];
		for (size_t i = 0; i < S.size(); ++i) if (!isJump(S[i])) { ++ways[next(i)]; for (const Line& l : S[i].lines) if (l.target >= 0) ++ways[real(l.target)]; }
		const Marks marks = marksOf(f); std::vector<char> inside(S.size() + 1, 0); auto joins = [&](size_t i, size_t n) { return n != none && n != i && S[i].calm && S[n].calm && ways[n] == 1; };      // there is no other way to n
		for (size_t i = 0; i < S.size(); ++i) if (!isJump(S[i]) && joins(i, next(i))) inside[next(i)] = 1;
		for (size_t i = 0; i < S.size(); ++i) if (S[i].calm && !inside[i]) { std::vector<Statement*> run = {&S[i]}; for (size_t k = i, n = next(i); joins(k, n) && run.size() < S.size(); k = n, n = next(k)) run.push_back(&S[n]); settle(run, marks); }
	}
}

/** The program as a list of steps, in the order in which they are reached. */
using Names = std::unordered_map<std::string, size_t>;
std::vector<std::string> follow(const Program& p, const Function& f, Names& names, const Names* frame)
{
	std::vector<std::string> out; const std::vector<Statement>& S = f.steps; if (S.empty()) return f.inputs;
	std::unordered_map<long, size_t> at; for (size_t i = 0; i < S.size(); ++i) at.emplace(S[i].at, i);
	struct Start { std::string name; long at; }; std::vector<Start> todo; std::unordered_map<size_t, size_t> seen;
	auto write = [&](const Statement& s, std::vector<long>& to)
	{
		std::string t;
		for (const Line& l : s.lines)
		{
			t.append(l.text, 0, l.gap); if (l.target >= 0) { to.push_back(l.target); t += "<" + std::to_string(to.size()) + ">"; }
			if (!l.value.empty())
			{
				t += plain(l.value) + '#'; if (!l.slot) t += std::to_string(names.emplace(l.value, names.size()).first->second);
				else { const auto n = frame ? frame->find(l.value) : Names::const_iterator(); t += frame && n != frame->end() ? std::to_string(n->second) : "unused"; }
			}
			t.append(l.text, l.gap, std::string::npos); t += '\n';
		}
		return t;
	};
	if (isEventGraph(f))
	{
		// Up to the computed jump every event does the same: it puts the end of the graph on the stack.
		std::vector<long> ends; std::string head; for (const Statement& s : S) { head += write(s, ends); if (isEnd(s)) break; }
		out.push_back("head " + head); for (size_t i = ends.size(); i-- > 0;) todo.push_back({"end " + std::to_string(i), ends[i]});
		std::map<std::string, long> events; for (const Function& e : p) if (e.entry >= 0) events.emplace(e.name, e.entry);
		for (auto e = events.rbegin(); e != events.rend(); ++e) todo.push_back({"event " + e->first, e->second});
	}
	else todo.push_back({"start", S[0].at});
	std::vector<char> reached(S.size(), 0);
	while (!todo.empty())
	{
		const Start from = todo.back(); todo.pop_back(); out.push_back("--- " + from.name); long o = from.at; std::set<long> jumps;
		while (true)
		{
			const auto found = at.find(o); if (found == at.end()) { out.push_back("a jump to nowhere"); break; }
			const size_t i = found->second; const Statement& s = S[i]; reached[i] = 1;
			if (isJump(s)) { if (!jumps.insert(o).second) { out.push_back("an endless jump"); break; } o = s.lines[0].target; continue; }      // it only says where the next block lies
			const auto again = seen.find(i); if (again != seen.end()) { out.push_back("on with step " + std::to_string(again->second)); break; }
			const size_t number = seen.size(); seen.emplace(i, number); std::vector<long> to; out.push_back(write(s, to));
			for (size_t k = to.size(); k-- > 0;) todo.push_back({"from " + std::to_string(number) + "." + std::to_string(k + 1), to[k]});
			if (isEnd(s) || i + 1 >= S.size()) break;
			o = S[i + 1].at;
		}
	}
	// What nothing reaches does not matter while it runs, but it should not come or go either.
	std::vector<std::string> rest; for (size_t i = 0; i < S.size(); ++i) if (!reached[i] && !isJump(S[i]) && !isEnd(S[i])) { std::string t; for (const Line& l : S[i].lines) t += l.text.substr(0, l.gap) + plain(l.value) + l.text.substr(l.gap) + '\n'; rest.push_back(t); }
	std::sort(rest.begin(), rest.end()); for (std::string& r : rest) out.push_back("never reached " + r);
	return out;
}

bool sameSteps(const Program& a, const Program& b, ProgramCheck& r)
{
	auto lists = [](const Program& p) { return std::any_of(p.begin(), p.end(), [](const Function& f) { return f.name == Inputs; }); }; const bool inputs = lists(a) && lists(b);       // older listings do not have them
	auto sorted = [inputs](const Program& p) { std::vector<const Function*> l; for (const Function& f : p) if (inputs || f.name != Inputs) l.push_back(&f); std::sort(l.begin(), l.end(), [](const Function* x, const Function* y) { return isEventGraph(*x) != isEventGraph(*y) ? isEventGraph(*x) : x->name < y->name; }); return l; };
	const auto A = sorted(a), B = sorted(b); Names fa, fb;
	for (size_t i = 0; i < std::max(A.size(), B.size()); ++i)
	{
		if (i >= A.size() || i >= B.size() || A[i]->name != B[i]->name) { r.function = i < A.size() ? A[i]->name : B[i]->name; r.before = i < A.size() ? A[i]->name : "nothing"; r.after = i < B.size() ? B[i]->name : "nothing"; return false; }
		Names na, nb; const std::vector<std::string> x = follow(a, *A[i], na, &fa), y = follow(b, *B[i], nb, &fb); if (isEventGraph(*A[i])) { fa = na; fb = nb; }
		if (x == y) continue;
		size_t k = 0; while (k < x.size() && k < y.size() && x[k] == y[k]) ++k;
		r.function = A[i]->name; r.before = k < x.size() ? x[k] : "nothing"; r.after = k < y.size() ? y[k] : "nothing"; return false;
	}
	return true;
}
}

ProgramCheck comparePrograms(const std::string& before, const std::string& after, const WhatDoes& does)
{
	ProgramCheck r; const std::string x = steady(before), y = steady(after); if (x == y) return r;
	Program a = read(x, does), b = read(y, does); if (a.empty() || b.empty()) { r.same = Sameness::Different; r.before = a.empty() ? "no functions" : "functions"; r.after = b.empty() ? "no functions" : "functions"; return r; }
	if (sameSteps(a, b, r)) { r.same = Sameness::Steps; return r; }
	loosen(a); loosen(b); ProgramCheck l; if (sameSteps(a, b, l)) { l.same = Sameness::Values; return l; }
	l.same = Sameness::Different; return l;
}

Does whatDoes(const std::string& listing, const WhatDoes& does)
{
	const Program p = read(listing, does); if (p.empty()) return Does::Act; bool random = false;
	for (const Function& f : p) for (const Statement& s : f.steps)
	{
		for (const std::string& c : s.calls) { const Does d = does(c); if (d == Does::Act) return Does::Act; random |= d == Does::Random; }
		if (s.calm || isJump(s) || isEnd(s) || s.lines.empty()) continue;
		const std::string h = say(s.lines[0]); if (!starts(h, 0, "Jump to offset ") && !starts(h, 0, "FlowStack.Push(") && !starts(h, 0, "if (!condition)") && !targetOf(s.lines)) return Does::Act;
	}
	return random ? Does::Random : Does::Calculate;
}
}
