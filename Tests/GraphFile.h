// A graph as plain text, so that a test or a bug report can carry one.
//   graph [flow]                                             flow: no execution line (material, animation, Niagara, sound)
//   node x y w h flags rank calls font \t title \t gist      flags: c comment, e event, f entry, s splitter, r reroute, l locked, o ours, -
//   pin node flags y \t label                                flags: o out, x exec, h hidden, -
//   wire from to
#pragma once
#include "Unspaghetti/Core.h"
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
