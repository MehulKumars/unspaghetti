// A graph as plain text, so that a test or a bug report can carry one.
//   graph [flow]                                             flow: no execution line (material, animation, Niagara, sound)
//   node x y w h flags rank calls font \t title \t gist      flags: c comment, e event, f entry, s splitter, r reroute, l locked, o ours, -
//   pin node flags y \t label                                flags: o out, x exec, h hidden, -
//   wire from to
#pragma once
#include "Unspaghetti/Core.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

inline bool readGraph(std::istream& in, unspaghetti::Graph& g)
{
	std::string line;
	while (std::getline(in, line))
	{
		if (!line.empty() && line.back() == '\r') line.pop_back();
		std::vector<std::string> f; { std::stringstream s(line); std::string a; while (std::getline(s, a, '\t')) f.push_back(a); } if (f.empty()) continue;
		std::stringstream s(f[0]); std::string kind, flags; s >> kind;
		auto has = [&](char c) { return flags.find(c) != std::string::npos; };
		if (kind == "graph") { g = unspaghetti::Graph(); s >> flags; g.flow = flags == "flow"; }
		else if (kind == "end") return true;
		else if (kind == "node")
		{
			unspaghetti::Node n; int rank = 7; s >> n.x >> n.y >> n.w >> n.h >> flags >> rank >> n.calls >> n.font; n.rank = unspaghetti::Rank(rank);
			n.comment = has('c'); n.event = has('e'); n.entry = has('f'); n.splitter = has('s'); n.reroute = has('r'); n.locked = has('l'); n.ours = has('o');
			if (f.size() > 1) n.title = f[1];
			if (f.size() > 2) n.gist = f[2];
			g.addNode(n);
		}
		else if (kind == "pin") { int node = 0; double y = 0; s >> node >> flags >> y; const int p = g.addPin(node, has('o'), has('x'), y, f.size() > 1 ? f[1] : ""); g.pins[size_t(p)].hidden = has('h'); }
		else if (kind == "wire") { int a = 0, b = 0; s >> a >> b; g.addWire(a, b); }
	}
	return false;
}

inline void writeGraph(std::ostream& out, const unspaghetti::Graph& g)
{
	out << (g.flow ? "graph flow\n" : "graph\n");
	for (const unspaghetti::Node& n : g.nodes)
	{
		std::string f; const std::pair<bool, char> all[] = {{n.comment, 'c'}, {n.event, 'e'}, {n.entry, 'f'}, {n.splitter, 's'}, {n.reroute, 'r'}, {n.locked, 'l'}, {n.ours, 'o'}}; for (const auto& a : all) if (a.first) f += a.second;
		out << "node " << n.x << " " << n.y << " " << n.w << " " << n.h << " " << (f.empty() ? "-" : f) << " " << int(n.rank) << " " << n.calls << " " << n.font << "\t" << n.title << "\t" << n.gist << "\n";
	}
	for (const unspaghetti::Pin& p : g.pins) out << "pin " << p.node << " " << (p.out || p.exec || p.hidden ? std::string(p.out ? "o" : "") + (p.exec ? "x" : "") + (p.hidden ? "h" : "") : "-") << " " << p.y << "\t" << p.label << "\n";
	for (const unspaghetti::Wire& w : g.wires) out << "wire " << w.from << " " << w.to << "\n";
	out << "end\n";
}

/** Comments of which a node hides a part of the text. */
inline int coveredTexts(const unspaghetti::Graph& g)
{
	int covered = 0;
	for (const unspaghetti::Node& c : g.nodes) if (c.comment && !c.title.empty() && c.w > 0)
	{
		int longest = 0, letters = 0, lines = 0; const double room = std::max(40.0, c.w - 20), wide = c.font * .74; auto close = [&] { lines += std::max(1, int(std::ceil(letters * wide / room))); longest = std::max(longest, letters); letters = 0; };
		for (unsigned char l : c.title) { if (l == '\n') close(); else if (l != '\r' && (l & 0xC0) != 0x80) ++letters; } close();
		const double right = c.x + 10 + std::min(room, longest * wide), bottom = c.y + 7 + lines * c.font * 1.33; bool hit = false;
		for (const unspaghetti::Node& k : g.nodes) hit = hit || (!k.comment && k.x < right && c.x + 10 < k.x + k.w && k.y < bottom && c.y + 7 < k.y + k.h);
		covered += hit;
	}
	return covered;
}
