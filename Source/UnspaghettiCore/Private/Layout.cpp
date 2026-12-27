// Where every node goes. The white line runs left to right on a straight row; helpers sit left of the step
// that uses them first; other outputs go below; outputs of a Sequence or Switch are stacked like a list.
#include "Internal.h"
#include <functional>
#include <set>
#include <tuple>

namespace unspaghetti
{
int Graph::addNode(const Node& n) { nodes.push_back(n); return int(nodes.size()) - 1; }
int Graph::addPin(int node, bool out, bool exec, double y, const std::string& label)
{
	Pin p; p.node = node; p.out = out; p.exec = exec; p.y = y; p.label = label;
	pins.push_back(p);
	nodes[size_t(node)].pins.push_back(int(pins.size()) - 1);
	return int(pins.size()) - 1;
}
int Graph::addWire(int from, int to) { wires.push_back(Wire{from, to}); return int(wires.size()) - 1; }

namespace
{
struct Link { int out, in; };     // pins

struct Piece                      // a finished part of a block, relative to its first row
{
	std::vector<std::pair<int, Point>> nodes;
	std::vector<Rect> rects;
	std::vector<Section> sections;
	void shift(double dy)
	{
		for (auto& n : nodes) n.second.y += dy;
		for (auto& r : rects) { r.y0 += dy; r.y1 += dy; }
		for (auto& s : sections) { s.r.y0 += dy; s.r.y1 += dy; }
	}
	void take(Piece&& p)
	{
		nodes.insert(nodes.end(), p.nodes.begin(), p.nodes.end());
		rects.insert(rects.end(), p.rects.begin(), p.rects.end());
		for (auto& s : p.sections) sections.push_back(std::move(s));
	}
};

double top(const std::vector<Rect>& r) { double v = 1e18; for (const Rect& a : r) v = std::min(v, a.y0); return v; }
double low(const std::vector<Rect>& r) { double v = -1e18; for (const Rect& a : r) v = std::max(v, a.y1); return v; }

class Builder
{
public:
	Builder(const Graph& graph, const Options& options, const std::vector<char>& heldNodes)
		: g(graph), o(options), held(heldNodes), n(graph.nodes.size()) {}

	Layout run()
	{
		L.pos.assign(n, Point()); L.placed.assign(n, 0); L.blockOf.assign(n, -1); L.ownerOf.assign(n, -1);
		collect();
		findHeads();
		walk();
		sortByRun();
		ownHelpers();
		buildClusters();
		buildRows();
		placeColumns();
		assemble();
		return std::move(L);
	}

private:
	const Graph& g; const Options& o; const std::vector<char>& held; const size_t n;
	Layout L;
	std::vector<char> use, step;                 // node takes part / node has an exec pin
	std::vector<std::vector<Link>> next;         // exec wires leaving a step
	std::vector<std::vector<Link>> readers;      // data wires leaving a helper
	std::vector<std::vector<int>> dataIn;        // output pins that feed a node, top to bottom
	std::vector<std::vector<int>> feedPin;       // the matching input pins
	std::vector<int> heads; std::vector<char> live;
	std::vector<std::vector<Link>> kids; std::vector<Link> parLink; std::vector<int> par;
	std::vector<std::vector<int>> preds;
	std::vector<int> when, depth, topo;          // position in L.order, longest distance from the start
	std::vector<std::vector<int>> mine;          // helpers of a step
	std::vector<std::vector<std::pair<int, Point>>> cluster;
	std::vector<int> size0;                      // nodes hanging on a step, itself included
	std::vector<int> rowOf; std::vector<std::vector<int>> rows;
	std::vector<double> X, dY;
	std::vector<char> newLine;                   // step starts a new line of a wrapped row
	std::set<std::pair<int, int>> back;
	static constexpr double Far = 2600, LineGap = 96, SecPad = 30, SecHead = 90, BlockGap = 110, BlockHead = 132;

	const Node& N(int i) const { return g.nodes[size_t(i)]; }
	const Pin& P(int i) const { return g.pins[size_t(i)]; }
	double Y(int pin) const { return P(pin).y; }
	size_t u(int i) const { return size_t(i); }

	void collect()
	{
		use.assign(n, 0); step.assign(n, 0); next.resize(n); readers.resize(n); dataIn.resize(n); feedPin.resize(n);
		for (size_t i = 0; i < n; ++i) use[i] = !g.nodes[i].comment && !held[i];
		for (const Pin& p : g.pins) if (p.exec) step[u(p.node)] = 1;
		std::vector<std::vector<int>> outW(g.pins.size()), inW(g.pins.size());
		for (const Wire& w : g.wires) { outW[u(w.from)].push_back(w.to); inW[u(w.to)].push_back(w.from); }
		for (size_t i = 0; i < n; ++i)
		{
			if (!use[i]) continue;
			for (int pass = 0; pass < 2; ++pass) for (int p : g.nodes[i].pins)
			{
				if (P(p).hidden != (pass == 1)) continue;
				if (P(p).out)
				{
					for (int q : outW[u(p)])
					{
						if (!use[u(P(q).node)]) continue;
						if (P(p).exec) next[i].push_back({p, q});
						else if (!step[i]) readers[i].push_back({p, q});
					}
				}
				else if (!P(p).exec)
					for (int q : inW[u(p)]) if (use[u(P(q).node)]) { dataIn[i].push_back(q); feedPin[i].push_back(p); }
			}
		}
	}

	bool startsChain(int i) const
	{
		const Node& a = N(i); if (a.event || a.entry) return true;
		bool in = false, out = false; for (int p : a.pins) if (P(p).exec) (P(p).out ? out : in) = true;
		return out && !in;
	}

	void findHeads()
	{
		std::vector<char> has(n, 0);
		for (size_t i = 0; i < n; ++i) for (const Link& l : next[i]) has[u(P(l.in).node)] = 1;
		std::vector<int> h; bool anyEvent = false;
		for (size_t i = 0; i < n; ++i) if (use[i] && step[i] && !has[i]) { h.push_back(int(i)); anyEvent |= startsChain(int(i)); }
		live.assign(n, 0); int alive = 0;
		for (int i : h)
		{
			bool out = false; for (int p : N(i).pins) out |= P(p).exec && P(p).out;
			live[u(i)] = !anyEvent || (startsChain(i) && (!next[u(i)].empty() || N(i).entry || !out)); alive += live[u(i)];
		}
		if (!alive) for (int i : h) live[u(i)] = 1;

		// Reading order: kind of event, then column, then height. Columns only count where they do not overlap,
		// so an already tidy graph keeps its order and a messy one is read top to bottom.
		std::vector<Rect> span; std::vector<int> col(n, 0);
		{
			std::vector<int> seen(n, -1); std::vector<std::pair<Rect, int>> s;
			for (int i : h)
			{
				if (!live[u(i)]) continue;
				Rect r = at(N(i)); std::vector<int> st{i}; seen[u(i)] = i;
				// Its box from an earlier tidy also holds the values, which can stand far to the left of the event.
				for (const Node& b : g.nodes) if (b.comment && b.ours && b.w > 0 && holds(b, N(i))) grow(r, at(b));
				while (!st.empty()) { const int k = st.back(); st.pop_back(); grow(r, at(N(k))); for (const Link& l : next[u(k)]) { const int v = P(l.in).node; if (seen[u(v)] < 0) { seen[u(v)] = i; st.push_back(v); } } }
				s.push_back({r, i});
			}
			std::sort(s.begin(), s.end(), [](const std::pair<Rect, int>& a, const std::pair<Rect, int>& b) { return a.first.x0 != b.first.x0 ? a.first.x0 < b.first.x0 : a.second < b.second; });
			int c = 0; double edge = -1e18;
			for (auto& e : s) { if (e.first.x0 > edge + 40 && edge > -1e17) ++c; edge = std::max(edge, e.first.x1); col[u(e.second)] = c; }
		}
		// Events that share a hand-made box stay next to each other.
		std::vector<int> big; for (size_t i = 0; i < n; ++i) if (g.nodes[i].comment) big.push_back(int(i));
		std::stable_sort(big.begin(), big.end(), [&](int a, int b) { return N(a).w * N(a).h > N(b).w * N(b).h; });
		typedef std::tuple<int, int, double, double, int> Key;      // rank, column, y, x, box
		auto base = [&](int i) { return Key(live[u(i)] ? int(N(i).entry ? Rank::Start : N(i).rank) : 9, col[u(i)], N(i).y, N(i).x, 0); };
		std::unordered_map<int, Key> firstIn; std::vector<std::vector<int>> path(n);
		for (int c : big) for (int i : h)
		{
			const Node& b = N(c); if (!(b.x - 4 <= N(i).x && N(i).x <= b.x + b.w && b.y - 4 <= N(i).y && N(i).y <= b.y + b.h)) continue;
			path[u(i)].push_back(c); const Key k = base(i); auto f = firstIn.find(c); if (f == firstIn.end()) firstIn[c] = k; else f->second = std::min(f->second, k);
		}
		std::vector<std::vector<Key>> key(n);
		for (int i : h)
		{
			for (int c : path[u(i)]) { Key k = firstIn[c]; std::get<4>(k) = c + 1; key[u(i)].push_back(k); }
			key[u(i)].push_back(base(i));
		}
		std::stable_sort(h.begin(), h.end(), [&](int a, int b) { if (live[u(a)] != live[u(b)]) return live[u(a)] > live[u(b)]; return key[u(a)] < key[u(b)]; });
		heads = h;
	}

	void walkFrom(int root, std::vector<char>& state)
	{
		const int b = int(L.blocks.size()); Block bl; bl.root = root; bl.live = live[u(root)] != 0; L.blocks.push_back(bl);
		std::vector<std::pair<int, size_t>> st{{root, 0}}; state[u(root)] = 1; L.blockOf[u(root)] = b; L.order.push_back(root);
		while (!st.empty())
		{
			const int k = st.back().first;
			if (st.back().second >= next[u(k)].size()) { state[u(k)] = 2; st.pop_back(); continue; }
			const Link l = next[u(k)][st.back().second++]; const int v = P(l.in).node;
			if (state[u(v)] == 1) { back.insert({k, v}); continue; }
			if (state[u(v)]) continue;
			state[u(v)] = 1; L.blockOf[u(v)] = b; kids[u(k)].push_back(l); par[u(v)] = k; parLink[u(v)] = l; L.order.push_back(v); st.push_back({v, 0});
		}
	}

	void walk()
	{
		kids.resize(n); par.assign(n, -1); parLink.assign(n, Link{-1, -1}); std::vector<char> state(n, 0);
		for (int h : heads) if (!state[u(h)]) walkFrom(h, state);
		std::vector<int> rest; for (size_t i = 0; i < n; ++i) if (use[i] && step[i] && !state[i]) rest.push_back(int(i));
		std::stable_sort(rest.begin(), rest.end(), [&](int a, int b) { return N(a).x != N(b).x ? N(a).x < N(b).x : N(a).y < N(b).y; });
		for (int r : rest) if (!state[u(r)]) walkFrom(r, state);
		when.assign(n, 0); for (size_t i = 0; i < L.order.size(); ++i) when[u(L.order[i])] = int(i);
	}

	void sortByRun()
	{
		preds.resize(n);
		for (size_t k = 0; k < n; ++k) for (const Link& l : next[k]) { const int v = P(l.in).node; if (!back.count({int(k), v})) preds[u(v)].push_back(int(k)); }
		std::vector<char> done(n, 0);
		for (int s : L.order)
		{
			std::vector<std::pair<int, int>> st{{s, 0}};
			while (!st.empty())
			{
				const std::pair<int, int> t = st.back(); st.pop_back(); if (done[u(t.first)]) continue;
				if (t.second) { done[u(t.first)] = 1; topo.push_back(t.first); continue; }
				st.push_back({t.first, 1}); for (int q : preds[u(t.first)]) if (!done[u(q)]) st.push_back({q, 0});
			}
		}
		depth.assign(n, 0); for (int k : topo) for (int q : preds[u(k)]) depth[u(k)] = std::max(depth[u(k)], depth[u(q)] + 1);
	}

	void ownHelpers()
	{
		// The step that runs first owns a helper; everybody else reads it over a wire.
		typedef std::tuple<int, int, int> Key; const Key none(1 << 30, 0, 0);
		std::vector<Key> best(n, none); std::vector<int> who(n, -1); std::vector<char> st(n, 0);
		std::vector<int> stack;
		for (size_t s = 0; s < n; ++s)
		{
			if (!use[s] || step[s] || st[s]) continue;
			stack.assign(1, int(s)); std::vector<size_t> it(1, 0); st[s] = 1;
			while (!stack.empty())
			{
				const int k = stack.back();
				if (it.back() < readers[u(k)].size())
				{
					const int c = P(readers[u(k)][it.back()++].in).node;
					if (step[u(c)]) { const Key q(L.blockOf[u(c)], depth[u(c)], when[u(c)]); if (q < best[u(k)]) { best[u(k)] = q; who[u(k)] = c; } }
					else if (st[u(c)] == 2) { if (best[u(c)] < best[u(k)]) { best[u(k)] = best[u(c)]; who[u(k)] = who[u(c)]; } }
					else if (!st[u(c)]) { st[u(c)] = 1; stack.push_back(c); it.push_back(0); }
				}
				else
				{
					st[u(k)] = 2; stack.pop_back(); it.pop_back();
					if (!stack.empty()) { const int c = stack.back(); if (best[u(k)] < best[u(c)]) { best[u(c)] = best[u(k)]; who[u(c)] = who[u(k)]; } }
				}
			}
		}
		mine.resize(n);
		for (size_t i = 0; i < n; ++i)
		{
			if (!use[i]) continue;
			if (step[i]) L.ownerOf[i] = int(i);
			else if (who[i] >= 0) { L.ownerOf[i] = who[i]; L.blockOf[i] = L.blockOf[u(who[i])]; mine[u(who[i])].push_back(int(i)); }
		}
	}

	/** A step with its helpers to the left, each as close to its reader as it fits. Positions relative to the step. */
	std::vector<std::pair<int, Point>> clusterOf(int c, const std::vector<int>& members)
	{
		std::unordered_map<int, Point> p; p[c] = Point(); std::vector<Rect> R{Rect{0, 0, N(c).w, N(c).h}};
		std::set<int> left(members.begin(), members.end()); const std::set<int> all = left;
		std::vector<std::pair<int, Point>> out{{c, Point()}};
		double under = 48; for (int q : N(c).pins) if (P(q).exec && !P(q).out) { under = std::max(under, Y(q) + 14); break; }      // clear of the execution line that passes above
		std::vector<int> st;                              // output pins to place
		auto feed = [&](int k) { for (size_t i = dataIn[u(k)].size(); i-- > 0;) if (left.count(P(dataIn[u(k)][i]).node)) st.push_back(dataIn[u(k)][i]); };
		auto put = [&](int q)
		{
			const int k = P(q).node; double x = 1e18, best = 1e18; bool known = false;
			for (const Link& l : readers[u(k)])
			{
				auto r = p.find(P(l.in).node); if (r == p.end()) continue;
				x = std::min(x, r->second.x); const double y = r->second.y + Y(l.in); if (y < best) best = y; known = true;
			}
			if (!known) { x = R[0].x0; best = R[0].y1 + 40; }
			x = gridDown(x - o.helperGapX - N(k).w, o.grid); double y = snapTo(best - Y(q), o.grid); if (step[u(c)]) y = std::max(y, gridUp(under, o.grid));
			for (bool moved = true; moved;)
			{
				moved = false;
				for (const Rect& a : R) if (x < a.x1 + 20 && a.x0 < x + N(k).w + 20 && y < a.y1 + o.helperGapY && a.y0 < y + N(k).h + o.helperGapY) { y = gridUp(a.y1 + o.helperGapY, o.grid); moved = true; }
			}
			p[k] = Point{x, y}; out.push_back({k, p[k]}); R.push_back(Rect{x, y, x + N(k).w, y + N(k).h}); left.erase(k); feed(k);
		};
		feed(c);
		while (!st.empty())
		{
			const int q = st.back(); st.pop_back(); const int k = P(q).node; if (p.count(k)) continue;
			bool ready = true; for (const Link& l : readers[u(k)]) { const int r = P(l.in).node; if (!p.count(r) && all.count(r)) { ready = false; break; } }
			if (ready) put(q);
		}
		while (!left.empty()) { const int k = *left.begin(); int q = -1; for (int i : N(k).pins) if (P(i).out) { q = i; break; } if (q < 0) { left.erase(k); p[k] = Point{gridDown(R[0].x0 - N(k).w - 40, o.grid), gridUp(low(R) + 20, o.grid)}; out.push_back({k, p[k]}); R.push_back(at(N(k), p[k])); } else { put(q); while (!st.empty()) { const int e = st.back(); st.pop_back(); if (!p.count(P(e).node)) put(e); } } }
		return out;
	}

	void buildClusters() { cluster.resize(n); for (int k : L.order) cluster[u(k)] = clusterOf(k, mine[u(k)]); }
	double leftOf(int k) const { double v = 0; for (auto& m : cluster[u(k)]) v = std::min(v, m.second.x); return v; }
	double lowOf(int k) const { double v = -1e18; for (auto& m : cluster[u(k)]) v = std::max(v, m.second.y + N(m.first).h); return v; }
	void rects(int k, double x, double y, std::vector<Rect>& r) const { for (auto& m : cluster[u(k)]) r.push_back(Rect{x + m.second.x, y + m.second.y, x + m.second.x + N(m.first).w, y + m.second.y + N(m.first).h}); }

	bool listed(int k) const { return o.sectionBoxes && N(k).splitter && kids[u(k)].size() >= 2; }
	/** Free strip between a list and its entries. A long drop swings out sideways, so a tall list gets a wider one. */
	double gutter(int k) const { return !listed(k) ? 0 : size0[u(k)] < 40 ? 56 : 170; }

	void buildRows()
	{
		size0.assign(n, 0); for (size_t i = L.order.size(); i-- > 0;) { const int k = L.order[i]; int s = 1 + int(mine[u(k)].size()); for (const Link& l : kids[u(k)]) s += size0[u(P(l.in).node)]; size0[u(k)] = s; }
		rowOf.assign(n, -1); rows.assign(n, std::vector<int>()); dY.assign(n, 0);
		for (int k : L.order)
		{
			const int p = par[u(k)]; const bool straight = p >= 0 && P(kids[u(p)][0].in).node == k && !listed(p);
			rowOf[u(k)] = straight ? rowOf[u(p)] : k; rows[u(rowOf[u(k)])].push_back(k);
		}
		// Wires that jump ahead on their own row run straight under the steps they skip: those steps move up.
		std::vector<int> at_(n, -1);
		for (int r : L.order)
		{
			const std::vector<int>& l = rows[u(r)]; if (l.empty()) continue;
			for (size_t i = 0; i < l.size(); ++i) at_[u(l[i])] = int(i);
			struct Jump { int len, i, j; Link l; }; std::vector<Jump> J;
			for (size_t i = 0; i < l.size(); ++i) for (size_t e = 1; e < next[u(l[i])].size(); ++e)
			{
				const Link k = next[u(l[i])][e]; const int v = P(k.in).node, j = rowOf[u(v)] == r ? at_[u(v)] : -1;
				if (j > int(i) + 1 && !back.count({l[i], v})) J.push_back({j - int(i), int(i), j, k});
			}
			std::stable_sort(J.begin(), J.end(), [](const Jump& a, const Jump& b) { return std::tie(a.len, a.i, a.j) < std::tie(b.len, b.i, b.j); });
			std::vector<double> raise(l.size() + 1, 0); std::vector<int> into(l.size(), -1);
			for (size_t e = 0; e < J.size(); ++e) { int& t = into[size_t(J[e].j)]; if (t < 0 || J[e].i < J[size_t(t)].i) t = int(e); }
			std::vector<double> y(l.size(), 0);
			auto runY = [&](int i, int j)
			{
				y[size_t(i)] = 0;
				for (int t = i + 1; t < j; ++t)
				{
					const int e = into[size_t(t)];
					if (e >= 0 && J[size_t(e)].i >= i) y[size_t(t)] = y[size_t(J[size_t(e)].i)] + Y(J[size_t(e)].l.out) - Y(J[size_t(e)].l.in);
					else { const Link k = parLink[u(l[size_t(t)])]; y[size_t(t)] = y[size_t(t) - 1] + Y(k.out) - Y(k.in) - raise[size_t(t)]; }
				}
			};
			for (const Jump& j : J)
			{
				runY(j.i, j.j); double b = -1e18; for (int t = j.i + 1; t < j.j; ++t) b = std::max(b, y[size_t(t)] + lowOf(l[size_t(t)]));
				raise[size_t(j.i) + 1] += std::max(0.0, b + 20 - Y(j.l.out));
			}
			runY(0, int(l.size())); for (size_t t = 0; t < l.size(); ++t) dY[u(l[t])] = gridDown(y[t], o.grid);
		}
	}

	void placeColumns()
	{
		newLine.assign(n, 0); std::vector<double> lineX(n, 0);
		for (int turn = 0; turn < 2; ++turn)
		{
			X.assign(n, 0); std::vector<char> has(n, 0); std::vector<std::vector<Rect>> row(n); std::vector<Rect> B;
			for (int k : topo)
			{
				const int r = rowOf[u(k)], p = par[u(k)]; double x = 0; const double left = -leftOf(k);
				for (int q : preds[u(k)])
				{
					if (!has[u(q)] || L.blockOf[u(q)] != L.blockOf[u(k)]) continue;
					// A second caller far to the right does not drag the step away from its first one.
					if (p >= 0 && q != p && rowOf[u(q)] != r && has[u(p)] && X[u(q)] - X[u(p)] > Far) continue;
					x = std::max(x, X[u(q)] + N(q).w + o.gapX);
				}
				if (newLine[u(k)]) x = lineX[u(k)] + left;
				else if (k == r) x = p >= 0 ? std::max(x, X[u(p)] + N(p).w + o.gapX + left + gutter(p)) : std::max(x, left);
				else
				{
					B.clear(); rects(k, 0, dY[u(k)], B);
					for (const Rect& a : row[u(r)]) for (const Rect& b : B) if (a.y0 < b.y1 + o.helperGapY && b.y0 < a.y1 + o.helperGapY) x = std::max(x, a.x1 + o.helperGapX - b.x0);
				}
				X[u(k)] = snapTo(x + 7, o.grid); has[u(k)] = 1; rects(k, X[u(k)], dY[u(k)], row[u(r)]);
			}
			if (turn || o.wrap <= 0) break;
			// Long rows continue on the next line, but only where nothing else reaches past the break.
			std::vector<int> last(n, 0); for (size_t i = L.order.size(); i-- > 0;) { const int k = L.order[i]; last[u(k)] = int(i); for (const Link& l : kids[u(k)]) last[u(k)] = std::max(last[u(k)], last[u(P(l.in).node)]); }
			auto clean = [&](int k)
			{
				for (int i = when[u(k)] + 1; i <= last[u(k)]; ++i) for (int q : preds[u(L.order[size_t(i)])]) if (when[u(q)] < when[u(k)] || when[u(q)] > last[u(k)]) return false;
				return true;
			};
			bool any = false;
			for (int r0 : L.order)
			{
				if (rowOf[u(r0)] != r0) continue;
				std::vector<int> l = rows[u(r0)]; if (l.empty() || newLine[u(r0)]) continue;
				if (X[u(l.back())] + N(l.back()).w - X[u(r0)] < o.wrap * 1.6) continue;
				const double from = X[u(r0)] + leftOf(r0); double start = from; int cand = -1; std::vector<int> cut;
				for (size_t i = 1; i < l.size(); ++i)
				{
					const int k = l[i]; if (X[u(k)] + N(k).w - start > o.wrap && cand >= 0) { cut.push_back(cand); start = X[u(cand)]; cand = -1; }
					if (clean(k)) cand = k;
				}
				if (cand >= 0 && X[u(l.back())] + N(l.back()).w - start > o.wrap * 1.3) cut.push_back(cand);
				int r = r0;
				for (int c : cut)
				{
					std::vector<int>& a = rows[u(r)]; const auto it = std::find(a.begin(), a.end(), c); if (it == a.end()) continue;
					std::vector<int> b(it, a.end()); a.erase(it, a.end()); const double d = dY[u(c)];
					for (int k : b) { rowOf[u(k)] = c; dY[u(k)] -= d; }
					rows[u(c)] = b; newLine[u(c)] = 1; lineX[u(c)] = from; r = c; any = true;
				}
			}
			if (!any) break;
		}
	}

	Piece piece(int r, int level)
	{
		Piece out;
		for (int k : rows[u(r)]) { for (auto& m : cluster[u(k)]) out.nodes.push_back({m.first, Point{X[u(k)] + m.second.x, dY[u(k)] + m.second.y}}); rects(k, X[u(k)], dY[u(k)], out.rects); }
		const std::vector<int> l = rows[u(r)];
		for (size_t i = l.size(); i-- > 0;)
		{
			const int k = l[i]; const bool list = listed(k); double below = 0; bool first = true;
			for (size_t e = list ? 0 : 1; e < kids[u(k)].size(); ++e)
			{
				const Link w = kids[u(k)][e]; const int c = P(w.in).node; if (newLine[u(c)]) continue;
				Piece q = piece(c, level + (list ? 1 : 0)); const bool boxed = list && int(q.nodes.size()) >= o.sectionMinNodes && level < o.sectionDepth;
				if (boxed)
				{
					Section s; s.splitter = k; s.pin = w.out; s.first = c; s.level = level + 1; s.r = q.rects[0]; for (const Rect& a : q.rects) grow(s.r, a);
					s.r.x0 -= SecPad; s.r.y0 -= SecHead; s.r.x1 += SecPad; s.r.y1 += SecPad; for (auto& m : q.nodes) s.members.push_back(m.first);
					q.rects.push_back(s.r); q.sections.insert(q.sections.begin(), std::move(s));
				}
				double s;
				if (list)
				{
					const double t = top(q.rects);
					if (first) { s = dY[u(k)] + Y(w.out) - Y(w.in); if (boxed) s = std::max(s, dY[u(k)] - 14 - t); }
					else s = below + o.gapY - t;
					// An entry never slides under something that already stands there.
					// What stands left of the list's right edge only counts when the entry really reaches back over it.
					const double edge = X[u(k)] + N(k).w;
					for (const Rect& a : out.rects) for (const Rect& b : q.rects) { const double m = a.x0 >= edge ? 8 : 0; if (a.x0 < b.x1 + m && b.x0 < a.x1 + m && a.y1 > b.y0 + s && a.y0 < b.y1 + s) s = std::max(s, a.y1 + o.gapY - b.y0); }
					below = s + low(q.rects); first = false;
				}
				else
				{
					s = dY[u(k)] + Y(w.out) - Y(w.in) + o.gapY;
					for (const Rect& a : out.rects) for (const Rect& b : q.rects) if (a.x0 < b.x1 + 30 && b.x0 < a.x1 + 30) s = std::max(s, a.y1 + o.gapY - b.y0);
				}
				q.shift(gridUp(s - 0.5, o.grid)); out.take(std::move(q));
			}
		}
		if (!kids[u(l.back())].empty())
		{
			const int e = P(kids[u(l.back())][0].in).node;
			if (newLine[u(e)]) { Piece q = piece(e, level); q.shift(gridUp(low(out.rects) + LineGap - top(q.rects), o.grid)); out.take(std::move(q)); }
		}
		return out;
	}

	void assemble()
	{
		double yy = 0;
		for (size_t b = 0; b < L.blocks.size(); ++b)
		{
			Piece p = piece(L.blocks[b].root, 0); Rect r = p.rects[0]; for (const Rect& a : p.rects) grow(r, a);
			r.x0 = gridDown(r.x0, o.grid); r.y0 = gridDown(r.y0, o.grid);
			for (auto& m : p.nodes) { L.pos[u(m.first)] = Point{snapTo(m.second.x - r.x0, o.grid), snapTo(m.second.y - r.y0 + yy, o.grid)}; L.placed[u(m.first)] = 1; }
			for (Section& s : p.sections) { s.r = Rect{s.r.x0 - r.x0, s.r.y0 - r.y0 + yy, s.r.x1 - r.x0, s.r.y1 - r.y0 + yy}; s.root = L.blocks[b].root; L.sections.push_back(std::move(s)); }
			L.blocks[b].r = Rect{0, yy, r.w(), yy + r.h()}; yy = snapTo(yy + r.h() + (L.blocks[b].live ? BlockGap + BlockHead : o.gapY * 2), o.grid);
		}
		// Helpers that no step reads: every little tree stays together, at the very end.
		std::vector<int> loose; for (size_t i = 0; i < n; ++i) if (use[i] && !L.placed[i]) loose.push_back(int(i));
		if (loose.empty()) return;
		const int b = int(L.blocks.size()); Block bl; bl.live = false; L.blocks.push_back(bl); std::set<int> set(loose.begin(), loose.end()), seen;
		std::vector<int> sinks; for (int k : loose) { bool read = false; for (const Link& l : readers[u(k)]) read |= set.count(P(l.in).node) > 0; if (!read) sinks.push_back(k); }
		// By the corner of the whole tree: trees in one row have the same top, but their last nodes do not have the same height.
		std::unordered_map<int, Point> corner; for (int s : sinks)
		{
			Point p{N(s).x, N(s).y}; std::set<int> been{s}; std::vector<int> st{s};
			while (!st.empty()) { const int k = st.back(); st.pop_back(); p.x = std::min(p.x, N(k).x); p.y = std::min(p.y, N(k).y); for (int q : dataIn[u(k)]) if (set.count(P(q).node) && been.insert(P(q).node).second) st.push_back(P(q).node); }
			corner[s] = p;
		}
		std::stable_sort(sinks.begin(), sinks.end(), [&](int a, int c) { const Point p = corner[a], q = corner[c]; return p.y != q.y ? p.y < q.y : p.x < q.x; });
		double x = 0, rowH = 0, right = 0; const double y0 = yy;
		auto tree = [&](int s)
		{
			std::vector<int> t, st{s};
			while (!st.empty()) { const int k = st.back(); st.pop_back(); if (seen.count(k)) continue; seen.insert(k); if (k != s) t.push_back(k); for (int q : dataIn[u(k)]) if (set.count(P(q).node)) st.push_back(P(q).node); }
			const auto c = clusterOf(s, t); Rect r = at(N(s), c[0].second); for (auto& m : c) grow(r, at(N(m.first), m.second));
			r.x0 = gridDown(r.x0, o.grid); r.y0 = gridDown(r.y0, o.grid);
			if (x > 0 && x + r.w() > 4000) { x = 0; yy += rowH + o.gapY; rowH = 0; }
			for (auto& m : c) { L.pos[u(m.first)] = Point{gridUp(x, o.grid) + m.second.x - r.x0, gridUp(yy, o.grid) + m.second.y - r.y0}; L.placed[u(m.first)] = 1; L.blockOf[u(m.first)] = b; L.ownerOf[u(m.first)] = s; }
			right = std::max(right, x + r.w()); x += r.w() + o.gapX; rowH = std::max(rowH, r.h());
		};
		for (int s : sinks) tree(s);
		for (int k : loose) if (!seen.count(k)) tree(k);
		L.blocks[size_t(b)].r = Rect{0, y0, right + o.grid, yy + rowH + o.grid};
	}
};
}

Layout layoutBlocks(const Graph& g, const Options& o, const std::vector<char>& held) { return Builder(g, o, held).run(); }
}
