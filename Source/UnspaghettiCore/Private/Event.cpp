// tidyEvents(): one event at a time, for tidying while somebody works. The event keeps its place, only its own nodes are
// laid out again, and what would be in its way makes room as a whole. Everything else stays where it is.
#include "Internal.h"
#include <numeric>

namespace unspaghetti
{
namespace
{
constexpr double Room = 32;
constexpr int Still = 1 << 30;

/** Things that move together: an event with its boxes, a box with everything in it. */
struct Blob { std::vector<int> ids; Rect hull; int age = Still; };      // age: when it first had to move

class Around
{
public:
	Around(const Graph& graph, const Options& options) : g(graph), o(options), n(graph.nodes.size()) {}

	Result run(const std::vector<int>& nodes)
	{
		R.pos.resize(n); R.neverRuns.assign(n, 0); for (size_t i = 0; i < n; ++i) R.pos[i] = Point{g.nodes[i].x, g.nodes[i].y};
		group(); for (int k : nodes) if (k >= 0 && size_t(k) < n && team[size_t(k)] >= 0 && std::find(chosen.begin(), chosen.end(), team[size_t(k)]) == chosen.end()) chosen.push_back(team[size_t(k)]);
		std::sort(chosen.begin(), chosen.end()); content(); for (int b : chosen) layOut(b);
		makeRoom(); return finish();
	}

	std::vector<int> members(int node)
	{
		std::vector<int> all; R.neverRuns.assign(n, 0); group(); if (node >= 0 && size_t(node) < n && team[size_t(node)] >= 0) for (size_t i = 0; i < n; ++i) if (team[i] == team[size_t(node)]) all.push_back(int(i));
		return all;
	}

private:
	const Graph& g; const Options& o; const size_t n; Result R; Layout L; bool several = false;
	std::vector<int> team;                 // event of every node, -1 = none, or one that has to stay as it is
	std::vector<int> chosen;
	std::vector<char> mine;                // laid out again, boxes that hold nothing else included
	std::vector<std::vector<int>> in;      // nodes in every comment box
	std::vector<char> gone;                // boxes of an earlier tidy that are replaced
	const Node& N(int i) const { return g.nodes[size_t(i)]; }
	Rect now(int i) const { return at(N(i), R.pos[size_t(i)]); }

	void group()
	{
		team.assign(n, -1); mine.assign(n, 0); gone.assign(n, 0);
		if (g.flow)      // no events: whatever is connected
		{
			std::vector<int> set(n); std::iota(set.begin(), set.end(), 0); auto root = [&](int i) { while (set[size_t(i)] != i) i = set[size_t(i)] = set[size_t(set[size_t(i)])]; return i; };
			for (const Wire& w : g.wires) set[size_t(root(g.pins[size_t(w.from)].node))] = root(g.pins[size_t(w.to)].node);
			for (size_t i = 0; i < n; ++i) if (!g.nodes[i].comment) team[i] = root(int(i));
			for (const Node& c : g.nodes) if (c.comment && c.locked && !c.ours && c.w > 0) for (size_t i = 0; i < n; ++i) if (team[i] >= 0 && holds(c, g.nodes[i])) { const int t = team[i]; for (int& k : team) if (k == t) k = -1; }
			return;
		}
		std::vector<char> held(n, 0); if (o.keepComments) for (const Node& c : g.nodes) if (c.comment && c.locked && !c.ours && c.w > 0) for (size_t i = 0; i < n; ++i) if (holds(c, g.nodes[i])) held[i] = 1;
		L = layoutBlocks(g, o, held); several = L.blocks.size() > 1 || std::find(held.begin(), held.end(), char(1)) != held.end();
		for (size_t i = 0; i < n; ++i) if (L.placed[i] && L.blocks[size_t(L.blockOf[i])].live) team[i] = L.blockOf[i]; else if (L.placed[i]) R.neverRuns[i] = 1;
	}
	bool isMine(int k) const { return !N(k).comment && team[size_t(k)] >= 0 && std::binary_search(chosen.begin(), chosen.end(), team[size_t(k)]); }

	void content()
	{
		in.assign(n, {}); for (size_t c = 0; c < n; ++c) if (g.nodes[c].comment && g.nodes[c].w > 0) for (size_t k = 0; k < n; ++k) if (!g.nodes[k].comment && holds(g.nodes[c], g.nodes[k])) in[c].push_back(int(k));
		for (size_t k = 0; k < n; ++k) { mine[k] = isMine(int(k)); R.again += mine[k]; }
		for (size_t c = 0; c < n; ++c)
		{
			if (in[c].empty() || (!g.nodes[c].ours && (!o.keepComments || g.nodes[c].locked))) continue;
			int t = -2; bool one = true; for (int k : in[c]) { one = one && isMine(k) && (t == -2 || t == team[size_t(k)]); t = team[size_t(k)]; }
			if (one) { mine[c] = 1; team[c] = t; gone[c] = g.nodes[c].ours; }
		}
	}

	/** Lays out one event by itself. Its first node does not move. */
	void layOut(int b)
	{
		Graph s; std::vector<int> id; std::unordered_map<int, int> pin; s.flow = g.flow; const std::vector<std::string> title = g.flow ? std::vector<std::string>() : eventTitles(g, L);
		for (size_t i = 0; i < n; ++i)
		{
			if (!mine[i] || team[i] != b || gone[i]) continue;
			Node a = g.nodes[i]; const std::vector<int> pins = a.pins; a.pins.clear(); a.calls = -1; if (!g.flow && !title[i].empty()) a.title = title[i];
			const int k = s.addNode(a); id.push_back(int(i)); for (int p : pins) { const Pin& q = g.pins[size_t(p)]; pin[p] = s.addPin(k, q.out, q.exec, q.y, q.label); s.pins.back().hidden = q.hidden; }
		}
		for (const Wire& w : g.wires) { const auto from = pin.find(w.from), to = pin.find(w.to); if (from != pin.end() && to != pin.end()) s.addWire(from->second, to->second); }
		Options p = o; p.columns = 1; p.neverRunsBox = false; p.wires = Wires::Leave; p.part = several; const Result r = tidy(s, p);
		for (size_t i = 0; i < id.size(); ++i) R.pos[size_t(id[i])] = r.pos[i];
		for (Box q : r.boxes) { q.comment = q.comment < 0 ? -1 : id[size_t(q.comment)]; q.head = q.head < 0 ? -1 : id[size_t(q.head)]; R.boxes.push_back(q); }
	}

	void makeRoom()
	{
		// Hand-made boxes that hold a part of the event and something else follow both, see finish(). All others are obstacles or make room, also a box of
		// an earlier tidy round another event: a new node was only dropped on it.
		std::vector<int> set(n); std::iota(set.begin(), set.end(), 0); auto root = [&](int i) { while (set[size_t(i)] != i) i = set[size_t(i)] = set[size_t(set[size_t(i)])]; return i; };
		std::unordered_map<int, int> first; std::vector<char> use(n, 0);
		for (size_t i = 0; i < n; ++i)
		{
			if (mine[i]) continue;
			if (!g.nodes[i].comment) { use[i] = 1; const int t = g.flow ? team[i] : L.blockOf[i]; if (t >= 0) { const auto f = first.emplace(t, int(i)); set[size_t(root(int(i)))] = root(f.first->second); } continue; }
			if (g.nodes[i].w <= 0) continue;
			bool part = false, rest = false; for (int k : in[i]) (mine[size_t(k)] ? part : rest) = true; if (part && (!g.nodes[i].ours || !rest)) continue;
			use[i] = 1; for (int k : in[i]) if (!mine[size_t(k)]) set[size_t(root(int(i)))] = root(k);
			for (size_t c = 0; c < n; ++c) if (c != i && g.nodes[c].comment && g.nodes[c].w > 0 && !mine[c] && inside(at(g.nodes[c]), at(g.nodes[i]))) set[size_t(root(int(i)))] = root(int(c));
		}
		std::vector<Blob> B; std::unordered_map<int, size_t> index;
		for (size_t i = 0; i < n; ++i) if (use[i]) { const auto f = index.emplace(root(int(i)), B.size()); if (f.second) { B.emplace_back(); B.back().hull = now(int(i)); } Blob& b = B[f.first->second]; b.ids.push_back(int(i)); grow(b.hull, now(int(i))); }
		// Whoever moved first pushes, whoever comes later gives way. The event itself never gives way.
		struct Solid { Rect r; int age; double left; }; std::vector<Solid> P; double home = 1e18; int age = 0;
		for (size_t i = 0; i < n; ++i) if (mine[i] && !g.nodes[i].comment) { P.push_back({now(int(i)), 0, -1e18}); home = std::min(home, P.back().r.x0); }
		for (const Box& b : R.boxes) P.push_back({b.r, 0, -1e18});
		const size_t fixed = P.size(); if (!fixed) return;
		for (size_t turn = 0; turn < 20 * B.size() + 20; ++turn)
		{
			size_t hit = B.size(); double dx = 0, dy = 0; bool along = false;
			for (size_t i = 0; i < B.size(); ++i)
			{
				const Blob& b = B[i]; if (hit < B.size() && b.hull.y0 >= B[hit].hull.y0) continue;
				double x = -1e18, y = -1e18; bool too = false; for (int k : b.ids) { const Rect r = now(k), q{r.x0 - Room, r.y0 - Room, r.x1 + Room, r.y1 + Room}; for (const Solid& s : P) if (s.age < b.age && touch(q, s.r)) { x = std::max(x, s.r.x1); y = std::max(y, s.r.y1); too = too || s.left >= b.hull.x0 - 8; } }
				if (x > -1e17) { hit = i; along = too; dx = x + Room - b.hull.x0; dy = y + Room - b.hull.y0; }
			}
			if (hit == B.size()) break;
			// To the right together with everything that stands there, or down alone: whichever is the shorter way. To the right only when that leaves the pusher behind.
			const bool right = !along && B[hit].hull.x0 > home && dx <= dy; const double x0 = B[hit].hull.x0 - 8, d = gridUp(std::max(1.0, right ? dx : dy), o.grid);
			for (size_t i = 0; i < B.size(); ++i)
			{
				Blob& b = B[i]; if (right ? b.hull.x0 < x0 : i != hit) continue;
				for (int k : b.ids) (right ? R.pos[size_t(k)].x : R.pos[size_t(k)].y) += d;
				(right ? b.hull.x0 : b.hull.y0) += d; (right ? b.hull.x1 : b.hull.y1) += d; if (b.age == Still) b.age = ++age;
			}
			P.resize(fixed); for (const Blob& b : B) if (b.age != Still) for (int k : b.ids) P.push_back({now(k), b.age, b.hull.x0});
		}
	}

	/** Boxes round something that moved keep the same margin round it. */
	Result finish()
	{
		std::vector<int> c; for (size_t i = 0; i < n; ++i) if (g.nodes[i].comment && g.nodes[i].w > 0 && !mine[i]) c.push_back(int(i));
		std::stable_sort(c.begin(), c.end(), [&](int a, int b) { return N(a).w * N(a).h < N(b).w * N(b).h; });
		for (int i : c)
		{
			Box b; b.r = now(i); b.title = N(i).title; b.comment = i; b.kind = 7; b.font = N(i).font; bool part = false, rest = false; for (int k : in[size_t(i)]) (mine[size_t(k)] ? part : rest) = true;
			if (part && N(i).ours && !rest) continue;      // a box of an earlier tidy whose last node now belongs to the event
			if (part && !N(i).ours)
			{
				Rect was = at(N(in[size_t(i)][0])), is = now(in[size_t(i)][0]); for (int k : in[size_t(i)]) { grow(was, at(N(k))); grow(is, now(k)); }
				const Rect q = at(N(i)); b.r = Rect{is.x0 - std::max(8.0, was.x0 - q.x0), is.y0 - std::max(8.0, was.y0 - q.y0), is.x1 + std::max(8.0, q.x1 - was.x1), is.y1 + std::max(8.0, q.y1 - was.y1)};
			}
			R.pos[size_t(i)] = Point{b.r.x0, b.r.y0}; R.boxes.push_back(b); R.commentsKept += !N(i).ours;
		}
		for (const Box& b : R.boxes) if (b.comment >= 0) { R.pos[size_t(b.comment)] = Point{b.r.x0, b.r.y0}; R.commentsKept += mine[size_t(b.comment)]; }
		if (o.wires != Wires::Leave) R.routes = route(applied(g, R), o);
		return std::move(R);
	}
};
}

Result tidyEvents(const Graph& g, const std::vector<int>& nodes, const Options& o) { return Around(g, o).run(nodes); }
std::vector<int> eventOf(const Graph& g, int node, const Options& o) { return Around(g, o).members(node); }
}
