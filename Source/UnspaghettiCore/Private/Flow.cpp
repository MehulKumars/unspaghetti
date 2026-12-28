// Graphs without an execution line: materials, animation, Niagara, sound. Values run left to right into an output.
// Every node gets a column by its distance from the output, long wires get a free strip between the nodes, and every
// hand-made box is laid out as one piece, so it always keeps what it holds.
#include "Internal.h"
#include <functional>
#include <map>
#include <set>
#include <tuple>

namespace unspaghetti
{
namespace
{
constexpr double Side = 28, Strip = 14, Outer = 48, OuterHead = 128, BoxGap = 44;

/** How firmly a long wire is kept level, and the room beside it and between the columns. Where Unreal draws the wires, a level wire with some room is all that keeps it in plain sight. */
struct Room { double level = 2, beside = 14, wide = 1; };

/** Something that stands in one column: a node, a finished box, or the place where a wire enters or leaves a box. */
struct Item { double w = 0, h = 0; int id = -1; bool gate = false; };
struct Edge { int from, to; double fy, ty; int pin; };       // items, heights inside them, the output pin the wire starts at

/** A finished box, relative to its own corner. */
struct Piece
{
	double w = 0, h = 0, font = 0;
	std::vector<std::pair<int, Point>> at;                   // nodes and boxes inside
	std::unordered_map<int, double> out, in;                 // output pin -> height at which its wire crosses the border
};

/** Columns, order and heights of things that hang together. */
class Columns
{
public:
	Columns(const std::vector<Item>& items, const std::vector<Edge>& edges, const Options& options, const Room& space) : I(items), E(edges), o(options), room(space), n(items.size()) {}

	std::vector<Point> run(double& w, double& h)
	{
		direct(); rank(); strips(); order(); heights(); return place(w, h);
	}

private:
	struct Spot { int item; double w, h; int col; double y; int at; };                    // item -1 = strip for a long wire
	struct Arc { int l, r; double ly, ry; double weight; };                               // left spot feeds right spot
	const std::vector<Item>& I; const std::vector<Edge>& E; const Options& o; const Room room; const size_t n;
	std::vector<char> back; std::vector<int> seq, col; std::vector<Spot> S; std::vector<Arc> A;
	std::vector<std::vector<int>> colOf, toRight, toLeft;                                 // spots of a column; arcs of a spot
	static size_t u(int i) { return size_t(i); }

	/** Boxes can feed each other both ways. As few wires as possible run backwards (Eades, Lin, Smyth). */
	void direct()
	{
		std::vector<std::vector<int>> out(n), in(n); std::vector<int> od(n, 0), id(n, 0); back.assign(E.size(), 0);
		for (size_t e = 0; e < E.size(); ++e) { if (E[e].from == E[e].to) { back[e] = 1; continue; } out[u(E[e].from)].push_back(E[e].to); in[u(E[e].to)].push_back(E[e].from); ++od[u(E[e].from)]; ++id[u(E[e].to)]; }
		std::vector<char> gone(n, 0); std::vector<int> head, tail; size_t left = n;
		auto take = [&](int k) { gone[u(k)] = 1; --left; for (int v : out[u(k)]) --id[u(v)]; for (int v : in[u(k)]) --od[u(v)]; };
		while (left)
		{
			for (bool any = true; any;)
			{
				any = false;
				for (size_t i = 0; i < n; ++i) if (!gone[i] && !od[i]) { tail.push_back(int(i)); take(int(i)); any = true; }
				for (size_t i = 0; i < n; ++i) if (!gone[i] && !id[i]) { head.push_back(int(i)); take(int(i)); any = true; }
			}
			int best = -1; for (size_t i = 0; i < n; ++i) if (!gone[i] && (best < 0 || od[i] - id[i] > od[u(best)] - id[u(best)])) best = int(i);
			if (best >= 0) { head.push_back(best); take(best); }
		}
		seq = head; seq.insert(seq.end(), tail.rbegin(), tail.rend());
		std::vector<int> when(n, 0); for (size_t i = 0; i < n; ++i) when[u(seq[i])] = int(i);
		for (size_t e = 0; e < E.size(); ++e) if (when[u(E[e].from)] >= when[u(E[e].to)]) back[e] = 1;
	}

	/** Column 0 is the output on the right. A node stands as close to its readers as they allow. */
	void rank()
	{
		std::vector<std::vector<int>> out(n), in(n); col.assign(n, 0);
		for (size_t e = 0; e < E.size(); ++e) if (!back[e]) { out[u(E[e].from)].push_back(E[e].to); in[u(E[e].to)].push_back(E[e].from); }
		for (size_t i = n; i-- > 0;) for (int v : out[u(seq[i])]) col[u(seq[i])] = std::max(col[u(seq[i])], col[u(v)] + 1);
		// The end of the longest chain stays at the right, short side outputs move next to what feeds them.
		for (int turn = 0; turn < 8; ++turn)
		{
			bool moved = false;
			for (size_t j = 0; j < n; ++j)
			{
				const int k = seq[turn % 2 ? j : n - 1 - j]; if (I[u(k)].gate) continue; int c = col[u(k)];
				if (out[u(k)].size() > in[u(k)].size()) { c = 0; for (int v : out[u(k)]) c = std::max(c, col[u(v)] + 1); }
				else if (in[u(k)].size() > out[u(k)].size()) { c = 1 << 30; for (int v : in[u(k)]) c = std::min(c, col[u(v)] - 1); }
				if (c != col[u(k)]) { col[u(k)] = c; moved = true; }
			}
			if (!moved) break;
		}
		// Wires that leave or enter the box do so at its very edge.
		int most = 0; bool gates = false; for (size_t i = 0; i < n; ++i) { if (!I[i].gate) most = std::max(most, col[i]); else gates = true; }
		if (gates) for (size_t i = 0; i < n; ++i) col[i] = !I[i].gate ? col[i] + 1 : in[i].empty() ? most + 2 : 0;
	}

	int spot(int item, double w, double h, int c) { S.push_back(Spot{item, w, h, c, 0, 0}); toRight.emplace_back(); toLeft.emplace_back(); return int(S.size()) - 1; }
	void arc(int l, int r, double ly, double ry, double weight) { A.push_back(Arc{l, r, ly, ry, weight}); toRight[u(l)].push_back(int(A.size()) - 1); toLeft[u(r)].push_back(int(A.size()) - 1); }

	/** All wires of one output share the strip that leads past the columns in between. */
	void strips()
	{
		for (size_t i = 0; i < n; ++i) spot(int(i), I[i].w, I[i].h, col[i]);
		std::map<std::pair<int, int>, std::vector<const Edge*>> pins; for (size_t e = 0; e < E.size(); ++e) if (!back[e]) pins[{E[e].from, E[e].pin}].push_back(&E[e]);
		for (auto& p : pins)
		{
			const int from = p.first.first; int far = col[u(from)]; for (const Edge* e : p.second) far = std::min(far, col[u(e->to)]);
			std::vector<int> chain(size_t(col[u(from)] - far + 1), -1); chain[0] = from; int l = from; double ly = p.second[0]->fy;
			for (int c = col[u(from)] - 1; c > far; --c) { const int d = spot(-1, 0, Strip, c); arc(l, d, ly, Strip / 2, l == from ? room.level : 8); chain[size_t(col[u(from)] - c)] = d; l = d; ly = Strip / 2; }
			for (const Edge* e : p.second) { const int k = chain[size_t(col[u(from)] - col[u(e->to)] - 1)]; arc(k, e->to, k == from ? e->fy : Strip / 2, e->ty, k == from ? 1 : room.level); }
		}
		int most = 0; for (const Spot& s : S) most = std::max(most, s.col);
		colOf.assign(size_t(most) + 1, std::vector<int>());
		for (auto& v : toLeft) std::stable_sort(v.begin(), v.end(), [&](int a, int b) { return A[u(a)].ry < A[u(b)].ry; });
		for (auto& v : toRight) std::stable_sort(v.begin(), v.end(), [&](int a, int b) { return A[u(a)].ly < A[u(b)].ly; });
	}

	double key(int s, double y) const { return S[u(s)].at + (S[u(s)].h > 0 ? .98 * std::max(0.0, std::min(1.0, y / S[u(s)].h)) : 0); }
	void number(std::vector<int>& c) { for (size_t i = 0; i < c.size(); ++i) S[u(c[i])].at = int(i); }

	long long crossings(size_t c) const       // between column c and the one on its right
	{
		std::vector<std::pair<double, double>> v; for (int s : colOf[c]) for (int a : toRight[u(s)]) v.push_back({key(s, A[u(a)].ly), key(A[u(a)].r, A[u(a)].ry)});
		std::sort(v.begin(), v.end()); std::vector<double> r, t; for (auto& p : v) r.push_back(p.second); t.resize(r.size()); long long k = 0;
		// Inversions, counted while sorting. Wires that share an end do not cross there: they are sorted by the other end.
		for (size_t w = 1; w < r.size(); w *= 2) for (size_t b = 0; b + w < r.size(); b += 2 * w)
		{
			size_t i = b, j = b + w, q = b; const size_t m = b + w, e = std::min(b + 2 * w, r.size());
			while (i < m || j < e) { if (j >= e || (i < m && r[i] <= r[j])) t[q++] = r[i++]; else { k += (long long)(m - i); t[q++] = r[j++]; } }
			std::copy(t.begin() + std::ptrdiff_t(b), t.begin() + std::ptrdiff_t(e), r.begin() + std::ptrdiff_t(b));
		}
		return k;
	}
	long long allCrossings() const { long long k = 0; for (size_t c = 1; c < colOf.size(); ++c) k += crossings(c); return k; }

	void order()
	{
		// First guess: walk from the outputs to the left, inputs top to bottom. For a tree this is already free of crossings.
		std::vector<char> seen(S.size(), 0); std::vector<int> roots; for (size_t s = 0; s < S.size(); ++s) if (toRight[s].empty()) roots.push_back(int(s));
		std::stable_sort(roots.begin(), roots.end(), [&](int a, int b) { return S[u(a)].col < S[u(b)].col; });
		for (int root : roots)
		{
			std::vector<int> st{root};
			while (!st.empty()) { const int s = st.back(); st.pop_back(); if (seen[u(s)]) continue; seen[u(s)] = 1; colOf[size_t(S[u(s)].col)].push_back(s); for (size_t i = toLeft[u(s)].size(); i-- > 0;) st.push_back(A[u(toLeft[u(s)][i])].l); }
		}
		for (auto& c : colOf) number(c);
		std::vector<std::vector<int>> best = colOf; long long least = allCrossings(); std::vector<double> mid(S.size(), 0); int idle = 0;
		for (int turn = 0; turn < 24 && least > 0 && idle < 6; ++turn)
		{
			const bool left = turn % 2 == 0; const size_t m = colOf.size();
			for (size_t j = 1; j < m; ++j)
			{
				std::vector<int>& c = colOf[left ? j : m - 1 - j];
				for (int s : c)
				{
					double sum = 0, w = 0; for (int a : left ? toRight[u(s)] : toLeft[u(s)]) { const Arc& k = A[u(a)]; sum += left ? key(k.r, k.ry) : key(k.l, k.ly); ++w; }
					mid[u(s)] = w > 0 ? sum / w : S[u(s)].at;
				}
				std::stable_sort(c.begin(), c.end(), [&](int a, int b) { return mid[u(a)] < mid[u(b)]; }); number(c);
			}
			const long long k = allCrossings(); if (k < least) { least = k; best = colOf; idle = 0; } else ++idle;
		}
		colOf = best; for (auto& c : colOf) number(c);
		// Then neighbours change places wherever that helps.
		for (int turn = 0; turn < 6 && least > 0; ++turn)
		{
			bool better = false;
			for (size_t c = 0; c < colOf.size(); ++c) for (size_t i = 0; i + 1 < colOf[c].size(); ++i)
			{
				const int a = colOf[c][i], b = colOf[c][i + 1]; long long now = 0, then = 0;
				auto count = [&](const std::vector<int>& x, const std::vector<int>& y, bool right) { for (int p : x) for (int q : y) { const double e = right ? key(A[u(p)].r, A[u(p)].ry) : key(A[u(p)].l, A[u(p)].ly), f = right ? key(A[u(q)].r, A[u(q)].ry) : key(A[u(q)].l, A[u(q)].ly); now += e > f; then += e < f; } };
				count(toRight[u(a)], toRight[u(b)], true); count(toLeft[u(a)], toLeft[u(b)], false);
				if (then < now) { std::swap(colOf[c][i], colOf[c][i + 1]); std::swap(S[u(a)].at, S[u(b)].at); better = true; }
			}
			if (!better) break;
		}
	}

	double gap(int a, int b) const
	{
		const Item* p = S[u(a)].item >= 0 ? &I[u(S[u(a)].item)] : nullptr; const Item* q = S[u(b)].item >= 0 ? &I[u(S[u(b)].item)] : nullptr; const bool thin = !p || p->gate, thinB = !q || q->gate;
		if (thin && thinB) return 2;
		return thin || thinB ? room.beside : std::max(12.0, o.helperGapY) + (o.grid > 1 ? o.grid : 0);
	}

	/** Level wires first: every spot goes to the middle of the heights its wires ask for, as far as the order allows. */
	void heights()
	{
		std::vector<std::vector<double>> off(colOf.size());
		for (size_t c = 0; c < colOf.size(); ++c) { double y = 0; for (size_t i = 0; i < colOf[c].size(); ++i) { if (i) y += S[u(colOf[c][i - 1])].h + gap(colOf[c][i - 1], colOf[c][i]); off[c].push_back(y); S[u(colOf[c][i])].y = y; } }
		typedef std::vector<std::pair<double, double>> Wish; struct Group { Wish w; double at; size_t first; };
		auto middle = [](Wish& w) { std::sort(w.begin(), w.end()); double sum = 0, half = 0; for (auto& p : w) sum += p.second; for (auto& p : w) { half += p.second; if (half * 2 >= sum) return p.first; } return w.empty() ? 0.0 : w.back().first; };
		const int turns = 14;
		for (int turn = 0; turn < turns; ++turn)
		{
			const bool left = turn % 2 == 0; const bool both = turn >= 4; const size_t m = colOf.size();
			for (size_t j = 0; j < m; ++j)
			{
				const size_t c = left ? j : m - 1 - j; const std::vector<int>& k = colOf[c]; std::vector<Group> G;
				for (size_t i = 0; i < k.size(); ++i)
				{
					const Spot& s = S[u(k[i])]; Wish w;
					if (both || left) for (int a : toRight[u(k[i])]) w.push_back({S[u(A[u(a)].r)].y + A[u(a)].ry - A[u(a)].ly - off[c][i], A[u(a)].weight * (left ? 1.5 : 1)});
					if (both || !left) for (int a : toLeft[u(k[i])]) w.push_back({S[u(A[u(a)].l)].y + A[u(a)].ly - A[u(a)].ry - off[c][i], A[u(a)].weight * (left ? 1 : 1.5)});
					if (w.empty()) w.push_back({s.y - off[c][i], .01});
					Group g{std::move(w), 0, i}; g.at = middle(g.w); G.push_back(std::move(g));
					while (G.size() > 1 && G.back().at < G[G.size() - 2].at) { Group t = std::move(G.back()); G.pop_back(); G.back().w.insert(G.back().w.end(), t.w.begin(), t.w.end()); G.back().at = middle(G.back().w); }
				}
				for (size_t q = 0; q < G.size(); ++q) for (size_t i = G[q].first; i < (q + 1 < G.size() ? G[q + 1].first : k.size()); ++i) S[u(k[i])].y = G[q].at + off[c][i];
			}
		}
	}

	std::vector<Point> place(double& w, double& h)
	{
		std::vector<double> right(colOf.size(), 0), wide(colOf.size(), 0); double lo = 1e18, hi = -1e18, x = 0;
		for (size_t c = 0; c < colOf.size(); ++c) for (int s : colOf[c]) { wide[c] = std::max(wide[c], S[u(s)].w); lo = std::min(lo, S[u(s)].y); hi = std::max(hi, S[u(s)].y + S[u(s)].h); }
		for (size_t c = 0; c < colOf.size(); ++c)
		{
			if (c)
			{
				// Room for the upright parts of the wires between the two columns.
				std::set<std::pair<int, int>> bent; for (int s : colOf[c]) for (int a : toRight[u(s)]) if (std::fabs(S[u(s)].y + A[u(a)].ly - S[u(A[u(a)].r)].y - A[u(a)].ry) > 9) bent.insert({s, int(A[u(a)].ly)});
				const bool edge = wide[c] <= 0 || wide[c - 1] <= 0; x -= std::max(edge ? 20.0 : o.gapX * room.wide, std::min(420.0, 28 + o.laneGap * double(bent.size())));
			}
			right[c] = x; x -= wide[c];
		}
		std::vector<Point> p(n); for (const Spot& s : S) if (s.item >= 0) p[u(s.item)] = Point{right[size_t(s.col)] - s.w - x, s.y - lo};
		w = -x; h = hi > lo ? hi - lo : 0; return p;
	}
};

class Flow
{
public:
	Flow(const Graph& graph, const Options& options, const Room& space = Room()) : g(graph), o(options), room(space), n(graph.nodes.size()) {}

	Result run()
	{
		R.pos.resize(n); R.neverRuns.assign(n, 0); for (size_t i = 0; i < n; ++i) R.pos[i] = Point{g.nodes[i].x, g.nodes[i].y};
		nest(); unused(); top(); if (o.wires != Wires::Leave) R.routes = route(applied(g, R), o); return std::move(R);
	}

private:
	const Graph& g; const Options& o; const Room room; const size_t n; Result R;
	std::vector<char> use; std::vector<int> up; std::vector<std::vector<int>> kids; std::vector<Piece> piece; std::vector<char> frozen;
	const Node& N(int i) const { return g.nodes[size_t(i)]; }
	int nodeOf(int pin) const { return g.pins[size_t(pin)].node; }

	/** Every node belongs to the smallest box round it, every box to the smallest box round it. A locked box comes before any other that overlaps it. */
	void nest()
	{
		use.assign(n, 0); up.assign(n, -1); kids.assign(n + 1, {}); piece.resize(n); frozen.assign(n, 0); std::vector<int> box;
		for (size_t i = 0; i < n; ++i) { const Node& a = g.nodes[i]; if (a.comment) { if (!a.ours && a.w > 0 && o.keepComments) { box.push_back(int(i)); use[i] = 1; } } else use[i] = 1; }
		std::stable_sort(box.begin(), box.end(), [&](int a, int b) { return N(a).w * N(a).h < N(b).w * N(b).h; });
		std::vector<int> partly(n, 0);
		auto take = [&](int i, int c) { int& now = up[size_t(i)]; if (now < 0 || (frozen[size_t(c)] && !frozen[size_t(now)])) now = c; };
		for (size_t a = box.size(); a-- > 0;)
		{
			const int k = box[a]; const Rect q = at(N(k)); for (size_t b = a + 1; b < box.size(); ++b) { const Rect r = at(N(box[b])); if (inside(q, Rect{r.x0 - 4, r.y0 - 4, r.x1 + 4, r.y1 + 4})) take(k, box[b]); }
			frozen[size_t(k)] = N(k).locked || (up[size_t(k)] >= 0 && frozen[size_t(up[size_t(k)])]);
		}
		for (size_t i = 0; i < n; ++i) if (use[i] && !N(int(i)).comment) for (int c : box) if (holds(N(c), N(int(i)))) take(int(i), c);
		for (size_t i = 0; i < n; ++i) if (use[i] && !N(int(i)).comment) for (int c : box) if (holds(N(c), N(int(i)))) { int p = up[i]; while (p >= 0 && p != c) p = up[size_t(p)]; if (p < 0) partly[size_t(c)] = 1; }
		for (int c : box) R.commentsPartly += partly[size_t(c)];
		for (size_t i = 0; i < n; ++i) if (use[i]) kids[size_t(up[i] + 1)].push_back(int(i));
	}

	/** Nodes from which no wire leads to an output of the graph. Without an output nothing can be said. */
	void unused()
	{
		std::vector<std::vector<int>> in(n); for (const Wire& w : g.wires) in[size_t(nodeOf(w.to))].push_back(nodeOf(w.from));
		std::vector<char> seen(n, 0); std::vector<int> st; for (size_t i = 0; i < n; ++i) if (use[i] && g.nodes[i].entry) { st.push_back(int(i)); seen[i] = 1; }
		if (st.empty()) return;
		while (!st.empty()) { const int k = st.back(); st.pop_back(); for (int v : in[size_t(k)]) if (!seen[size_t(v)]) { seen[size_t(v)] = 1; st.push_back(v); } }
		for (size_t i = 0; i < n; ++i) R.neverRuns[i] = use[i] && !g.nodes[i].comment && !seen[i];
	}

	/** Which child of box c holds node k; c itself is -1 for the whole graph. */
	int childOf(int c, int k) const { while (k >= 0 && up[size_t(k)] != c) k = up[size_t(k)]; return k; }

	struct Part { std::vector<int> ids; std::vector<Point> at; double w = 0, h = 0; std::unordered_map<int, double> out, in; bool dead = false; Rect was; };

	/** Everything directly inside box c, split into parts that are not connected with each other. */
	std::vector<Part> parts(int c)
	{
		const std::vector<int>& k = kids[size_t(c + 1)]; std::vector<Item> items; std::unordered_map<int, int> index;
		for (int i : k) { Item t; t.id = i; if (N(i).comment) { build(i); t.w = piece[size_t(i)].w; t.h = piece[size_t(i)].h; } else { t.w = N(i).w; t.h = N(i).h; } index[i] = int(items.size()); items.push_back(t); }
		std::vector<Edge> edges; std::unordered_map<int, int> outGate, inGate; std::set<std::tuple<int, int, int, int>> known;
		auto gate = [&](std::unordered_map<int, int>& m, int pin) { auto f = m.find(pin); if (f != m.end()) return f->second; Item t; t.gate = true; t.h = Strip; items.push_back(t); return m[pin] = int(items.size()) - 1; };
		for (const Wire& w : g.wires)
		{
			const int a = nodeOf(w.from), b = nodeOf(w.to); if (!use[size_t(a)] || !use[size_t(b)]) continue;
			const int i = childOf(c, a), j = childOf(c, b); if ((i < 0 && j < 0) || i == j) continue;
			const double fy = i < 0 ? Strip / 2 : i == a ? g.pins[size_t(w.from)].y : piece[size_t(i)].out[w.from], ty = j < 0 ? Strip / 2 : j == b ? g.pins[size_t(w.to)].y : piece[size_t(j)].in[w.from];
			const int f = i < 0 ? gate(inGate, w.from) : index[i], t = j < 0 ? gate(outGate, w.from) : index[j];
			if (known.insert(std::make_tuple(f, t, w.from, int(ty * 8))).second) edges.push_back(Edge{f, t, fy, ty, w.from});
		}
		std::vector<int> set(items.size()); for (size_t i = 0; i < set.size(); ++i) set[i] = int(i);
		std::function<int(int)> root = [&](int i) { while (set[size_t(i)] != i) i = set[size_t(i)] = set[size_t(set[size_t(i)])]; return i; };
		for (const Edge& e : edges) set[size_t(root(e.from))] = root(e.to);
		std::map<int, std::vector<int>> groups; std::vector<int> first; for (size_t i = 0; i < items.size(); ++i) { auto& v = groups[root(int(i))]; if (v.empty()) first.push_back(root(int(i))); v.push_back(int(i)); }
		std::vector<Part> P;
		for (int r : first)
		{
			const std::vector<int>& m = groups[r]; std::unordered_map<int, int> local; std::vector<Item> it; for (int i : m) { local[i] = int(it.size()); it.push_back(items[size_t(i)]); }
			std::vector<Edge> ed; for (const Edge& e : edges) if (root(e.from) == r) { Edge q = e; q.from = local[e.from]; q.to = local[e.to]; ed.push_back(q); }
			Part p; const std::vector<Point> at_ = Columns(it, ed, o, room).run(p.w, p.h); p.dead = false; bool any = false, live = false;
			for (size_t i = 0; i < m.size(); ++i)
			{
				if (it[i].gate) continue;
				p.ids.push_back(it[i].id); p.at.push_back(at_[i]); const Rect q = at(N(it[i].id)); if (any) grow(p.was, q); else p.was = q;
				any = true; live |= alive(it[i].id);
			}
			p.dead = !live; for (auto& e : outGate) if (local.count(e.second)) p.out[e.first] = at_[size_t(local[e.second])].y + Strip / 2; for (auto& e : inGate) if (local.count(e.second)) p.in[e.first] = at_[size_t(local[e.second])].y + Strip / 2;
			P.push_back(std::move(p));
		}
		// The order they had: where parts stand in separate columns, column by column, else top to bottom. Unused ones stand in rows.
		std::vector<size_t> ord(P.size()); for (size_t i = 0; i < ord.size(); ++i) ord[i] = i;
		std::vector<int> major(P.size(), 0); double edge = -1e18; int now = 0; auto last = [&](size_t i) { return c < 0 && P[i].dead; };
		std::stable_sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { return P[a].was.x0 < P[b].was.x0; });
		if (c < 0) for (size_t i : ord) { if (last(i)) continue; if (P[i].was.x0 > edge + 40 && edge > -1e17) ++now; edge = std::max(edge, P[i].was.x1); major[i] = now; }
		std::stable_sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { return P[a].was.y0 < P[b].was.y0; }); edge = -1e18;
		for (size_t i : ord) if (last(i)) { if (P[i].was.y0 > edge + 20) { ++now; edge = P[i].was.y0; } major[i] = now; }
		std::stable_sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { if (last(a) != last(b)) return last(b); if (major[a] != major[b]) return major[a] < major[b]; return last(a) ? P[a].was.x0 < P[b].was.x0 : P[a].was.y0 < P[b].was.y0; });
		std::vector<Part> sorted; for (size_t i : ord) sorted.push_back(std::move(P[i]));
		return sorted;
	}

	bool alive(int id) const
	{
		if (!N(id).comment) return !R.neverRuns[size_t(id)];
		if (kids[size_t(id) + 1].empty()) return true;
		for (int k : kids[size_t(id) + 1]) if (alive(k)) return true;
		return false;
	}

	void build(int c)
	{
		Piece& p = piece[size_t(c)]; const Node& b = N(c); p.font = b.font;
		if (frozen[size_t(c)] || kids[size_t(c) + 1].empty())
		{
			// Locked boxes and notes without nodes keep their size and everything inside.
			p.w = b.w; p.h = b.h; std::vector<int> st = kids[size_t(c) + 1]; std::set<int> all;
			while (!st.empty()) { const int k = st.back(); st.pop_back(); all.insert(k); p.at.push_back({k, Point{N(k).x - b.x, N(k).y - b.y}}); piece[size_t(k)].font = N(k).font; piece[size_t(k)].w = N(k).w; piece[size_t(k)].h = N(k).h; st.insert(st.end(), kids[size_t(k) + 1].begin(), kids[size_t(k) + 1].end()); }
			for (const Wire& w : g.wires) { const int f = nodeOf(w.from), t = nodeOf(w.to); if (all.count(f) && !p.out.count(w.from)) p.out[w.from] = N(f).y - b.y + g.pins[size_t(w.from)].y; if (all.count(t)) { const double y = N(t).y - b.y + g.pins[size_t(w.to)].y; auto q = p.in.find(w.from); if (q == p.in.end() || y < q->second) p.in[w.from] = y; } }
			return;
		}
		std::vector<Part> P = parts(c); double w = 0, h = 0; for (const Part& q : P) w = std::max(w, q.w);
		const TextSize t = textSize(b.title); const double wide = std::max(160.0, w + 2 * Side); p.font = std::floor(std::max(12.0, std::min(b.font, (wide - 20) / (.74 * std::max(4, t.longest)))));
		const int lines = std::max(t.lines, int(std::ceil(t.longest * p.font * .74 / (wide - 20)))); h = barHeight(p.font, lines) + 16;
		for (size_t i = 0; i < P.size(); ++i)
		{
			const Part& q = P[i]; const double dx = wide - Side - q.w;
			for (size_t j = 0; j < q.ids.size(); ++j) add(p, q.ids[j], Point{q.at[j].x + dx, q.at[j].y + h});
			for (auto& e : q.out) p.out[e.first] = e.second + h; for (auto& e : q.in) p.in[e.first] = e.second + h;
			h += q.h + (i + 1 < P.size() ? BoxGap : Side);
		}
		p.w = wide; p.h = h;
	}
	void add(Piece& p, int id, Point at_) { p.at.push_back({id, at_}); if (N(id).comment) for (auto& e : piece[size_t(id)].at) p.at.push_back({e.first, Point{e.second.x + at_.x, e.second.y + at_.y}}); }

	void top()
	{
		std::vector<Part> P = parts(-1); if (P.empty()) return;
		size_t live = 0; while (live < P.size() && !P[live].dead) ++live;
		const bool red = o.neverRunsBox && live && live < P.size(); std::vector<Point> size; double deadW = 0, deadH = 0; std::vector<Point> in(P.size());
		for (size_t i = 0; i < live; ++i) size.push_back(Point{P[i].w, P[i].h});
		{
			// What feeds no output goes last: in rows, together.
			double x = 0, y = red ? OuterHead : 0, row = 0; const double pad = red ? Outer : 0;
			for (size_t i = live; i < P.size(); ++i) { if (x > 0 && x + P[i].w > 2600) { y += row + BoxGap; x = row = 0; } in[i] = Point{x + pad, y}; x += P[i].w + o.gapX; row = std::max(row, P[i].h); deadW = std::max(deadW, x - o.gapX + 2 * pad); }
			deadH = y + row + pad; if (live < P.size()) size.push_back(Point{deadW, deadH});
		}
		std::vector<Point> at_(size.size()); double x = 0;
		for (const auto& c : packColumns(size, o.columns)) { double y = 0, w = 0; for (int i : c) { at_[size_t(i)] = Point{x, y}; y += size[size_t(i)].y + 96; w = std::max(w, size[size_t(i)].x); } x += w + 160; }
		// The main output stays where it is, so the view does not jump.
		int main = -1; size_t most = 0; Piece all; for (size_t i = 0; i < P.size(); ++i) { const Point d = i < live ? at_[i] : Point{at_[live].x + in[i].x, at_[live].y + in[i].y}; const size_t from = all.at.size(); for (size_t j = 0; j < P[i].ids.size(); ++j) add(all, P[i].ids[j], Point{P[i].at[j].x + d.x, P[i].at[j].y + d.y}); if (all.at.size() - from > most) { most = all.at.size() - from; main = -1; double r = -1e18; for (size_t j = from; j < all.at.size(); ++j) { const int k = all.at[j].first; const double v = all.at[j].second.x + N(k).w + (N(k).entry ? 1e9 : 0); if (!N(k).comment && v > r) { r = v; main = int(j); } } } }
		Point move; if (main >= 0) move = Point{N(all.at[size_t(main)].first).x - all.at[size_t(main)].second.x, N(all.at[size_t(main)].first).y - all.at[size_t(main)].second.y}; if (o.grid > 1 && main >= 0) { const Node& a = N(all.at[size_t(main)].first); move.x += snapTo(a.x, o.grid) - a.x; move.y += snapTo(a.y, o.grid) - a.y; }
		std::unordered_map<int, Point> lock;      // a locked box moves as one, so its corner is rounded and everything inside follows
		for (auto& e : all.at)
		{
			Point p{e.second.x + move.x, e.second.y + move.y}; const int k = e.first, c = N(k).comment ? k : up[size_t(k)];
			if (c >= 0 && frozen[size_t(c)])
			{
				int f = c; while (up[size_t(f)] >= 0 && frozen[size_t(up[size_t(f)])]) f = up[size_t(f)];
				auto q = lock.find(f); if (q == lock.end()) { const Point d{p.x - (N(k).x - N(f).x), p.y - (N(k).y - N(f).y)}; q = lock.emplace(f, Point{snapTo(d.x - N(f).x, 1), snapTo(d.y - N(f).y, 1)}).first; }
				p = Point{N(k).x + q->second.x, N(k).y + q->second.y};
			}
			else if (!N(k).comment) p = Point{snapTo(p.x, o.grid), snapTo(p.y, o.grid)};
			R.pos[size_t(k)] = p;
			if (N(k).comment) { Box b; b.r = Rect{p.x, p.y, p.x + piece[size_t(k)].w, p.y + piece[size_t(k)].h}; b.title = N(k).title.empty() ? "Comment" : N(k).title; b.comment = k; b.kind = 7; b.font = piece[size_t(k)].font; for (int q = up[size_t(k)]; q >= 0; q = up[size_t(q)]) ++b.level; R.boxes.push_back(b); ++R.commentsKept; }
		}
		if (red) { Box b; b.r = Rect{at_[live].x + move.x, at_[live].y + move.y + 8, at_[live].x + move.x + deadW, at_[live].y + move.y + deadH}; b.title = b.r.w() > 300 ? "Not used: leads to no output" : "Not used"; b.kind = 5; b.font = std::floor(std::max(12.0, std::min(40.0, (b.r.w() - 20) / (.74 * double(b.title.size()))))); R.boxes.push_back(b); }
	}
};
}

Result tidyFlow(const Graph& g, const Options& o)
{
	if (!o.plainWires) return Flow(g, o).run();
	// No lanes: the curves go where the nodes send them. A few layouts, from close to roomy, and the one with the best score. The one the graph has already stays.
	Result best; long long most = -1;
	for (const Room& r : {Room{8, 14, 1}, Room{8, 50, 1}, Room{8, 50, 1.5}, Room{8, 80, 2}})
	{
		Result now = Flow(g, o, r).run(); bool has = true; for (size_t i = 0; i < g.nodes.size() && has; ++i) has = g.nodes[i].comment || (std::fabs(now.pos[i].x - g.nodes[i].x) < .5 && std::fabs(now.pos[i].y - g.nodes[i].y) < .5);
		if (has) return now;
		const Metrics m = measure(applied(g, now)); const long long good = m.score * 1000000LL + 999999 - std::min(999999, m.hidden); if (good > most) { most = good; best = std::move(now); }
	}
	return best;
}
}
