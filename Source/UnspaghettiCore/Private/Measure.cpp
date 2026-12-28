// How wires are really drawn, and what a person would trip over.
#include "Internal.h"
#include <unordered_set>

namespace unspaghetti
{
TextSize textSize(const std::string& s)
{
	TextSize t; int n = 0;
	for (unsigned char c : s) { if (c == '\n') { ++t.lines; n = 0; } else if (c != '\r' && (c & 0xC0) != 0x80) t.longest = std::max(t.longest, ++n); }
	return t;
}

int textLines(const std::string& s, double width, double font)
{
	const double room = std::max(40.0, width - 20); int lines = 0;
	for (size_t a = 0; a <= s.size();) { const size_t e = std::min(s.find('\n', a), s.size()); lines += std::max(1, int(std::ceil(textSize(s.substr(a, e - a)).longest * font * .74 / room - .01))); a = e + 1; }
	return lines;
}

Rect titleBar(const Node& box) { return Rect{box.x, box.y, box.x + box.w, box.y + std::min(box.h, barHeight(box.font, textLines(box.title, box.w, box.font)))}; }

Point wireStart(const Graph& g, const Wire& w) { const Pin& p = g.pins[size_t(w.from)]; const Node& n = g.nodes[size_t(p.node)]; return Point{n.x + n.w, n.y + p.y}; }
Point wireEnd(const Graph& g, const Wire& w) { const Pin& p = g.pins[size_t(w.to)]; const Node& n = g.nodes[size_t(p.node)]; return Point{n.x, n.y + p.y}; }

Space::Space(const std::vector<Rect>& rects) : R(rects)
{
	if (R.empty()) return;
	lo = Point{R[0].x0, R[0].y0}; hi = Point{R[0].x1, R[0].y1};
	for (const Rect& r : R) { lo.x = std::min(lo.x, r.x0); lo.y = std::min(lo.y, r.y0); hi.x = std::max(hi.x, r.x1); hi.y = std::max(hi.y, r.y1); }
	const double cap = 8.0 * double(R.size()) + 64;
	while ((hi.x - lo.x) / sx * ((hi.y - lo.y) / sy) > cap) { sx *= 1.5; sy *= 1.5; }
	nx = int((hi.x - lo.x) / sx) + 1; ny = int((hi.y - lo.y) / sy) + 1; cells.resize(size_t(nx) * size_t(ny));
	for (size_t i = 0; i < R.size(); ++i)
		for (int y = cy(R[i].y0); y <= cy(R[i].y1); ++y) for (int x = cx(R[i].x0); x <= cx(R[i].x1); ++x) cells[size_t(y) * size_t(nx) + size_t(x)].push_back(int(i));
}

namespace
{
bool lineInRect(Point a, Point b, const Rect& r)
{
	double t0 = 0, t1 = 1; const double dx = b.x - a.x, dy = b.y - a.y;
	const double p[4] = {-dx, dx, -dy, dy}, q[4] = {a.x - r.x0, r.x1 - a.x, a.y - r.y0, r.y1 - a.y};
	for (int i = 0; i < 4; ++i)
	{
		if (std::fabs(p[i]) < 1e-9) { if (q[i] <= 0) return false; continue; }
		const double t = q[i] / p[i]; if (p[i] < 0) t0 = std::max(t0, t); else t1 = std::min(t1, t);
		if (t0 >= t1) return false;
	}
	return true;
}
double side(Point a, Point b, Point c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }
bool meet(Point a, Point b, Point c, Point d) { return side(a, b, c) * side(a, b, d) < 0 && side(c, d, a) * side(c, d, b) < 0; }
Rect hull(Point a, Point b) { return Rect{std::min(a.x, b.x) - .5, std::min(a.y, b.y) - .5, std::max(a.x, b.x) + .5, std::max(a.y, b.y) + .5}; }
}

bool passesBehind(const Space& s, const std::vector<Point>& line, int ownA, int ownB)
{
	for (size_t i = 0; i + 1 < line.size(); ++i)
		if (s.any(hull(line[i], line[i + 1]), [&](int k)
		{
			Rect r = s.all()[size_t(k)];
			if (k == ownA || k == ownB) { r = Rect{r.x0 + 10, r.y0 + 4, r.x1 - 10, r.y1 - 4}; if (r.x0 >= r.x1 || r.y0 >= r.y1) return false; }      // a wire may touch its own two nodes, not pass behind them
			return lineInRect(line[i], line[i + 1], r);
		})) return true;
	return false;
}

void bend(Point a, Point b, bool turnedA, bool turnedB, std::vector<Point>& line)
{
	// GraphEditorSettings.cpp, ComputeSplineTangent, with the default settings of the editor.
	const double dx = b.x - a.x, dy = std::fabs(b.y - a.y);
	const double h = (dx >= 0 ? std::min(dx, 1000.0) + std::min(dy, 1000.0) : 2 * std::min(-dx, 200.0) + 1.5 * std::min(dy, 200.0)) / 3;
	const Point p{a.x + (turnedA ? -h : h), a.y}, q{b.x - (turnedB ? -h : h), b.y};
	const double m = std::max(std::hypot(a.x - 2 * p.x + q.x, a.y - 2 * p.y + q.y), std::hypot(p.x - 2 * q.x + b.x, p.y - 2 * q.y + b.y));
	const int n = std::max(1, std::min(96, int(std::ceil(std::sqrt(.75 * m)))));     // never more than a pixel off the curve
	for (int i = 1; i <= n; ++i)
	{
		const double t = double(i) / n, s = 1 - t, c0 = s * s * s, c1 = 3 * t * s * s, c2 = 3 * t * t * s, c3 = t * t * t;
		line.push_back(Point{c0 * a.x + c1 * p.x + c2 * q.x + c3 * b.x, c0 * a.y + c1 * p.y + c2 * q.y + c3 * b.y});
	}
}

std::vector<Point> drawnEnds(Point a, Point b, const std::vector<Point>& between, Wires style, bool turnedA, bool turnedB)
{
	std::vector<Point> l{a};
	if (style == Wires::Straight && !between.empty()) { l.insert(l.end(), between.begin(), between.end()); l.push_back(b); return l; }
	std::vector<Point> k{a}; k.insert(k.end(), between.begin(), between.end()); k.push_back(b);
	const size_t n = k.size();
	auto turned = [&](size_t j) { return j == 0 ? turnedA : j == n - 1 ? turnedB : k[j + 1].x < k[j - 1].x; };
	for (size_t j = 0; j + 1 < n; ++j) bend(k[j], k[j + 1], turned(j), turned(j + 1), l);
	return l;
}
std::vector<Point> drawn(Point a, Point b, const std::vector<Point>& between, Wires style) { return drawnEnds(a, b, between, style, false, false); }

std::vector<char> turnedReroutes(const Graph& g)
{
	std::vector<double> l(g.nodes.size(), 0), r(g.nodes.size(), 0); std::vector<int> nl(g.nodes.size(), 0), nr(g.nodes.size(), 0); std::vector<char> t(g.nodes.size(), 0);
	for (const Wire& w : g.wires)
	{
		const size_t a = size_t(g.pins[size_t(w.from)].node), b = size_t(g.pins[size_t(w.to)].node);
		if (g.nodes[a].reroute) { r[a] += wireEnd(g, w).x; ++nr[a]; }
		if (g.nodes[b].reroute) { l[b] += wireStart(g, w).x; ++nl[b]; }
	}
	for (size_t i = 0; i < t.size(); ++i) t[i] = g.nodes[i].reroute && nl[i] && nr[i] && r[i] / nr[i] < l[i] / nl[i];
	return t;
}

Metrics measure(const Graph& g, const std::vector<Route>& routes, Wires style)
{
	Metrics m; std::vector<Rect> R; std::vector<int> id(g.nodes.size(), -1), solid; bool first = true; int boxes = 0;
	for (size_t i = 0; i < g.nodes.size(); ++i)
	{
		const Node& n = g.nodes[i]; if (n.comment) { boxes += n.w > 0; continue; }
		++m.nodes; const Rect r = at(n); if (first) { m.bounds = r; first = false; } else grow(m.bounds, r);
		if (n.reroute) continue;
		id[i] = int(R.size()); solid.push_back(int(i)); R.push_back(Rect{r.x0 + 3, r.y0 + 3, r.x1 - 3, r.y1 - 3});
	}
	const Space S(R);
	{
		std::unordered_set<uint64_t> seen;
		for (size_t i = 0; i < R.size(); ++i) S.any(R[i], [&](int j) { if (size_t(j) > i) seen.insert(uint64_t(i) << 32 | uint32_t(j)); return false; });
		m.overlaps = int(seen.size());
	}
	for (size_t i = 0; i < g.nodes.size(); ++i)
	{
		const Node& c = g.nodes[i]; if (!c.comment || c.w <= 0) continue; const Rect r = at(c);
		bool cut = S.any(r, [&](int j) { return cuts(S.all()[size_t(j)], r); });
		for (size_t j = 0; j < g.nodes.size() && !cut; ++j) cut = j != i && g.nodes[j].comment && g.nodes[j].w > 0 && cuts(at(g.nodes[j]), r);
		m.boxCuts += cut;
	}
	const std::vector<char> turned = turnedReroutes(g); std::vector<const Route*> way(g.wires.size(), nullptr);
	for (const Route& r : routes) if (r.wire >= 0 && size_t(r.wire) < way.size()) way[size_t(r.wire)] = &r;
	struct Seg { Point a, b; int wire; }; std::vector<Seg> segs; std::vector<Rect> hulls;
	for (size_t i = 0; i < g.wires.size(); ++i)
	{
		const Wire& w = g.wires[i]; const int na = g.pins[size_t(w.from)].node, nb = g.pins[size_t(w.to)].node; const Point a = wireStart(g, w), b = wireEnd(g, w);
		++m.wires; m.backwards += b.x < a.x;
		const std::vector<Point> l = drawnEnds(a, b, way[i] ? way[i]->points : std::vector<Point>(), way[i] ? style : Wires::Leave, turned[size_t(na)] != 0, turned[size_t(nb)] != 0);
		if (passesBehind(S, l, id[size_t(na)], id[size_t(nb)])) { ++m.hidden; m.hiddenWires.push_back(int(i)); }
		for (size_t j = 0; j + 1 < l.size(); ++j) { m.wireLength += std::hypot(l[j + 1].x - l[j].x, l[j + 1].y - l[j].y); segs.push_back({l[j], l[j + 1], int(i)}); hulls.push_back(hull(l[j], l[j + 1])); }
	}
	{
		const Space T(hulls); std::unordered_set<uint64_t> pairs;
		for (size_t i = 0; i < segs.size(); ++i)
		{
			const Wire& w = g.wires[size_t(segs[i].wire)]; const int a = g.pins[size_t(w.from)].node, b = g.pins[size_t(w.to)].node;
			T.any(hulls[i], [&](int j)
			{
				const Seg& s = segs[size_t(j)]; if (s.wire <= segs[i].wire) return false;
				if (!meet(segs[i].a, segs[i].b, s.a, s.b)) return false;
				const Wire& v = g.wires[size_t(s.wire)]; const int c = g.pins[size_t(v.from)].node, d = g.pins[size_t(v.to)].node;
				if (a != c && a != d && b != c && b != d) pairs.insert(uint64_t(segs[i].wire) << 32 | uint32_t(s.wire));
				return false;
			});
		}
		m.crossings = int(pairs.size());
	}
	// docs/SCORE.md explains the weights.
	const double n = std::max(1, m.nodes), w = std::max(1, m.wires); auto part = [](double v, double worst) { return std::min(1.0, std::max(0.0, v / worst)); };
	const double bad = 30 * part(m.overlaps / n, .10) + 25 * part(m.hidden / w, .25) + 20 * part(m.crossings / w, 3) + 10 * part(m.backwards / w, .25)
		+ 5 * part(double(m.boxCuts) / std::max(1, boxes), .5) + 10 * part(m.wireLength / w - 400, 2000);
	m.score = m.nodes ? int(std::floor(100 - bad + .5)) : 100;
	return m;
}

bool worthIt(const Metrics& before, const Metrics& after, int gain) { return gain <= 0 || (after.hidden <= before.hidden && (after.overlaps < before.overlaps || after.score - before.score >= gain)); }
}
