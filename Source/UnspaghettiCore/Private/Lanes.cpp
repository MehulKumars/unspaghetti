// Lanes for wires that would hide behind nodes. A wire leaves its pin, turns into a free lane between the rows,
// changes rows in a free upright corridor and comes in from the left. Wires of one pin share a lane, lanes of
// different pins keep their distance, and no lane runs over a node or a box title.
#include "Internal.h"

namespace unspaghetti
{
double Space::ray(Point p, int dir, double c) const
{
	const bool flat = dir < 2, plus = dir == 1 || dir == 3; const double from = flat ? p.x : p.y; double best = plus ? 1e9 : -1e9; if (R.empty()) return best;
	const int a0 = flat ? cy(p.y - c) : cx(p.x - c), a1 = flat ? cy(p.y + c) : cx(p.x + c), last = flat ? nx - 1 : ny - 1; const double origin = flat ? lo.x : lo.y, size = flat ? sx : sy;
	for (int i = flat ? cx(p.x) : cy(p.y); i >= 0 && i <= last; i += plus ? 1 : -1)
	{
		for (int a = a0; a <= a1; ++a) for (int k : cells[flat ? size_t(a) * size_t(nx) + size_t(i) : size_t(i) * size_t(nx) + size_t(a)])
		{
			const Rect& r = R[size_t(k)]; if (flat ? (r.y0 >= p.y + c || r.y1 <= p.y - c) : (r.x0 >= p.x + c || r.x1 <= p.x - c)) continue;
			const double n0 = flat ? r.x0 : r.y0, n1 = flat ? r.x1 : r.y1;
			if (plus) { if (n1 > from) best = std::min(best, std::max(n0, from)); } else if (n0 < from) best = std::max(best, std::min(n1, from));
		}
		if (plus ? best <= origin + size * (i + 1) : best >= origin + size * i) break;
	}
	return best;
}

namespace
{
struct Lane { double lo, hi, at; int pin, to; };   // the output pin it belongs to; the input pin when it is the last part of a wire

/** Lanes already given away, by height (or by column). */
class Taken
{
public:
	explicit Taken(double gap) : G(std::max(4.0, gap)) {}
	bool isFree(double a, double b, double at, int pin, double gap, int to) const
	{
		const double lo_ = std::min(a, b), hi_ = std::max(a, b); const int c = key(at);
		for (int k = c - 1; k <= c + 1; ++k) { const auto f = M.find(k); if (f == M.end()) continue; for (const Lane& l : f->second) if (l.pin != pin && (to < 0 || l.to != to) && std::fabs(l.at - at) < gap - 1 && l.lo < hi_ && lo_ < l.hi) return false; }
		return true;
	}
	void add(double a, double b, double at, int pin, int to = -1) { if (std::fabs(a - b) < 1) return; const Lane l{std::min(a, b), std::max(a, b), at, pin, to}; M[key(at)].push_back(l); all.push_back(l); }
	int crossing(double a, double b, double at, int pin) const { int n = 0; const double lo_ = std::min(a, b), hi_ = std::max(a, b); for (const Lane& l : all) n += l.pin != pin && l.at > lo_ && l.at < hi_ && l.lo < at && at < l.hi; return n; }
private:
	int key(double v) const { return int(std::floor(v / G)); }
	double G; std::unordered_map<int, std::vector<Lane>> M; std::vector<Lane> all;
};

struct Exit { double x, y, lo, hi; };                       // a lane at height y that a pin reaches at x, free from lo to hi
struct Column { double x, up, down; };                       // free upright part of a corridor
struct Way { double cost, x0, y1, X, y2, x1; bool same; };  // pin, x0, lane y1, corridor X, lane y2, x1, pin

class Router
{
public:
	Router(const Graph& graph, const Options& options) : g(graph), o(options), S(full(graph, 0)), I(full(graph, 3)), T(titles(graph, false)), W(titles(graph, true)), H(options.laneGap), V(options.laneGap)
	{
		gap = o.laneGap;
		rectOf.assign(g.nodes.size(), -1); int k = 0; for (size_t i = 0; i < g.nodes.size(); ++i) if (!g.nodes[i].comment) rectOf[i] = k++;
		for (const Rect& r : S.all()) { for (double d : {20.0, 34.0, 48.0}) { ys.push_back(r.y0 - d); ys.push_back(r.y1 + d); } xs.push_back(r.x0 - 24); xs.push_back(r.x1 + 24); }
		tidyUp(ys); tidyUp(xs); turned = turnedReroutes(g);
	}

	std::vector<Route> run()
	{
		std::vector<Route> out; if (S.all().empty() || o.wires == Wires::Leave) return out;
		std::vector<int> work; std::unordered_map<int, int> fan;
		std::vector<char> want(g.wires.size(), 0), pinWants(g.pins.size(), 0);
		for (size_t i = 0; i < want.size(); ++i) if (wanted(int(i))) { want[i] = 1; pinWants[size_t(g.wires[i].from)] = 1; }
		if (straight())
		{
			// One pin, one look: when one of its wires takes a lane, the others do too. Same for the list of a Sequence.
			for (const Node& n : g.nodes) if (n.splitter) { bool any = false; for (int p : n.pins) any |= g.pins[size_t(p)].exec && pinWants[size_t(p)]; if (any) for (int p : n.pins) if (g.pins[size_t(p)].out && g.pins[size_t(p)].exec) pinWants[size_t(p)] = 1; }
			for (size_t i = 0; i < want.size(); ++i) if (pinWants[size_t(g.wires[i].from)] && std::fabs(wireStart(g, g.wires[i]).y - wireEnd(g, g.wires[i]).y) >= 1 && usable(int(i))) want[i] = 1;
		}
		for (size_t i = 0; i < want.size(); ++i) if (want[i]) { work.push_back(int(i)); ++fan[g.wires[i].from]; }
		auto big = [&](int i) { const int f = fan[g.wires[size_t(i)].from]; return f > 5 ? f : 0; };
		std::vector<Point> A(g.wires.size()), B(g.wires.size()); for (int i : work) { A[size_t(i)] = wireStart(g, g.wires[size_t(i)]); B[size_t(i)] = wireEnd(g, g.wires[size_t(i)]); }
		std::stable_sort(work.begin(), work.end(), [&](int i, int j)
		{
			const int bi = big(i), bj = big(j); if (bi != bj) return bi < bj;
			const Wire &a = g.wires[size_t(i)], &b = g.wires[size_t(j)];
			if (bi) { if (a.from != b.from) return a.from < b.from; return B[size_t(i)].y != B[size_t(j)].y ? B[size_t(i)].y < B[size_t(j)].y : B[size_t(i)].x < B[size_t(j)].x; }
			const bool ea = g.pins[size_t(a.from)].exec, eb = g.pins[size_t(b.from)].exec; if (ea != eb) return ea;
			return std::fabs(A[size_t(i)].x - B[size_t(i)].x) < std::fabs(A[size_t(j)].x - B[size_t(j)].x);
		});
		for (int i : work) { Route r; r.wire = i; if (find(i, A[size_t(i)], B[size_t(i)], big(i) > 0, r.points)) out.push_back(std::move(r)); }
		std::sort(out.begin(), out.end(), [](const Route& a, const Route& b) { return a.wire < b.wire; });
		if (o.wires == Wires::Points) fewer(out);
		return out;
	}

private:
	const Graph& g; const Options& o; const Space S, I, T, W; Taken H, V;   // nodes, nodes a little smaller, title bars, words in them
	std::vector<double> xs, ys; std::vector<int> rectOf; std::vector<char> turned;
	std::unordered_map<int, std::vector<Exit>> exits; std::unordered_map<int, std::vector<Way>> trunks; std::vector<Way> ways; std::vector<Exit> E1, E2; std::vector<std::vector<std::pair<double, double>>> rows; std::vector<char> rowKnown; int budget = 30000; std::vector<Column> columns; std::vector<size_t> picks; double gap = 14;
	static constexpr double Clear = 8;
	bool straight() const { return o.wires == Wires::Straight; }

	static std::vector<Rect> full(const Graph& g, double in) { std::vector<Rect> r; for (const Node& n : g.nodes) if (!n.comment) { const Rect a = at(n); r.push_back(Rect{a.x0 + in, a.y0 + in, a.x1 - in, a.y1 - in}); } return r; }
	static std::vector<Rect> titles(const Graph& g, bool words)
	{
		std::vector<Rect> r; for (const Node& n : g.nodes) if (n.comment && n.w > 0) { Rect t = titleBar(n); if (words) t.x1 = std::min(t.x1, t.x0 + 16 + textSize(n.title).longest * n.font * .74); r.push_back(t); }
		return r;
	}
	static void tidyUp(std::vector<double>& v) { for (double& a : v) a = std::floor(a + .5); std::sort(v.begin(), v.end()); v.erase(std::unique(v.begin(), v.end()), v.end()); }

	/** Free stretch round x of the lane ys[row]. The blocked parts of a row are worked out once. */
	std::pair<double, double> stretch(size_t row, double x)
	{
		if (rows.empty()) { rows.resize(ys.size()); rowKnown.assign(ys.size(), 0); }
		std::vector<std::pair<double, double>>& b = rows[row];
		if (!rowKnown[row])
		{
			rowKnown[row] = 1; std::vector<std::pair<double, double>> all; S.any(Rect{-1e9, ys[row] - Clear, 1e9, ys[row] + Clear}, [&](int k) { all.push_back({S.all()[size_t(k)].x0, S.all()[size_t(k)].x1}); return false; });
			std::sort(all.begin(), all.end()); for (const auto& a : all) if (!b.empty() && a.first <= b.back().second) b.back().second = std::max(b.back().second, a.second); else b.push_back(a);
		}
		const auto n = std::upper_bound(b.begin(), b.end(), x, [](double v, const std::pair<double, double>& a) { return v < a.first; }); const double hi_ = n == b.end() ? 1e9 : n->first; if (n == b.begin()) return {-1e9, hi_};
		const auto l = n - 1; return l->second > x ? std::pair<double, double>{x, x} : std::pair<double, double>{l->second, hi_};
	}
	bool usable(int i) const
	{
		const Wire& w = g.wires[size_t(i)]; const Node &a = g.nodes[size_t(g.pins[size_t(w.from)].node)], &b = g.nodes[size_t(g.pins[size_t(w.to)].node)];
		return &a != &b && !a.comment && !b.comment && !(a.reroute && b.reroute);
	}
	bool wanted(int i) const
	{
		if (!usable(i)) return false;
		if (o.wires == Wires::Points) return behind(i, {});
		const Wire& w = g.wires[size_t(i)]; const Point p = wireStart(g, w), q = wireEnd(g, w); if (straight() && o.allWiresStraight) return std::fabs(p.y - q.y) >= 1 || q.x < p.x || behind(i, {});
		if (straight() && q.x < p.x + 8) return true;      // a curve that turns back sweeps across its own node
		return (std::fabs(p.y - q.y) > 200 && std::fabs(p.x - q.x) > 500) || behind(i, {});
	}
	bool behind(int i, const std::vector<Point>& k) const
	{
		const Wire& w = g.wires[size_t(i)]; const size_t a = size_t(g.pins[size_t(w.from)].node), b = size_t(g.pins[size_t(w.to)].node);
		return passesBehind(I, drawnEnds(wireStart(g, w), wireEnd(g, w), k, k.empty() ? Wires::Leave : o.wires, turned[a] != 0, turned[b] != 0), rectOf[a], rectOf[b]);
	}
	/** Leaves out every point without which a wire is still in plain sight, and lets it branch off a point that another wire of its pin has already. */
	void fewer(std::vector<Route>& all) const
	{
		std::unordered_map<int, std::vector<std::vector<Point>>> have; std::vector<Point> way;
		for (Route& r : all)
		{
			std::vector<Point>& p = r.points; const Wire& w = g.wires[size_t(r.wire)]; const Point a = wireStart(g, w), b = wireEnd(g, w); std::vector<std::vector<Point>>& known = have[w.from];
			for (size_t i = p.size(); i-- > 0 && p.size() > 1;) { const Point q = p[i]; p.erase(p.begin() + std::ptrdiff_t(i)); if (behind(r.wire, p)) p.insert(p.begin() + std::ptrdiff_t(i), q); }
			const std::vector<Point>* best = nullptr; double least = 1.4 * length(a, p, b) + 200;
			for (const std::vector<Point>& k : known)
			{
				const size_t n = k.size() - 1; const Point from = n > 1 ? k[n - 2] : a; if ((k[n].x < from.x) != (b.x < from.x)) continue;      // the point would bend the other way
				way.assign(k.begin(), k.begin() + std::ptrdiff_t(n)); const double l = length(a, way, b); if (l < least && !behind(r.wire, way)) { least = l; best = &k; }
			}
			if (best) p.assign(best->begin(), best->end() - 1);
			for (size_t n = 1; n <= p.size(); ++n) { std::vector<Point> k(p.begin(), p.begin() + std::ptrdiff_t(n)); k.push_back(n < p.size() ? p[n] : b); known.push_back(std::move(k)); }      // points up to here, and where it goes on
		}
	}
	static double length(Point a, const std::vector<Point>& p, Point b) { double l = 0; for (const Point& q : p) { l += std::hypot(q.x - a.x, q.y - a.y); a = q; } return l + std::hypot(b.x - a.x, b.y - a.y); }
	bool flat(double a, double b, double y, int pin, int to = -1) const { if (std::fabs(a - b) < 1) return true; const Rect q{std::min(a, b), y - Clear, std::max(a, b), y + Clear}; return H.isFree(a, b, y, pin, gap, to) && !S.anyAt(q) && !T.anyAt(q); }
	bool upright(double a, double b, double x, int pin, int to = -1) const { if (std::fabs(a - b) < 1) return true; const Rect q{x - Clear, std::min(a, b), x + Clear, std::max(a, b)}; return V.isFree(a, b, x, pin, gap, to) && !S.anyAt(q) && !W.anyAt(q); }

	/** Lanes near a pin. s = +1 for an output, -1 for an input. */
	const std::vector<Exit>& near(int pin, Point e, double s, bool big, int skip)
	{
		const auto f = exits.find(pin); if (f != exits.end()) return f->second;
		std::vector<Exit>& out = exits[pin]; const size_t most = 60; const int perSpan = big ? 7 : 3;
		const double end = S.ray(Point{e.x + s, e.y}, s > 0 ? 1 : 0, Clear);
		out.push_back(Exit{e.x, e.y, s > 0 ? e.x + 16 : end, s > 0 ? end : e.x - 16});
		struct Try { double d, x, y; }; std::vector<Try> t;
		if (straight())
		{
			for (int k = 0; k < 8; ++k)
			{
				const double x = e.x + s * (20 + o.laneGap * k); if (s > 0 ? x > end - Clear : x < end + Clear) break;
				const double up = S.ray(Point{x, e.y}, 2, Clear), down = S.ray(Point{x, e.y}, 3, Clear);
				size_t m = size_t(std::lower_bound(ys.begin(), ys.end(), e.y) - ys.begin());
				size_t c = 0; for (size_t i = m; i < ys.size() && ys[i] < down - Clear && c < 40; ++i) if (ys[i] - e.y >= 8) { t.push_back({ys[i] - e.y + k * 6, x, ys[i]}); ++c; }
				c = 0; for (size_t i = m; i-- > 0 && ys[i] > up + Clear && c < 40;) if (e.y - ys[i] >= 8) { t.push_back({e.y - ys[i] + k * 6, x, ys[i]}); ++c; }
			}
		}
		else
		{
			std::vector<double> c(ys); std::sort(c.begin(), c.end(), [&](double a, double b) { return std::fabs(a - e.y) < std::fabs(b - e.y); }); if (c.size() > 260) c.resize(260);
			std::vector<Point> line;
			for (double y : c)
			{
				const double d = std::fabs(y - e.y); if (d < 1) continue;
				for (double w : {std::min(130.0, std::max(40.0, d * .5)), 40.0})
				{
					const Point k{e.x + s * w, y}; line.assign(1, s > 0 ? e : k); if (s > 0) bend(e, k, false, false, line); else bend(k, e, false, false, line);
					if (!passesBehind(I, line, skip, -1)) { t.push_back({d, k.x, y}); break; }
				}
			}
		}
		std::stable_sort(t.begin(), t.end(), [](const Try& a, const Try& b) { return a.d < b.d; }); std::vector<std::pair<std::pair<double, double>, int>> seen;
		for (const Try& a : t)
		{
			const Point p{a.x, a.y}; const double l = S.ray(p, 0, Clear), r = S.ray(p, 1, Clear); if (r - l < 8 || l >= a.x || r <= a.x) continue;
			if (T.anyAt(Rect{a.x - Clear, a.y - Clear, a.x + Clear, a.y + Clear})) continue;      // no lane runs over a box title, so it must not take the place of one that can be used
			bool twice = false; for (const Exit& q : out) twice |= std::fabs(q.y - a.y) < o.laneGap / 2 && q.lo == l && q.hi == r; if (twice) continue;      // two lanes at nearly the same height are one
			int* n = nullptr; for (auto& q : seen) if (q.first.first == l && q.first.second == r) { n = &q.second; break; }
			if (!n) { seen.push_back({{l, r}, 0}); n = &seen.back().second; }
			if (++*n > perSpan) continue;
			out.push_back(Exit{a.x, a.y, l, r}); if (out.size() >= most) break;
		}
		return out;
	}

	/** The lanes near a pin that still have room for the short way from the pin to them. */
	void open(const std::vector<Exit>& all, Point e, double s, int pin, int to, std::vector<Exit>& out) const
	{
		out.clear(); static const int step[] = {0, 1, -1, 2, -2};
		for (const Exit& x : all)
		{
			if (std::fabs(x.y - e.y) < 1 || !straight()) { out.push_back(x); continue; }
			bool ok = false;
			for (int i = 0; i < 5 && !ok; ++i) for (int k = 0; k < 6 && !ok; ++k)
			{
				const Exit t{x.x + s * gap * k, x.y + gap * step[i], x.lo, x.hi}; if (!upright(e.y, t.y, t.x, pin, to)) continue;
				if (!flat(e.x, t.x, e.y, pin, to)) break;
				if (S.anyAt(Rect{t.x - Clear, t.y - Clear, t.x + Clear, t.y + Clear}) || !H.isFree(t.x - 8, t.x + 8, t.y, pin, gap, to)) continue;
				ok = true; out.push_back(t);
			}
			if (out.size() >= 16) break;
		}
	}

	bool find(int wire, Point a, Point b, bool big, std::vector<Point>& points)
	{
		// Full spacing, half spacing, and for a wire that would stay hidden also a quarter: close lanes beat a wire nobody sees.
		for (int turn = 0; turn < 3; ++turn)
		{
			gap = o.laneGap / (1 << turn); if (turn == 2 && !behind(wire, {})) break;
			if (search(wire, a, b, big, points) || (turn && longWay(wire, a, b, points))) return true;
		}
		// Every corridor near its ends is closed, for example by one large event in between: round the outside then.
		if (behind(wire, {})) for (int turn = 0; turn < 2; ++turn) { gap = o.laneGap / (1 << turn); if (search(wire, a, b, big, points, true)) return true; }
		return false;
	}

	bool search(int wire, Point a, Point b, bool big, std::vector<Point>& points, bool everywhere = false)
	{
		const Wire& w = g.wires[size_t(wire)]; const int pin = w.from; const int na = rectOf[size_t(g.pins[size_t(w.from)].node)], nb = rectOf[size_t(g.pins[size_t(w.to)].node)];
		near(pin, a, 1, big, na); near(w.to, b, -1, false, nb); open(exits[pin], a, 1, pin, -1, E1); open(exits[w.to], b, -1, pin, w.to, E2); const std::vector<Way>& old = trunks[pin];
		ways.clear(); auto cost = [&](double x0, double y1, double X, double y2, double x1)
		{
			const int turns = 2 * (std::fabs(y1 - a.y) > 1) + 2 * (std::fabs(y2 - b.y) > 1) + 2 * (std::fabs(y1 - y2) > 1);
			return std::fabs(y1 - a.y) + std::fabs(X - x0) + std::fabs(y2 - y1) * .7 + std::fabs(x1 - X) + std::fabs(y2 - b.y) + 30 * turns;
		};
		for (const Way& t : old)      // along a lane this pin already has
		{
			const double up = S.ray(Point{t.X, t.y1}, 2, Clear), down = S.ray(Point{t.X, t.y1}, 3, Clear);
			for (const Exit& e : E2) if (!t.same && e.y > up + Clear && e.y < down - Clear && t.X > e.lo + 8 && t.X < e.hi - 8) ways.push_back({.45 * cost(t.x0, t.y1, t.X, e.y, e.x), t.x0, t.y1, t.X, e.y, e.x, false});
			for (const Exit& e : E2) if (std::fabs(e.y - t.y1) < 1 && std::max(t.x0, e.x) < e.hi && std::min(t.x0, e.x) > e.lo) ways.push_back({.45 * cost(t.x0, t.y1, e.x, e.y, e.x), t.x0, t.y1, e.x, e.y, e.x, true});
		}
		for (const Exit& p : E1) for (const Exit& q : E2) if (std::fabs(p.y - q.y) < 1 && std::max(p.x, q.x) < p.hi && std::min(p.x, q.x) > p.lo && !(p.y == a.y && q.x < a.x) && !(q.y == b.y && p.x > b.x)) ways.push_back({cost(p.x, p.y, q.x, q.y, q.x), p.x, p.y, q.x, q.y, q.x, true});
		for (const Exit& p : E1)
		{
			columns.clear(); auto look = [&](double X)
			{
				if (X < p.lo + 8 || X > p.hi - 8) return;
				const Column c{X, S.ray(Point{X, p.y}, 2, Clear) + Clear, S.ray(Point{X, p.y}, 3, Clear) - Clear}; if (c.down - c.up > 12) columns.push_back(c);
			};
			const double from = std::min(p.x, b.x), to = std::max(p.x, b.x); const size_t i0 = size_t(std::lower_bound(xs.begin(), xs.end(), p.x) - xs.begin()), i1 = size_t(std::lower_bound(xs.begin(), xs.end(), b.x) - xs.begin());
			const size_t reach = 16; picks.clear(); auto around = [&](size_t i) { for (size_t k = i > reach ? i - reach : 0; k < std::min(xs.size(), i + reach); ++k) picks.push_back(k); };
			around(i0); around(i1); if (to - from > 1) for (size_t k = std::min(i0, i1), e = std::max(i0, i1), st = std::max<size_t>(1, (e - k) / 32); k < e; k += st) picks.push_back(k);
			if (everywhere) { double last = -1e9; for (size_t k = 0; k < xs.size(); ++k) if (xs[k] - last >= o.laneGap) { picks.push_back(k); last = xs[k]; } }
			std::sort(picks.begin(), picks.end()); picks.erase(std::unique(picks.begin(), picks.end()), picks.end()); for (size_t k : picks) look(xs[k]);
			look(p.x); look(b.x - 24);
			for (const Exit& q : E2)
			{
				Way top[4]; int n = 0;      // a few corridors for every pair of lanes, not all corridors of the cheapest pair
				for (const Column& c : columns) if (q.y > c.up && q.y < c.down && c.x > q.lo + 8 && c.x < q.hi - 8)
				{
					const Way t{cost(p.x, p.y, c.x, q.y, q.x), p.x, p.y, c.x, q.y, q.x, false}; if (n == 4 && top[3].cost <= t.cost) continue;
					if (everywhere && W.anyAt(Rect{c.x - Clear, std::min(p.y, q.y), c.x + Clear, std::max(p.y, q.y)})) continue;
					int i = n < 4 ? n++ : 3;
					for (; i > 0 && top[i - 1].cost > t.cost; --i) top[i] = top[i - 1];
					top[i] = t;
				}
				ways.insert(ways.end(), top, top + n);
			}
		}
		const size_t most = 400; if (ways.size() > most) { std::nth_element(ways.begin(), ways.begin() + std::ptrdiff_t(most), ways.end(), [](const Way& p, const Way& q) { return p.cost < q.cost; }); ways.resize(most); }
		std::stable_sort(ways.begin(), ways.end(), [](const Way& p, const Way& q) { return p.cost < q.cost; });
		Way best{1e18, 0, 0, 0, 0, 0, false}; int found = 0; std::vector<Point> way;
		for (const Way& c : ways)
		{
			if (found && c.cost > best.cost) break;
			Way f = c; if (!fit(f, a, b, pin, wire, big, way)) continue;
			f.cost = c.cost + 25 * (H.crossing(f.y1, f.y2, f.X, pin) + H.crossing(a.y, f.y1, f.x0, pin) + H.crossing(f.y2, b.y, f.x1, pin) + V.crossing(f.x0, f.X, f.y1, pin) + V.crossing(f.X, f.x1, f.y2, pin));
			if (f.cost < best.cost) { best = f; points = way; }
			if (++found >= 4) break;
		}
		if (!found) return false;
		H.add(a.x, best.x0, a.y, pin); H.add(best.x0, best.X, best.y1, pin); H.add(best.X, best.x1, best.y2, pin, w.to); H.add(best.x1, b.x, b.y, pin, w.to);
		V.add(a.y, best.y1, best.x0, pin); V.add(best.y1, best.y2, best.X, pin); V.add(best.y2, b.y, best.x1, pin, w.to);
		std::vector<Way>& mine = trunks[pin]; bool known = false; for (const Way& t : mine) known |= t.X == best.X && t.y1 == best.y1 && t.x0 == best.x0 && t.same == best.same; if (!known && mine.size() < 24) mine.push_back(best);
		return true;
	}

	/** Last resort: any number of corridors. Best first over free lanes; every step is checked against lanes in use. */
	bool longWay(int wire, Point a, Point b, std::vector<Point>& points)
	{
		struct Stop { double x, y, lo, hi, cost, guess; int before; double X; }; struct Open { double f; int i; }; const Wire& w = g.wires[size_t(wire)]; const int pin = w.from;
		if (!behind(wire, {})) return false;
		std::vector<Stop> st; std::vector<Open> heap; std::unordered_map<int64_t, double> seen; auto later = [](const Open& p, const Open& q) { return p.f > q.f; };
		auto push = [&](Stop t) { const int64_t id = int64_t(std::llround(t.y)) * 4000037 + std::llround(std::max(-1e6, t.lo)); auto f = seen.find(id); if (f != seen.end() && f->second <= t.cost) return; seen[id] = t.cost; t.guess = t.cost + std::fabs(t.x - b.x) + std::fabs(t.y - b.y); st.push_back(t); heap.push_back({t.guess, int(st.size()) - 1}); std::push_heap(heap.begin(), heap.end(), later); };
		// A target whose last lane is walled in by other wires is not worth a search.
		std::vector<Exit> goal; for (const Exit& e : E2)
		{
			bool ok = false; const double hi_ = std::min(e.hi - 8, e.x + 1500), lo_ = std::max(e.lo + 8, e.x - 3000); size_t k = size_t(std::lower_bound(xs.begin(), xs.end(), hi_) - xs.begin());
			for (int n = 0; k-- > 0 && xs[k] > lo_ && !ok && n < 60; ++n) for (int j = -2; j <= 2 && !ok; ++j) { const double x = xs[k] + j * gap; ok = x > e.lo + 8 && x < e.hi - 8 && V.isFree(e.y - 10, e.y + 10, x, pin, gap, -1) && H.isFree(x, e.x, e.y, pin, gap, w.to); }
			if (ok) goal.push_back(e);
		}
		if (goal.empty()) return false;
		for (const Exit& e : E1) push(Stop{e.x, e.y, e.lo, e.hi, std::fabs(e.y - a.y) + (std::fabs(e.y - a.y) > 1 ? 60 : 0), 0, -1, 0});
		auto clearFlat = [&](double p, double q, double y, int to) { return std::fabs(p - q) < 1 || (H.isFree(p, q, y, pin, gap, to) && !T.anyAt(Rect{std::min(p, q), y - Clear, std::max(p, q), y + Clear})); };
		auto clearUp = [&](double p, double q, double x) { return std::fabs(p - q) < 1 || (V.isFree(p, q, x, pin, gap, -1) && !W.anyAt(Rect{x - Clear, std::min(p, q), x + Clear, std::max(p, q)})); };
		std::vector<size_t> X, Y; auto nearest = [](const std::vector<double>& v, double lo_, double hi_, double at, int n, std::vector<size_t>& out)
		{
			size_t r = size_t(std::lower_bound(v.begin(), v.end(), at) - v.begin()), l = r;
			while (n > 0) { const bool cl = l > 0 && v[l - 1] > lo_, cr = r < v.size() && v[r] < hi_; if (!cl && !cr) break; if (cl && (!cr || at - v[l - 1] <= v[r] - at)) { --l; if (v[l] < hi_) { out.push_back(l); --n; } } else { if (v[r] > lo_) { out.push_back(r); --n; } ++r; } }
		};
		for (int turn = 0; turn < 240 && !heap.empty() && budget > 0; ++turn, --budget)
		{
			std::pop_heap(heap.begin(), heap.end(), later); const int i = heap.back().i; heap.pop_back(); const Stop c = st[size_t(i)];
			const int64_t id = int64_t(std::llround(c.y)) * 4000037 + std::llround(std::max(-1e6, c.lo)); if (seen[id] < c.cost) continue;
			X.clear(); nearest(xs, c.lo + 8, c.hi - 8, c.x, 8, X); nearest(xs, c.lo + 8, c.hi - 8, b.x, 8, X); std::sort(X.begin(), X.end()); X.erase(std::unique(X.begin(), X.end()), X.end());
			for (size_t x0 : X) for (int k = 0; k < 5; ++k)
			{
				static const int step[] = {0, 1, -1, 2, -2}; const double x = xs[x0] + gap * step[k]; if (x < c.lo + 8 || x > c.hi - 8) continue;
				if (c.before < 0 && std::fabs(c.y - a.y) < 1 && x < a.x + 14) continue;
				if (!clearFlat(c.x, x, c.y, -1)) continue;
				const double up = S.ray(Point{x, c.y}, 2, Clear) + Clear, down = S.ray(Point{x, c.y}, 3, Clear) - Clear; if (down - up < 12) break;
				for (const Exit& e : goal)
				{
					if (e.y <= up || e.y >= down || x < e.lo + 8 || x > e.hi - 8 || !clearUp(c.y, e.y, x) || !clearFlat(x, e.x, e.y, w.to)) continue;
					std::vector<Stop> way{c}; for (int q = c.before; q >= 0; q = st[size_t(q)].before) way.push_back(st[size_t(q)]);
					std::reverse(way.begin(), way.end()); points.clear(); const Exit first{way[0].x, way[0].y, 0, 0}; const bool out = std::fabs(first.y - a.y) >= 1, in = std::fabs(e.y - b.y) >= 1;
					if (out) { if (straight()) points.push_back(Point{first.x, a.y}); points.push_back(Point{first.x, first.y}); }
					for (size_t q = 1; q < way.size(); ++q) { points.push_back(Point{way[q].X, way[q - 1].y}); points.push_back(Point{way[q].X, way[q].y}); }
					points.push_back(Point{x, c.y}); points.push_back(Point{x, e.y}); if (in) { points.push_back(Point{e.x, e.y}); if (straight()) points.push_back(Point{e.x, b.y}); }
					for (size_t q = 1; q < points.size();) if (std::fabs(points[q].x - points[q - 1].x) < 1 && std::fabs(points[q].y - points[q - 1].y) < 1) points.erase(points.begin() + std::ptrdiff_t(q)); else ++q;
					for (size_t q = 1; straight() && q + 1 < points.size();) if ((points[q - 1].x == points[q].x && points[q].x == points[q + 1].x) || (points[q - 1].y == points[q].y && points[q].y == points[q + 1].y)) points.erase(points.begin() + std::ptrdiff_t(q)); else ++q;
					if (behind(wire, points)) continue;
					std::vector<Point> all{a}; all.insert(all.end(), points.begin(), points.end()); all.push_back(b); const size_t last = all.size() > 4 ? all.size() - 4 : 0;
					for (size_t q = 0; q + 1 < all.size(); ++q) { const int to = q > last ? w.to : -1; if (std::fabs(all[q].y - all[q + 1].y) < 1) H.add(all[q].x, all[q + 1].x, all[q].y, pin, to); else if (std::fabs(all[q].x - all[q + 1].x) < 1) V.add(all[q].y, all[q + 1].y, all[q].x, pin, to); }
					return true;
				}
				Y.clear(); nearest(ys, up, down, c.y, 8, Y); nearest(ys, up, down, b.y, 10, Y);
				for (size_t row : Y)
				{
					const double y = ys[row], price = c.cost + std::fabs(x - c.x) + std::fabs(y - c.y) + 60; const std::pair<double, double> f = stretch(row, x); if (f.second - f.first < 24) continue;
					const auto old = seen.find(int64_t(std::llround(y)) * 4000037 + std::llround(std::max(-1e6, f.first))); if (old != seen.end() && old->second <= price) continue;
					if (std::fabs(y - c.y) < 8 || !clearUp(c.y, y, x)) continue;
					if (!H.isFree(x - 8, x + 8, y, pin, gap, -1)) continue;
					push(Stop{x, y, f.first, f.second, price, 0, i, x});
				}
				break;
			}
		}
		return false;
	}

	/** Slides the lanes of a way until nothing is in the way. */
	bool fit(Way& w, Point a, Point b, int pin, int wire, bool big, std::vector<Point>& way) const
	{
		const Way c = w; const int to = g.wires[size_t(wire)].to; const bool out = std::fabs(c.y1 - a.y) >= 1, in = std::fabs(c.y2 - b.y) >= 1; static const int step[] = {0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5, 6, -6};
		for (int i = 0; i < (c.same ? 5 : 13); ++i)
		{
			const double X = c.same ? c.X : c.X + gap * step[i]; if (!c.same && ((!out && X < a.x + 14) || (!in && X > b.x - 14))) continue;
			if (c.same)
			{
				w.y1 = w.y2 = c.y1 + gap * step[i]; if (i && (!out || !in)) return false;
				if (!flat(c.x0, c.x1, w.y1, pin) || (straight() && ((out && !upright(a.y, w.y1, c.x0, pin)) || (in && !upright(w.y2, b.y, c.x1, pin, to))))) continue;
			}
			else
			{
				bool ok = false;
				for (int k = 0; k < (out ? 5 : 1) && !ok; ++k) { w.y1 = c.y1 + gap * step[k]; ok = flat(c.x0, X, w.y1, pin) && (!out || !straight() || upright(a.y, w.y1, c.x0, pin)); }
				if (!ok) continue;
				ok = false;
				for (int k = 0; k < (in ? 5 : 1) && !ok; ++k) { w.y2 = c.y2 + gap * step[k]; ok = flat(X, c.x1, w.y2, pin, to) && upright(w.y1, w.y2, X, pin) && (!in || !straight() || upright(w.y2, b.y, c.x1, pin, to)); }
				if (!ok) continue;
			}
			way.clear(); auto put = [&](double x, double y) { if (way.empty() || std::fabs(way.back().x - x) >= 1 || std::fabs(way.back().y - y) >= 1) way.push_back(Point{x, y}); };
			if (straight())
			{
				if (out) { put(w.x0, a.y); put(w.x0, w.y1); } if (!w.same) { put(X, w.y1); put(X, w.y2); } if (in) { put(w.x1, w.y2); put(w.x1, b.y); }
				for (size_t k = 1; k + 1 < way.size();) if ((way[k - 1].x == way[k].x && way[k].x == way[k + 1].x) || (way[k - 1].y == way[k].y && way[k].y == way[k + 1].y)) way.erase(way.begin() + std::ptrdiff_t(k)); else ++k;
				if (way.empty()) continue;
			}
			else
			{
				bool good = false;
				for (int drops = big ? 1 : 0; drops < 2 && !good; ++drops)
				{
					way.clear(); if (out) put(w.x0, w.y1); if (!w.same) { put(X, w.y1); if (drops) for (double d = 340; std::fabs(w.y2 - w.y1) - d > 60; d += 340) put(X, w.y1 + (w.y2 > w.y1 ? d : -d)); put(X, w.y2); } if (in) put(w.x1, w.y2);
					good = !way.empty() && !behind(wire, way);
				}
				if (!good) continue;
			}
			w.X = X; return true;
		}
		return false;
	}
};
}

std::vector<Route> route(const Graph& g, const Options& o) { return Router(g, o).run(); }
}
