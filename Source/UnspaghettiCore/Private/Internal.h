#pragma once
#include "Unspaghetti/Core.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>

namespace unspaghetti
{
/** One output of a Sequence or Switch, laid out as a list entry. */
struct Section { int splitter = -1; int pin = -1; int first = -1; Rect r; int level = 0; std::vector<int> members; int root = -1; };

/** An event with everything that hangs on it. */
struct Block { int root = -1; Rect r; bool live = true; };

struct Layout
{
	std::vector<Point> pos;
	std::vector<char> placed;
	std::vector<Block> blocks;
	std::vector<Section> sections;
	std::vector<int> blockOf;      // block of every node, -1 = comment or held node
	std::vector<int> ownerOf;      // step that a helper node belongs to, itself for steps
	std::vector<int> order;        // steps in the order they run
};

Layout layoutBlocks(const Graph& g, const Options& o, const std::vector<char>& held);

/** Headlines: the title of every event, and who calls it. */
std::vector<std::string> eventTitles(const Graph& g, const Layout& L);

/** tidy() for graphs without an execution line. */
Result tidyFlow(const Graph& g, const Options& o);

/** Sizes in reading order -> columns with the best overall shape. wanted 0 = as many as fit best. */
std::vector<std::vector<int>> packColumns(const std::vector<Point>& size, int wanted);

inline double snapTo(double v, int grid) { return grid > 1 ? std::floor(v / grid + 0.5) * grid : std::floor(v + 0.5); }
inline bool touch(const Rect& a, const Rect& b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }
inline bool inside(const Rect& a, const Rect& b) { return a.x0 >= b.x0 && a.y0 >= b.y0 && a.x1 <= b.x1 && a.y1 <= b.y1; }
/** The two borders cut each other: they touch and neither holds the other. */
inline bool cuts(const Rect& a, const Rect& b) { return touch(a, b) && !inside(a, b) && !inside(b, a); }
inline void grow(Rect& a, const Rect& b) { a.x0 = std::min(a.x0, b.x0); a.y0 = std::min(a.y0, b.y0); a.x1 = std::max(a.x1, b.x1); a.y1 = std::max(a.y1, b.y1); }
inline Rect at(const Node& n, Point p) { return Rect{p.x, p.y, p.x + n.w, p.y + n.h}; }
inline Rect at(const Node& n) { return Rect{n.x, n.y, n.x + n.w, n.y + n.h}; }

/** Node k lies in the comment box b, judged by its top left corner. */
inline bool holds(const Node& b, const Node& k) { return b.x - 4 <= k.x && b.y - 4 <= k.y && k.x + std::min(60.0, k.w) <= b.x + b.w + 4 && k.y + std::min(20.0, k.h) <= b.y + b.h + 4; }

inline double gridDown(double v, int grid) { return grid > 1 ? std::floor(v / grid) * grid : std::floor(v); }
inline double gridUp(double v, int grid) { return grid > 1 ? std::ceil(v / grid) * grid : std::ceil(v); }

/** Longest line and number of lines of a comment text. Counts letters, not bytes. */
struct TextSize { int longest = 0, lines = 1; };
TextSize textSize(const std::string& s);
/** Lines that the text takes in a box of this width, where long lines are broken. */
int textLines(const std::string& s, double width, double font);
/** Height of the title bar of a comment box. */
inline double barHeight(double font, int lines = 1) { return font * 1.33 * lines + 14; }
Rect titleBar(const Node& box);

/** Rectangles in a coarse grid, so that "what is here" does not look at every node. */
class Space
{
public:
	explicit Space(const std::vector<Rect>& rects);
	const std::vector<Rect>& all() const { return R; }
	/** Calls f(index) for every rectangle that overlaps q; stops and returns true as soon as f does. */
	template <class F> bool any(const Rect& q, F f) const
	{
		if (R.empty() || q.x1 <= lo.x || q.y1 <= lo.y || q.x0 >= hi.x || q.y0 >= hi.y) return false;
		const int cx0 = cx(q.x0), cx1 = cx(q.x1), cy0 = cy(q.y0), cy1 = cy(q.y1);
		for (int y = cy0; y <= cy1; ++y) for (int x = cx0; x <= cx1; ++x)
			for (int i : cells[size_t(y) * size_t(nx) + size_t(x)])
			{
				const Rect& r = R[size_t(i)];
				if (r.x0 < q.x1 && r.x1 > q.x0 && r.y0 < q.y1 && r.y1 > q.y0 && f(i)) return true;
			}
		return false;
	}
	bool anyAt(const Rect& q) const { return any(q, [](int) { return true; }); }
	/** How far a straight lane of half width c runs from p before it meets a rectangle. dir: 0 left, 1 right, 2 up, 3 down. */
	double ray(Point p, int dir, double c) const;
private:
	int cx(double v) const { return std::max(0, std::min(nx - 1, int((v - lo.x) / sx))); }
	int cy(double v) const { return std::max(0, std::min(ny - 1, int((v - lo.y) / sy))); }
	std::vector<Rect> R;
	std::vector<std::vector<int>> cells;
	Point lo, hi;
	double sx = 256, sy = 128;
	int nx = 1, ny = 1;
};

/** The line passes behind one of the rectangles (the two nodes it belongs to do not count). */
bool passesBehind(const Space& s, const std::vector<Point>& line, int ownA, int ownB);

/** One wire segment as the editor draws it, appended to `line` without its first point. A turned end is a reroute
 *  point whose next point lies left of its previous one: the editor lets the wire leave it on the other side. */
void bend(Point a, Point b, bool turnedA, bool turnedB, std::vector<Point>& line);

/** Reroute points of the graph that the editor draws turned round. */
std::vector<char> turnedReroutes(const Graph& g);

/** drawn(), with the ends turned when they are reroute points. */
std::vector<Point> drawnEnds(Point a, Point b, const std::vector<Point>& between, Wires style, bool turnedA, bool turnedB);
}
