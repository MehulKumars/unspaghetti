// Unspaghetti core: turns a node graph into a readable one. Plain C++17, no Unreal types, no global state,
// safe to run on any thread. The editor module fills a Graph, calls tidy() and applies the Result.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#ifdef __UNREAL__
#include "HAL/Platform.h"      // the build tool sets the export macro, this header gives it a meaning
#endif
#ifndef UNSPAGHETTICORE_API
#define UNSPAGHETTICORE_API
#endif

namespace unspaghetti
{
struct Point { double x = 0, y = 0; };
struct Rect
{
	double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	double w() const { return x1 - x0; }
	double h() const { return y1 - y0; }
};

/** Where an event is placed in the reading order. Lower comes first. */
enum class Rank : uint8_t { Start = 0, Tick = 1, Overlap = 2, Event = 3, Input = 4, Bound = 5, Custom = 6, Other = 7 };

struct Pin
{
	int node = -1;
	bool out = false;
	bool exec = false;
	bool hidden = false;
	double y = 0;            // middle of the pin, measured from the top of its node
	std::string label;       // shown on section boxes ("Then 0", "Is Valid")
};

struct Node
{
	double x = 0, y = 0, w = 0, h = 0;
	bool comment = false;    // a comment box, not a node
	bool ours = false;       // comment box made by an earlier tidy: it is replaced, never kept
	bool event = false;      // starts a chain by itself
	bool entry = false;      // function entry, macro input
	bool splitter = false;   // Sequence, Switch, input action: every output is a list entry
	bool reroute = false;
	bool locked = false;     // comment box: everything inside keeps its arrangement
	Rank rank = Rank::Other;
	int calls = -1;          // index of the event this node calls in the same graph
	std::string title;       // event: headline of its box. comment: its text
	std::string gist;        // short name used in headlines; empty = not worth naming
	double font = 18;        // comment boxes
	std::vector<int> pins;   // indices into Graph::pins, top to bottom
};

struct Wire { int from = -1, to = -1; };   // output pin, input pin

struct Graph
{
	std::vector<Node> nodes;
	std::vector<Pin> pins;
	std::vector<Wire> wires;
	bool flow = false;       // no execution line: materials, animation, Niagara, sound. entry marks the outputs of the graph
	UNSPAGHETTICORE_API int addNode(const Node& n);
	UNSPAGHETTICORE_API int addPin(int node, bool out, bool exec, double y, const std::string& label = std::string());
	UNSPAGHETTICORE_API int addWire(int from, int to);
};

enum class Wires : uint8_t
{
	Leave,       // the editor's own curves
	Curves,      // curves over free lanes that the plugin draws itself
	Straight,    // right-angled lanes that the plugin draws itself
	Points       // real reroute points (see knots()), only where a wire would hide, and as few as possible
};

struct Options
{
	double gapX = 76, gapY = 56;       // between steps, between branches
	double helperGapX = 44, helperGapY = 16;
	double wrap = 6400;                // width at which a long row continues on the next line, 0 = never
	int columns = 0;                   // columns of event blocks, 0 = as many as give the best shape
	int grid = 16;
	bool eventBoxes = true;            // a titled box round every event
	bool sectionBoxes = true;          // a titled box round every output of a Sequence or Switch
	int sectionDepth = 2;
	int sectionMinNodes = 4;
	bool neverRunsBox = true;
	bool keepComments = true;          // refit the hand-made boxes; false leaves them where they are
	Wires wires = Wires::Straight;
	bool allWiresStraight = false;     // Straight: also wires that hide behind nothing
	bool plainWires = false;           // graphs without an execution line: the editor draws the wires itself, so the nodes have to stand where its curves stay in sight
	double laneGap = 14;
	bool part = false;                 // the graph is a part of a bigger one: a single event gets its box too
};

struct Box
{
	Rect r;
	std::string title;
	int comment = -1;     // index of the hand-made comment box this one stands for, -1 = new
	int head = -1;        // event or splitter node it belongs to, -1 = none
	int kind = 0;         // 0 start 1 tick 2 input 3 event 4 custom 5 never runs 6 section 7 hand-made
	int level = 0;
	double font = 18;
};

struct Route { int wire = -1; std::vector<Point> points; };   // points between the two pins

struct Metrics
{
	int nodes = 0, wires = 0;
	int overlaps = 0;      // pairs of nodes on top of each other
	int hidden = 0;        // wires that pass behind a node they do not belong to
	int crossings = 0;     // pairs of wires that cross
	int backwards = 0;     // wires that run right to left
	int boxCuts = 0;       // boxes whose border cuts a node or another box
	int neverRuns = 0;
	double wireLength = 0;
	Rect bounds;
	int score = 0;         // 0 to 100, see docs/SCORE.md
	std::vector<int> hiddenWires;
};

struct Result
{
	std::vector<Point> pos;       // one per node; comment boxes hold their new corner when they were refitted
	std::vector<Box> boxes;
	std::vector<Route> routes;
	int commentsKept = 0, commentsPartly = 0;
	std::vector<char> neverRuns;  // one per node
	int again = 0;                // tidyEvents(): nodes that were laid out again, 0 = none of the nodes belongs to an event
};

/** New positions, boxes and lanes. The graph itself is not changed. */
UNSPAGHETTICORE_API Result tidy(const Graph& g, const Options& o = Options());

/** Tidies only the events that these nodes belong to (without an execution line: everything connected with them). Each event keeps its
 *  place, and what would be in its way makes room. Nodes that no event reaches stay where they are. */
UNSPAGHETTICORE_API Result tidyEvents(const Graph& g, const std::vector<int>& nodes, const Options& o = Options());

/** The nodes that tidyEvents() would lay out again for this node. */
UNSPAGHETTICORE_API std::vector<int> eventOf(const Graph& g, int node, const Options& o = Options());

/** Lanes only, for the positions the graph has now. Works on any graph, tidied or not. */
UNSPAGHETTICORE_API std::vector<Route> route(const Graph& g, const Options& o = Options());

/** A reroute point: where it lies, the output pin it belongs to and the point in front of it (-1 = it hangs on the pin itself). */
struct Knot { Point at; int pin = -1; int before = -1; };
struct Knots
{
	std::vector<Knot> points;   // every point comes after the one in front of it
	std::vector<int> last;      // one per wire: the point it now comes from, -1 = straight from its pin
};

/** Routes made with Wires::Points as reroute points. Wires of one output share the points they have in common. */
UNSPAGHETTICORE_API Knots knots(const Graph& g, const std::vector<Route>& routes);

/** What a person would trip over, for the positions the graph has now. */
UNSPAGHETTICORE_API Metrics measure(const Graph& g, const std::vector<Route>& routes = std::vector<Route>(), Wires style = Wires::Leave);

/** Whether a new layout is worth moving everything: overlaps are gone or the score is at least gain points higher, and no more wires are hidden. A gain of 0 always is. */
UNSPAGHETTICORE_API bool worthIt(const Metrics& before, const Metrics& after, int gain);

/** Copy of the graph with the result applied (positions and boxes), so that it can be measured or tidied again. */
UNSPAGHETTICORE_API Graph applied(const Graph& g, const Result& r);

/** The wire as the editor draws it: its curve or its corners, as a line of points. */
UNSPAGHETTICORE_API std::vector<Point> drawn(Point a, Point b, const std::vector<Point>& between, Wires style);

/** Both ends of a wire. */
UNSPAGHETTICORE_API Point wireStart(const Graph& g, const Wire& w);
UNSPAGHETTICORE_API Point wireEnd(const Graph& g, const Wire& w);
}
