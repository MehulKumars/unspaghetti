// Random graphs, and everything the README promises checked on each of them.
#include "GraphFile.h"
#include "Unspaghetti/Core.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace unspaghetti;
static int failures = 0, checks = 0;
static uint32_t seedNow = 0;
#define CHECK(c, ...) do { ++checks; if (!(c)) { if (++failures <= 20) { std::printf("FAILED seed %u line %d: %s  ", seedNow, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } } while (0)

struct Dice { uint32_t s; uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; } int to(int n) { return int(next() % uint32_t(n)); } bool one(int n) { return to(n) == 0; } };

/** A messy graph: events, branches, sequences, loops, shared variables, hand-made boxes, things nobody calls. */
static Graph mess(uint32_t seed, int steps)
{
	Dice d{seed * 2654435761u + 1}; Graph g; const int span = 400 + int(std::sqrt(double(steps)) * 260); std::vector<int> freeOut, execIn, dataOut;
	auto put = [&](Node n) { n.x = d.to(span) - span / 2; n.y = d.to(span) - span / 2; return g.addNode(n); };
	for (int i = 0; i < steps; ++i)
	{
		Node n; n.w = 120 + d.to(300); n.gist = "Step " + std::to_string(i); const bool start = i == 0 || d.one(18); const int outs = start ? 1 : d.one(9) ? 2 + d.to(6) : d.one(5) ? 2 : 1, ins = d.to(5), data = d.to(3);
		n.event = start; n.rank = start ? Rank(d.to(7)) : Rank::Other; n.splitter = outs > 2; n.title = start ? "Event " + std::to_string(i) : ""; n.h = 40 + 25 * std::max(outs + data, 1 + ins); const int k = put(n);
		if (!start) { const int p = g.addPin(k, false, true, 44); execIn.push_back(p); if (!freeOut.empty() && !d.one(25)) { const size_t f = freeOut.size() - 1 - size_t(d.to(int(std::min<size_t>(3, freeOut.size())))); g.addWire(freeOut[f], p); freeOut.erase(freeOut.begin() + std::ptrdiff_t(f)); } }
		for (int o = 0; o < outs; ++o) freeOut.push_back(g.addPin(k, true, true, 44 + 25 * o, "Out " + std::to_string(o)));
		for (int o = 0; o < data; ++o) dataOut.push_back(g.addPin(k, true, false, 44 + 25 * (outs + o)));
		for (int q = 0; q < ins; ++q)
		{
			const int p = g.addPin(k, false, false, 69 + 25 * q); if (d.one(3)) continue;
			if (!dataOut.empty() && d.one(2)) { g.addWire(dataOut[size_t(d.to(int(dataOut.size())))], p); continue; }
			Node h; h.w = 60 + d.to(160); h.h = d.one(3) ? 74 : 34; h.reroute = d.one(12); if (h.reroute) { h.w = 42; h.h = 24; } const int e = put(h); const int o = g.addPin(e, true, false, h.h / 2); g.addWire(o, p); dataOut.push_back(o);
			if (h.h > 40 && !dataOut.empty()) { const int r = g.addPin(e, false, false, 44); const int from = dataOut[size_t(d.to(int(dataOut.size())))]; if (g.pins[size_t(from)].node < e) g.addWire(from, r); }
		}
	}
	for (int i = 0; i < steps / 10; ++i) if (!freeOut.empty() && !execIn.empty()) g.addWire(freeOut[size_t(d.to(int(freeOut.size())))], execIn[size_t(d.to(int(execIn.size())))]);   // joins and loops
	for (int i = 0; i < steps / 12; ++i) { Node c; c.comment = true; c.w = 200 + d.to(1200); c.h = 120 + d.to(900); c.title = "Note " + std::to_string(i); c.locked = d.one(6); c.ours = d.one(9); put(c); }
	return g;
}

/** A messy material: values that feed later values into a few outputs, shared inputs, boxes, leftovers. */
static Graph messFlow(uint32_t seed, int size)
{
	Dice d{seed * 2246822519u + 3}; Graph g; g.flow = true; const int span = 400 + int(std::sqrt(double(size)) * 240); std::vector<int> outs; const bool marked = !d.one(6);
	for (int i = 0; i < size; ++i)
	{
		Node n; const bool last = i == size - 1 || d.one(40); const int ins = last ? 1 + d.to(9) : d.one(3) ? 0 : 1 + d.to(4), out = last ? 0 : d.one(5) ? 5 : 1; n.entry = last && marked; n.reroute = !last && d.one(14);
		n.w = 80 + d.to(220); n.h = 36 + 24 * std::max(ins, out) + (d.one(4) ? 100 : 0); n.x = d.to(span); n.y = d.to(span); n.title = "Node " + std::to_string(i); const int k = g.addNode(n);
		for (int p = 0; p < ins; ++p) { const int q = g.addPin(k, false, false, 40 + 24 * p); if (outs.empty() || d.one(4)) continue; const int most = int(outs.size()); g.addWire(outs[size_t(d.one(3) ? d.to(most) : most - 1 - d.to(std::min(6, most)))], q); }
		for (int p = 0; p < out; ++p) outs.push_back(g.addPin(k, true, false, 40 + 24 * p));
	}
	for (int i = 0; i < size / 9; ++i) { Node c; c.comment = true; c.w = 200 + d.to(900); c.h = 120 + d.to(700); c.x = d.to(span); c.y = d.to(span); c.title = "Note " + std::to_string(i) + (d.one(4) ? " with a rather long text that needs room" : ""); c.locked = d.one(6); c.ours = d.one(9); g.addNode(c); }
	return g;
}

static bool same(const std::vector<Point>& a, const std::vector<Point>& b) { if (a.size() != b.size()) return false; for (size_t i = 0; i < a.size(); ++i) if (std::fabs(a[i].x - b[i].x) > 1e-6 || std::fabs(a[i].y - b[i].y) > 1e-6) return false; return true; }

/** Reroute points as the editor would connect them: every wire still ends where it did, and looks the way it was planned. */
static void checkKnots(const Graph& g, const std::vector<Route>& routes)
{
	const Knots k = knots(g, routes); CHECK(k.last.size() == g.wires.size(), "%d", int(k.last.size())); std::vector<const Route*> way(g.wires.size(), nullptr); for (const Route& r : routes) way[size_t(r.wire)] = &r;
	std::vector<int> users(k.points.size(), 0), left(k.points.size(), 0);
	auto from = [&](const Knot& q) { return q.before < 0 ? wireStart(g, Wire{q.pin, 0}) : k.points[size_t(q.before)].at; };
	for (size_t i = 0; i < k.points.size(); ++i) { const Knot& q = k.points[i]; CHECK(q.before < int(i) && (q.before < 0 || k.points[size_t(q.before)].pin == q.pin), "point %d hangs on %d", int(i), q.before); if (q.before >= 0) { ++users[size_t(q.before)]; left[size_t(q.before)] += q.at.x < from(k.points[size_t(q.before)]).x; } }
	for (size_t i = 0; i < g.wires.size(); ++i)
	{
		std::vector<Point> p; int at = k.last[i]; if (at >= 0) { ++users[size_t(at)]; left[size_t(at)] += wireEnd(g, g.wires[i]).x < from(k.points[size_t(at)]).x; CHECK(k.points[size_t(at)].pin == g.wires[i].from, "wire %d hangs on another pin", int(i)); }
		for (; at >= 0; at = k.points[size_t(at)].before) p.insert(p.begin(), k.points[size_t(at)].at);
		bool as = p.size() == (way[i] ? way[i]->points.size() : 0); for (size_t j = 0; as && j < p.size(); ++j) as = std::fabs(p[j].x - way[i]->points[j].x) < 1 && std::fabs(p[j].y - way[i]->points[j].y) < 1; CHECK(as, "wire %d takes another way", int(i));
	}
	for (size_t i = 0; i < k.points.size(); ++i) CHECK(users[i] > 0 && (left[i] == 0 || left[i] == users[i]), "point %d: %d wires, %d of them turn back", int(i), users[i], left[i]);
}

static void check(const Graph& g, const Options& o)
{
	const Result r = tidy(g, o); const Graph h = applied(g, r); const Metrics m = measure(h, r.routes, o.wires), was = measure(g);
	CHECK(r.pos.size() == g.nodes.size(), "%d", int(r.pos.size()));
	for (const Point& p : r.pos) CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::fabs(p.x) < 1e7 && std::fabs(p.y) < 1e7, "%f %f", p.x, p.y);
	bool locked = false; for (const Node& n : g.nodes) locked |= n.comment && n.locked;
	if (!locked) CHECK(m.overlaps == 0, "%d overlaps", m.overlaps);
	if (!locked && o.keepComments) CHECK(m.boxCuts == 0, "%d boxes cut something", m.boxCuts);
	// Nothing is added to or taken from the graph: same nodes, same wires, only boxes come on top.
	CHECK(h.wires.size() == g.wires.size() && h.pins.size() == g.pins.size(), "wires %d", int(h.wires.size()));
	int mine = 0, kept = 0; for (const Node& n : g.nodes) mine += n.comment && !n.ours; for (const Box& b : r.boxes) if (b.comment >= 0) { ++kept; CHECK(b.title == g.nodes[size_t(b.comment)].title, "text changed"); }
	if (o.keepComments) CHECK(kept == mine, "%d of %d", kept, mine);
	// Wires on a lane are in plain sight and run level or upright.
	if (o.wires != Wires::Leave)
	{
		int behind = 0; for (int i : m.hiddenWires) for (const Route& a : r.routes) behind += a.wire == i;
		if (!locked) CHECK(behind * 50 <= int(r.routes.size()), "%d of %d lanes behind a node", behind, int(r.routes.size()));
		if (o.wires == Wires::Straight) for (const Route& a : r.routes)
		{
			std::vector<Point> l{wireStart(h, h.wires[size_t(a.wire)])}; l.insert(l.end(), a.points.begin(), a.points.end()); l.push_back(wireEnd(h, h.wires[size_t(a.wire)])); bool right = true;
			for (size_t i = 0; i + 1 < l.size(); ++i) right = right && (std::fabs(l[i].x - l[i + 1].x) < 1 || std::fabs(l[i].y - l[i + 1].y) < 1); CHECK(right, "slanted lane");
		}
	}
	if (o.wires == Wires::Points) checkKnots(h, r.routes);
	if (o.wires == Wires::Straight && was.wires > 40 && !g.flow) CHECK(m.hidden <= was.hidden, "hidden %d -> %d", was.hidden, m.hidden);
	// The same graph gives the same result, and a second tidy changes nothing.
	const Result again = tidy(g, o); CHECK(same(r.pos, again.pos), "not repeatable");
	if (o.keepComments && !locked)
	{
		Graph clean = h; for (Node& n : clean.nodes) if (n.ours) { n.w = n.h = 0; } const Result twice = tidy(clean, o); int moved = 0; for (size_t i = 0; i < g.nodes.size(); ++i) if (!g.nodes[i].comment) moved += std::fabs(twice.pos[i].x - r.pos[i].x) > .5 || std::fabs(twice.pos[i].y - r.pos[i].y) > .5;
		CHECK(moved == 0 || (mine > 0 && !g.flow), "%d nodes moved by the second tidy", moved);
	}
	// Without an execution line a box keeps every node it held, and a wire runs backwards only where boxes feed each other both ways.
	if (g.flow && o.keepComments) for (size_t k = 0; k < g.nodes.size(); ++k)
	{
		const Node& a = g.nodes[k]; if (a.comment) continue; int own = -1; double least = 1e18;
		for (size_t c = 0; c < g.nodes.size(); ++c) { const Node& b = g.nodes[c]; if (b.comment && !b.ours && b.x - 4 <= a.x && b.y - 4 <= a.y && a.x + std::min(60.0, a.w) <= b.x + b.w + 4 && a.y + std::min(20.0, a.h) <= b.y + b.h + 4 && b.w * b.h < least) { least = b.w * b.h; own = int(c); } }
		if (own < 0 || locked) continue;
		const Node &b = h.nodes[size_t(own)], &q = h.nodes[k]; CHECK(b.x <= q.x && b.y <= q.y && q.x + q.w <= b.x + b.w && q.y + q.h <= b.y + b.h, "node %d fell out of its box", int(k));
	}
	bool boxes = false; for (const Node& n : g.nodes) boxes |= n.comment && !n.ours; if (g.flow && !boxes) CHECK(m.backwards == 0, "%d backwards", m.backwards);
	// A locked box keeps its inside.
	for (size_t c = 0; c < g.nodes.size(); ++c)
	{
		const Node& b = g.nodes[c]; if (!b.comment || !b.locked || b.ours) continue; const Point d{r.pos[c].x - b.x, r.pos[c].y - b.y}; bool nested = false; for (const Node& k : g.nodes) nested |= &k != &b && k.comment && k.locked && !k.ours; if (nested) continue;
		for (size_t k = 0; k < g.nodes.size(); ++k) { const Node& n = g.nodes[k]; if (n.comment || n.x < b.x || n.y < b.y || n.x + n.w > b.x + b.w || n.y + n.h > b.y + b.h) continue; CHECK(std::fabs(r.pos[k].x - n.x - d.x) < 1 && std::fabs(r.pos[k].y - n.y - d.y) < 1, "node %d moved inside a locked box", int(k)); }
	}
}

/** One event of a graph: it stays in its place, nothing lies on it afterwards, and what makes room does so as a whole. */
static void checkEvent(const Graph& g, int node, const Options& o)
{
	const Result r = tidyEvents(g, {node}, o); const Graph h = applied(g, r); CHECK(r.pos.size() == g.nodes.size(), "%d", int(r.pos.size())); CHECK(h.wires.size() == g.wires.size(), "%d", int(h.wires.size()));
	std::vector<Point> by(g.nodes.size()); int moved = 0; for (size_t i = 0; i < g.nodes.size(); ++i) { by[i] = Point{r.pos[i].x - g.nodes[i].x, r.pos[i].y - g.nodes[i].y}; CHECK(std::fabs(by[i].x) < 40000 && std::fabs(by[i].y) < 40000, "node %d went %f %f", int(i), by[i].x, by[i].y); moved += std::fabs(by[i].x) > .5 || std::fabs(by[i].y) > .5; }
	int hand = 0, kept = 0; for (const Node& n : g.nodes) hand += n.comment && !n.ours && n.w > 0; for (const Box& b : r.boxes) if (b.comment >= 0) { kept += !g.nodes[size_t(b.comment)].ours; CHECK(b.title == g.nodes[size_t(b.comment)].title, "text changed"); }
	if (o.keepComments) CHECK(kept == hand, "%d of %d boxes", kept, hand);
	const std::vector<int> event = eventOf(g, node, o); CHECK(r.again == int(event.size()), "%d nodes laid out, the event has %d", r.again, int(event.size())); if (event.empty()) { CHECK(moved == 0, "%d nodes moved without an event", moved); return; }
	std::vector<char> in(g.nodes.size(), 0); for (int k : event) in[size_t(k)] = 1; int on = 0;
	for (int k : event) for (size_t i = 0; i < g.nodes.size(); ++i) { const Node &a = h.nodes[size_t(k)], &b = h.nodes[i]; if (b.comment || int(i) == k || (in[i] && int(i) < k) || a.reroute || b.reroute) continue; on += a.x + 3 < b.x + b.w - 3 && b.x + 3 < a.x + a.w - 3 && a.y + 3 < b.y + b.h - 3 && b.y + 3 < a.y + a.h - 3; }
	CHECK(on == 0, "%d nodes lie on the event", on);
	const Result twice = tidyEvents(h, {node}, o); int again = 0; for (size_t i = 0; i < g.nodes.size(); ++i) again += !g.nodes[i].comment && (std::fabs(twice.pos[i].x - r.pos[i].x) > .5 || std::fabs(twice.pos[i].y - r.pos[i].y) > .5); if (!hand) CHECK(again == 0, "%d nodes moved by the second tidy of an event", again);
}

/** Somebody works in a tidy graph: new nodes are dropped anywhere, also on the boxes of other events, and connected. After every one the graph has to be as good as before. */
static void checkWork(const Graph& mess, const Options& o, uint32_t seed)
{
	Dice d{seed * 3266489917u + 5}; Graph g = applied(mess, tidy(mess, o)); const Metrics first = measure(g);
	for (int turn = 0; turn < 6; ++turn)
	{
		std::vector<char> used(g.pins.size(), 0); for (const Wire& w : g.wires) used[size_t(w.from)] = 1;
		std::vector<int> open; for (size_t p = 0; p < g.pins.size(); ++p) if (g.pins[p].out && g.pins[p].exec && !used[p] && !eventOf(g, g.pins[p].node, o).empty()) open.push_back(int(p));
		if (open.empty()) return;
		const int from = open[size_t(d.to(int(open.size())))]; const Node& at = g.nodes[size_t(g.pins[size_t(from)].node)]; const double x = at.x + d.to(1200) - 300, y = at.y + d.to(1200) - 600;
		Node n; n.w = 120 + d.to(200); n.h = 90 + 24 * d.to(3); n.x = x; n.y = y; n.title = "New"; const int k = g.addNode(n), in = g.addPin(k, false, true, 44), value = g.addPin(k, false, false, 69); g.addPin(k, true, true, 44); if (d.one(3)) g.addPin(k, true, true, 69);
		Node h; h.w = 90 + d.to(100); h.h = 34; h.x = x - d.to(400); h.y = y + d.to(200) - 100; const int e = g.addNode(h), out = g.addPin(e, true, false, 17); g.addWire(from, in); g.addWire(out, value);
		int head = -1; for (int i : eventOf(g, k, o)) if (g.nodes[size_t(i)].event && head < 0) head = i;
		const Result r = tidyEvents(g, {k}, o); const Graph t = applied(g, r); const Metrics m = measure(t); CHECK(m.overlaps <= first.overlaps, "turn %d: %d overlaps, %d before", turn, m.overlaps, first.overlaps);
		CHECK(m.boxCuts <= first.boxCuts, "turn %d: %d borders run through something, %d before", turn, m.boxCuts, first.boxCuts);
		if (head >= 0) CHECK(std::fabs(r.pos[size_t(head)].x - g.nodes[size_t(head)].x) < 1 && std::fabs(r.pos[size_t(head)].y - g.nodes[size_t(head)].y) < 1, "turn %d: the event went %f %f", turn, r.pos[size_t(head)].x - g.nodes[size_t(head)].x, r.pos[size_t(head)].y - g.nodes[size_t(head)].y);
		g = t;
	}
}

/** A wide, tall node with a list of outputs, like a Timeline. The second step of an output reads so many values that they reach back under the node. */
static Graph wideList(uint32_t seed)
{
	Dice d{seed * 40503u + 7}; Graph g; auto put = [&](double w, double h) { Node n; n.w = w; n.h = h; n.x = d.to(2000); n.y = d.to(1500); n.gist = "Step " + std::to_string(g.nodes.size()); return g.addNode(n); };
	const int e = put(180, 70); g.nodes[size_t(e)].event = true; g.nodes[size_t(e)].title = "Event"; const int go = g.addPin(e, true, true, 44); const int outs = 2 + d.to(4), k = put(200 + d.to(260), 120 + 30 * outs); g.nodes[size_t(k)].splitter = true; g.addWire(go, g.addPin(k, false, true, 44));
	for (int o = 0; o < outs; ++o)
	{
		int from = g.addPin(k, true, true, 44 + 26 * o, "Out " + std::to_string(o));
		for (int s = 0; s < 2 + d.to(4); ++s)
		{
			const int in = 1 + d.to(3), q = put(90 + d.to(200), 60 + 26 * in); g.addWire(from, g.addPin(q, false, true, 44)); from = g.addPin(q, true, true, 44); if (!s) continue;
			for (int i = 0; i < in; ++i) { int to = g.addPin(q, false, false, 70 + 26 * i); for (int len = d.to(6); len-- > 0;) { const int p = put(120 + d.to(160), 36 + d.to(50)); g.addWire(g.addPin(p, true, false, 18), to); to = g.addPin(p, false, false, 18); } }
		}
	}
	return g;
}

int main(int c, char** v)
{
	const int rounds = c > 1 ? std::atoi(v[1]) : 300;
	{ Graph g; check(g, Options()); Node n; n.w = n.h = 50; g.addNode(n); check(g, Options()); }          // nothing, one node
	for (int i = 0; i < rounds; ++i)
	{
		seedNow = uint32_t(i + 1); const Graph g = mess(seedNow, 3 + i % 90); Options o; o.wires = Wires(i % 4); check(g, o);
		if (i % 5 == 0) { o.eventBoxes = i % 2 == 0; o.sectionBoxes = !o.eventBoxes; o.neverRunsBox = i % 4 == 0; o.grid = i % 3 ? 16 : 1; o.wrap = i % 4 ? 3000 : 0; o.columns = i % 4; o.allWiresStraight = i % 2 != 0; check(g, o); }
	}
	for (int i = 0; i < rounds; ++i) { seedNow = uint32_t(300001 + i); Options o; o.wires = Wires(i % 4); o.grid = i % 7 ? 16 : 1; check(wideList(seedNow), o); }
	for (int i = 0; i < rounds; ++i) { seedNow = uint32_t(100001 + i); Options o; o.wires = Wires(i % 4); o.grid = i % 7 ? 16 : 1; o.neverRunsBox = i % 4 != 0; o.plainWires = o.wires == Wires::Leave && i % 8; check(messFlow(seedNow, 2 + i % 80), o); }
	for (int i = 0; i < rounds; ++i)
	{
		seedNow = uint32_t(200001 + i); Options o; o.wires = Wires(i % 4); o.grid = i % 5 ? 16 : 1; const Graph g = i % 3 ? mess(seedNow, 3 + i % 90) : messFlow(seedNow, 2 + i % 80); const int k = int((uint32_t(i) * 7919u) % g.nodes.size()); checkEvent(g, k, o);
		// In a graph that is tidy already there is nothing to do.
		bool plain = true; for (const Node& n : g.nodes) plain = plain && !(n.comment && !n.ours); if (!plain || g.flow) continue;
		checkWork(g, o, seedNow);
		const Graph h = applied(g, tidy(g, o)); const Result r = tidyEvents(h, {k}, o); int moved = 0; for (size_t q = 0; q < g.nodes.size(); ++q) moved += !g.nodes[q].comment && (std::fabs(r.pos[q].x - h.nodes[q].x) > .5 || std::fabs(r.pos[q].y - h.nodes[q].y) > .5); CHECK(moved == 0, "%d nodes of a tidy graph moved", moved);
	}
	{
		// Where the editor draws the wires, the layout has to keep them in sight: fewer hide than without that aim, and it is still the same with a second tidy.
		int before = 0, plain = 0, seen = 0; Options o; o.wires = Wires::Leave; Options p = o; p.plainWires = true;
		for (int i = 0; i < 60; ++i) { seedNow = uint32_t(600001 + i); const Graph g = messFlow(seedNow, 10 + i); before += measure(g).hidden; plain += measure(applied(g, tidy(g, o))).hidden; seen += measure(applied(g, tidy(g, p))).hidden; }
		std::printf("curves of the editor: hidden wires %d -> %d, with room for them %d\n", before, plain, seen); CHECK(seen * 10 < plain * 9, "%d of %d", seen, plain);
	}
	{ const Graph m = messFlow(9, 900); const auto t = std::chrono::steady_clock::now(); const Result r = tidy(m); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); const Metrics a = measure(m), b = measure(applied(m, r), r.routes, Wires::Straight); std::printf("flow: %d nodes and %d wires in %.0f ms: hidden wires %d -> %d, crossings %d -> %d, overlaps %d -> %d, score %d -> %d\n", a.nodes, a.wires, ms, a.hidden, b.hidden, a.crossings, b.crossings, a.overlaps, b.overlaps, a.score, b.score); }
	for (int i = 0; i < 40; ++i)      // a long comment round one small node: its text needs more room than the node, on the right or above, also with a neighbour in the row
	{
		seedNow = uint32_t(500001 + i); Graph g; auto put = [&](double x, double w) { Node n; n.x = x; n.w = w; n.h = 90; n.gist = "Step"; return g.addNode(n); }; int from = -1; const int at = 1 + i % 4;
		for (int k = 0; k < 5; ++k) { const int q = put(k * 700.0, 120 + 10 * (i % 9)); if (!k) g.nodes[size_t(q)].event = true; else g.addWire(from, g.addPin(q, false, true, 44)); from = g.addPin(q, true, true, 44); }
		Node c; c.comment = true; c.x = at * 700 - 20; c.y = -60; c.w = 600; c.h = 200; c.title = std::string(size_t(20 + i), 'x'); g.addNode(c); check(g, Options()); const Graph h = applied(g, tidy(g)); CHECK(coveredTexts(h) == 0, "%d letters round step %d", 20 + i, at);
	}
	{
		// One value for the first and the last of three events, and between them a wide one: the wire has to go all the way round it.
		int hidden = 0; for (int steps = 8; steps < 20; ++steps)
		{
			seedNow = uint32_t(700001 + steps); Graph g; auto put = [&](double w, double h) { Node n; n.x = 40.0 * double(g.nodes.size()); n.w = w; n.h = h; n.gist = "Step"; return g.addNode(n); }; const int value = put(220, 60), read = g.addPin(value, true, false, 18);
			for (int e = 0; e < 3; ++e)
			{
				const int start = put(160, 60); g.nodes[size_t(start)].event = true; g.nodes[size_t(start)].title = "Event number " + std::to_string(e); int from = g.addPin(start, true, true, 44); const int list = e == 1 ? put(140, 130) : -1; if (list >= 0) { g.nodes[size_t(list)].splitter = true; g.addWire(from, g.addPin(list, false, true, 44)); }
				for (int row = 0; row < (e == 1 ? 3 : 1); ++row) { if (list >= 0) from = g.addPin(list, true, true, 44 + 26 * row); for (int k = 0; k < (e == 1 ? steps : 4); ++k) { const int q = put(150 + 37 * (g.nodes.size() * 7 % 11), 160); g.addWire(from, g.addPin(q, false, true, 44)); from = g.addPin(q, true, true, 44); if (e != 1 && k == 2) g.addWire(read, g.addPin(q, false, false, 90)); } }
			}
			check(g, Options()); const Result r = tidy(g); hidden += measure(applied(g, r), r.routes, Wires::Straight).hidden;
		}
		CHECK(hidden == 0, "%d wires hide behind a wide event", hidden);
	}
	{
		Metrics a, b; a.score = 80; b.score = 82; CHECK(worthIt(a, b, 0) && worthIt(a, b, 2) && !worthIt(a, b, 3), "points"); a.overlaps = 1; CHECK(worthIt(a, b, 3), "an overlap is gone"); b.hidden = 1; CHECK(!worthIt(a, b, 1) && worthIt(a, b, 0), "a wire more is hidden");
		const Graph g = mess(5, 60), h = applied(g, tidy(g)), again = applied(h, tidy(h)); CHECK(worthIt(measure(g), measure(h), 3), "a mess is worth it"); CHECK(!worthIt(measure(h), measure(again), 1), "a tidy graph is not");
	}
	seedNow = 0; const Graph big = mess(77, 1100); const auto t = std::chrono::steady_clock::now(); const Result r = tidy(big); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); const Metrics a = measure(big), b = measure(applied(big, r), r.routes, Wires::Straight);
	std::printf("%d nodes and %d wires in %.0f ms: hidden wires %d -> %d, crossings %d -> %d, overlaps %d -> %d, score %d -> %d\n", a.nodes, a.wires, ms, a.hidden, b.hidden, a.crossings, b.crossings, a.overlaps, b.overlaps, a.score, b.score);
	CHECK(ms < 60000, "%.0f ms", ms); std::printf("%d checks, %d failed\n", checks, failures); return failures ? 1 : 0;
}
