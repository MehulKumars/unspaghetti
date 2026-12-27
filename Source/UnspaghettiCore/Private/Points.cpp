// Lanes as real reroute points, for people who open the Blueprint without this plugin. Every point is a node in the graph,
// so there should be few of them: only wires that would hide behind nodes get any, points that change nothing are left out,
// and the wires of one output pin share theirs.
#include "Internal.h"
#include <map>
#include <tuple>

namespace unspaghetti
{
Knots knots(const Graph& g, const std::vector<Route>& routes)
{
	Knots k; k.last.assign(g.wires.size(), -1); std::map<std::tuple<int, int, long long, long long, bool>, int> known;
	for (const Route& r : routes)
	{
		if (r.wire < 0 || size_t(r.wire) >= g.wires.size()) continue;
		const Wire& w = g.wires[size_t(r.wire)]; int before = -1; Point from = wireStart(g, w); const Point end = wireEnd(g, w);
		for (size_t i = 0; i < r.points.size(); ++i)
		{
			// The editor bends a wire by the direction in which it goes on from a point. Two wires that go on in different directions cannot share it.
			const Point p = r.points[i], next = i + 1 < r.points.size() ? r.points[i + 1] : end; const bool turned = next.x < from.x;
			const auto f = known.emplace(std::make_tuple(w.from, before, std::llround(p.x), std::llround(p.y), turned), int(k.points.size()));
			if (f.second) k.points.push_back(Knot{p, w.from, before});
			before = f.first->second; from = p;
		}
		k.last[size_t(r.wire)] = before;
	}
	return k;
}
}
