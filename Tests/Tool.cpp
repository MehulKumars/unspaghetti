// unspaghetti_tool <file> [wires=leave|curves|straight|points] [all] [boxes=off] [columns=<n>] [quiet] [again] [event=<node>] [svg=<folder>] [save=<file>]    measures every graph of a file before and after a tidy.
// unspaghetti_tool program <before> <after>    compares two listings made with get_program(), as if no function acted by itself.
// event: only the event of that node is tidied. save: writes the tidy graphs into a file of the same format.
#include "GraphFile.h"
#include "Unspaghetti/Program.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

using namespace unspaghetti;
static void svg(const std::string& path, const Graph& g, const std::vector<Route>& routes, Wires style)
{
	std::ofstream f(path); Rect b = measure(g, routes, style).bounds; const double p = 60;      // nodes and comment boxes
	for (const Node& n : g.nodes) if (n.comment && n.w > 0) { b.x0 = std::min(b.x0, n.x); b.y0 = std::min(b.y0, n.y); b.x1 = std::max(b.x1, n.x + n.w); b.y1 = std::max(b.y1, n.y + n.h); }
	f << "<svg xmlns='http://www.w3.org/2000/svg' viewBox='" << b.x0 - p << " " << b.y0 - p << " " << b.w() + 2 * p << " " << b.h() + 2 * p << "' style='background:#1b1c1e'>\n";
	auto tint = [](const Node& n) { return n.title.rfind("Never runs", 0) == 0 || n.title.rfind("Not used", 0) == 0 ? "#c0483c" : n.font > 24 ? "#4c86c6" : "#8fa3ad"; };
	for (const Node& n : g.nodes) if (n.comment && n.w > 0) f << "<rect x='" << n.x << "' y='" << n.y << "' width='" << n.w << "' height='" << n.h << "' rx='4' fill='" << tint(n) << "' fill-opacity='.12' stroke='" << tint(n) << "' stroke-width='2'/>\n";
	std::vector<const Route*> way(g.wires.size(), nullptr); for (const Route& r : routes) way[size_t(r.wire)] = &r;
	for (size_t i = 0; i < g.wires.size(); ++i)
	{
		const std::vector<Point> l = drawn(wireStart(g, g.wires[i]), wireEnd(g, g.wires[i]), way[i] ? way[i]->points : std::vector<Point>(), way[i] ? style : Wires::Leave);
		f << "<polyline fill='none' stroke='" << (g.pins[size_t(g.wires[i].from)].exec ? "#fff" : way[i] ? "#fb5" : "#6af") << "' stroke-width='" << (g.pins[size_t(g.wires[i].from)].exec ? 4 : 2.5) << "' points='"; for (const Point& q : l) f << int(q.x) << "," << int(q.y) << " "; f << "'/>\n";
	}
	if (style == Wires::Points) for (const Knot& q : knots(g, routes).points) f << "<circle cx='" << q.at.x << "' cy='" << q.at.y << "' r='6' fill='" << (g.pins[size_t(q.pin)].exec ? "#fff" : "#fb5") << "'/>\n";
	auto esc = [](const std::string& s) { std::string o; for (char c : s) o += c == '<' ? std::string("&lt;") : c == '&' ? std::string("&amp;") : std::string(1, c); return o; };
	for (const Node& n : g.nodes)
	{
		if (n.comment) { if (n.w > 0) f << "<text x='" << n.x + 10 << "' y='" << n.y + n.font * 1.33 + 4 << "' font-size='" << n.font * 1.33 << "' font-family='Roboto,Arial' font-weight='700' fill='#dfe6ea'>" << esc(n.title) << "</text>\n"; continue; }
		if (n.reroute) { f << "<circle cx='" << n.x + n.w / 2 << "' cy='" << n.y + n.h / 2 << "' r='6' fill='#9ab'/>\n"; continue; }
		const size_t k = size_t(&n - g.nodes.data()); bool exec = false; for (const Pin& p : g.pins) exec |= p.node == int(k) && p.exec; const std::string& t = n.title;
		f << "<rect x='" << n.x << "' y='" << n.y << "' width='" << n.w << "' height='" << n.h << "' rx='7' fill='#23272c' stroke='#0b0c0d' stroke-width='2'/><path d='M" << n.x + 1 << " " << n.y + 24 << "v-16a7 7 0 0 1 7-7h" << n.w - 16 << "a7 7 0 0 1 7 7v16z' fill='" << (n.event ? "#8c2320" : exec ? "#2c5578" : "#3d6b45") << "'/><text x='" << n.x + 10 << "' y='" << n.y + 17 << "' font-size='13' font-weight='600' font-family='Roboto,Arial' fill='#fff'>" << esc(t) << "</text>\n";
		for (const Pin& p : g.pins)
		{
			if (p.node != int(k) || p.hidden) continue; const double x = p.out ? n.x + n.w - 10 : n.x + 10, y = n.y + p.y;
			if (p.exec) f << "<path d='M" << x - 5 << " " << y - 5 << "h5l5 5l-5 5h-5z' fill='#fff'/>"; else f << "<circle cx='" << x << "' cy='" << y << "' r='4.5' fill='#6af'/>";
			if (!p.label.empty()) f << "<text x='" << (p.out ? x - 11 : x + 11) << "' y='" << y + 4 << "' font-size='11' font-family='Roboto,Arial' fill='#cfd6da'" << (p.out ? " text-anchor='end'" : "") << ">" << esc(p.label) << "</text>"; f << "\n";
		}
	}
	f << "</svg>\n";
}

static int program(const char* before, const char* after)
{
	auto text = [](const char* path) { std::ifstream f(path, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()); };
	const auto t = std::chrono::steady_clock::now(); const ProgramCheck r = comparePrograms(text(before), text(after), [](const std::string& f) { return f.find("Random") != std::string::npos ? Does::Random : Does::Calculate; }); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
	const char* say[] = {"identical", "the same steps, blocks lie elsewhere", "the same steps, independent calculations in another order", "DIFFERENT"}; std::printf("%s (%.0f ms)\n", say[int(r.same)], ms); if (r.same != Sameness::Different) return 0;
	std::printf("in %s\nbefore: %s\nafter: %s\n", r.function.c_str(), r.before.c_str(), r.after.c_str()); return 1;
}

int main(int c, char** v)
{
	if (c == 4 && !std::strcmp(v[1], "program")) return program(v[2], v[3]);
	if (c < 2) { std::printf("unspaghetti_tool <file> [wires=leave|curves|straight|points] [all] [boxes=off] [columns=<n>] [quiet] [again] [event=<node>] [svg=<folder>] [save=<file>]\n"); return 2; }
	Options o; bool quiet = false, again = false; int unstable = 0, moved = 0, event = -1, boxes = 0, otherBoxes = 0; std::string folder, save;
	for (int i = 2; i < c; ++i) { const std::string a = v[i]; if (a == "wires=leave") { o.wires = Wires::Leave; o.plainWires = true; } else if (a == "wires=curves") o.wires = Wires::Curves; else if (a == "wires=points") o.wires = Wires::Points; else if (a == "all") o.allWiresStraight = true; else if (a == "quiet") quiet = true; else if (a == "again") again = true; else if (a.rfind("svg=", 0) == 0) folder = a.substr(4); else if (a.rfind("save=", 0) == 0) save = a.substr(5); else if (a.rfind("event=", 0) == 0) event = std::atoi(a.c_str() + 6); else if (a == "boxes=off") o.eventBoxes = o.sectionBoxes = o.neverRunsBox = false; else if (a.rfind("columns=", 0) == 0) o.columns = std::atoi(a.c_str() + 8); }
	std::ofstream file; if (!save.empty()) file.open(save, std::ios::binary); std::ifstream in(v[1]); Graph g; Metrics A, B; double ms = 0, worst = 0; int graphs = 0, kept = 0, partly = 0, own = 0, lanes = 0, points = 0, shared = 0, textsA = 0, textsB = 0; size_t big = 0;
	auto sum = [](Metrics& t, const Metrics& m) { t.nodes += m.nodes; t.wires += m.wires; t.overlaps += m.overlaps; t.hidden += m.hidden; t.crossings += m.crossings; t.backwards += m.backwards; t.boxCuts += m.boxCuts; t.wireLength += m.wireLength; t.score += m.score; };
	auto show = [](const char* t, const Metrics& m) { std::printf("  %-7s overlap %5d hidden %5d cross %6d back %5d cuts %4d length %8.0f size %6.0fx%-6.0f score %d\n", t, m.overlaps, m.hidden, m.crossings, m.backwards, m.boxCuts, m.wireLength / (m.wires ? m.wires : 1), m.bounds.w(), m.bounds.h(), m.score); };
	while (readGraph(in, g))
	{
		const auto t0 = std::chrono::steady_clock::now(); const Result r = event < 0 ? tidy(g, o) : tidyEvents(g, {event}, o); const double t = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		const Graph h = applied(g, r); const Metrics a = measure(g), b = measure(h, r.routes, o.wires); sum(A, a); sum(B, b); ms += t; if (t > worst) { worst = t; big = g.nodes.size(); } ++graphs; textsA += coveredTexts(g); textsB += coveredTexts(h); kept += r.commentsKept; partly += r.commentsPartly;
		for (const Node& n : g.nodes) own += n.comment; lanes += int(r.routes.size()); for (const Route& q : r.routes) points += int(q.points.size()); shared += int(knots(h, r.routes).points.size());
		if (!quiet) { std::printf("%d nodes %d wires %.1f ms\n", a.nodes, a.wires, t); show("before", a); show("after", b); }
		if (again)      // a second tidy must not move anything
		{
			const Result q = event < 0 ? tidy(h, o) : tidyEvents(h, {event}, o); int k = 0; for (size_t i = 0; i < g.nodes.size(); ++i) if (!g.nodes[i].comment) k += q.pos[i].x != r.pos[i].x || q.pos[i].y != r.pos[i].y;
			int other = 0; for (const Box& a : r.boxes) { bool same = false; for (const Box& b : q.boxes) same = same || (a.title == b.title && std::floor(a.r.x0) == std::floor(b.r.x0) && std::floor(a.r.y0) == std::floor(b.r.y0) && std::ceil(a.r.w()) == std::ceil(b.r.w()) && std::ceil(a.r.h()) == std::ceil(b.r.h())); other += !same; } boxes += int(r.boxes.size()); otherBoxes += other;
			if (k) { ++unstable; moved += k; std::printf("graph %d: a second tidy moves %d of %d nodes\n", graphs, k, a.nodes); }
		}
		if (file.is_open()) writeGraph(file, h);
		if (!folder.empty()) { svg(folder + "/" + std::to_string(graphs) + "_before.svg", g, {}, Wires::Leave); svg(folder + "/" + std::to_string(graphs) + "_after.svg", h, r.routes, o.wires); }
	}
	if (again) std::printf("second tidy: %d graphs change, %d nodes, %d of %d boxes\n", unstable, moved, otherBoxes, boxes);
	A.score /= graphs ? graphs : 1; B.score /= graphs ? graphs : 1;
	std::printf("%d graphs, %d nodes, %d wires, %.0f ms in all, slowest %.0f ms (%d nodes), own boxes kept %d of %d (%d partly), lanes %d with %d points (%d when shared)\n", graphs, A.nodes, A.wires, ms, worst, int(big), kept, own, partly, lanes, points, shared); show("before", A); show("after", B); std::printf("  comments with covered text: %d before, %d after\n", textsA, textsB);
	return 0;
}
