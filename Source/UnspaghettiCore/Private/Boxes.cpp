// tidy(): the layout engine places every event, this file packs the events into columns, draws the titled boxes and
// refits the boxes a person made. No box ever cuts a node or another box.
#include "Internal.h"
#include <set>

namespace unspaghetti
{
namespace
{
constexpr double Pad = 48, Head = 128, Between = 64, ColumnGap = 160, GroupPad = 32, GroupHead = 96;

struct Unit                       // what moves as one when the columns are filled
{
	int comment = -1;             // hand-made box round several events
	bool dead = false;            // everything that never runs
	int held = -1;                // locked box, moved with all it holds
	std::vector<int> blocks;
	std::vector<Point> at;        // top left corner of the content of every block, relative to the unit
	double w = 0, h = 0;
};

std::string join(const std::vector<std::string>& v, size_t n)
{
	std::string s; for (size_t i = 0; i < std::min(n, v.size()); ++i) s += (i ? ", " : "") + v[i];
	return v.size() > n ? s + " +" + std::to_string(v.size() - n) : s;
}

std::string cutText(const std::string& s, int letters)
{
	if (textSize(s).longest <= letters) return s;
	std::string o; int n = 0; for (unsigned char c : s) { if ((c & 0xC0) != 0x80 && ++n > std::max(1, letters - 3)) break; o += char(c); }
	while (!o.empty() && (o.back() == ' ' || o.back() == ',')) o.pop_back();
	return o + "...";
}

std::vector<std::vector<int>> fill(const std::vector<Point>& u, double cap)
{
	std::vector<std::vector<int>> c(1); double y = 0;
	for (size_t i = 0; i < u.size(); ++i) { if (y > 0 && y + u[i].y > cap) { c.emplace_back(); y = 0; } c.back().push_back(int(i)); y += u[i].y + Between; }
	return c;
}
}

std::vector<std::vector<int>> packColumns(const std::vector<Point>& u, int wanted)
{
	std::vector<std::vector<int>> best; double score = -1; double tallest = 0, sum = 0; for (const Point& a : u) { tallest = std::max(tallest, a.y); sum += a.y + Between; }
	const int from = wanted > 0 ? wanted : 1, to = wanted > 0 ? wanted : std::min(7, int(u.size()));
	for (int c = from; c <= to; ++c)
	{
		double lo = tallest, hi = sum; while (hi - lo > 32) { const double m = (lo + hi) / 2; if (int(fill(u, m).size()) <= c) hi = m; else lo = m; }
		std::vector<std::vector<int>> q = fill(u, hi); double w = -ColumnGap, h = 0;
		for (const auto& k : q) { double cw = 0, ch = 0; for (int i : k) { cw = std::max(cw, u[size_t(i)].x); ch += u[size_t(i)].y + Between; } w += cw + ColumnGap; h = std::max(h, ch); }
		const double z = std::min(1.7 / std::max(1.0, w), 1 / std::max(1.0, h));
		if (z > score * 1.05) { score = z; best = std::move(q); }
	}
	return best;
}

std::vector<std::string> eventTitles(const Graph& g, const Layout& L)
{
	const size_t n = g.nodes.size(); std::vector<std::vector<std::string>> callers(n); std::vector<std::string> title(n);
	for (size_t k = 0; k < n; ++k)
	{
		const int e = g.nodes[k].calls; if (e < 0 || size_t(e) >= n || !L.placed[k] || L.blocks[size_t(L.blockOf[k])].root < 0) continue;
		const std::string& s = g.nodes[size_t(L.blocks[size_t(L.blockOf[k])].root)].gist; auto& c = callers[size_t(e)]; if (!s.empty() && std::find(c.begin(), c.end(), s) == c.end()) c.push_back(s);
	}
	for (const Block& b : L.blocks) if (b.root >= 0) { const size_t r = size_t(b.root); title[r] = g.nodes[r].title; if (!callers[r].empty()) title[r] = (title[r].empty() ? "Event" : title[r]) + "  (called by " + join(callers[r], 3) + ")"; }
	return title;
}

Result tidy(const Graph& g, const Options& o)
{
	if (g.flow) return tidyFlow(g, o);
	const size_t n = g.nodes.size(); Result out; out.pos.resize(n); out.neverRuns.assign(n, 0);
	for (size_t i = 0; i < n; ++i) out.pos[i] = Point{g.nodes[i].x, g.nodes[i].y};
	auto N = [&](int i) -> const Node& { return g.nodes[size_t(i)]; };

	// ---- hand-made boxes and what they hold
	std::vector<int> mine; for (size_t i = 0; i < n; ++i) if (g.nodes[i].comment && !g.nodes[i].ours && g.nodes[i].w > 0) mine.push_back(int(i));
	std::stable_sort(mine.begin(), mine.end(), [&](int a, int b) { return N(a).w * N(a).h > N(b).w * N(b).h; });
	std::vector<char> held(n, 0); std::vector<int> locked; std::vector<std::vector<int>> heldIn;
	if (o.keepComments) for (int c : mine)
	{
		if (!N(c).locked || held[size_t(c)]) continue;
		locked.push_back(c); heldIn.emplace_back(1, c); held[size_t(c)] = 1;
		for (size_t k = 0; k < n; ++k) if (!held[k] && !g.nodes[k].ours && holds(N(c), g.nodes[k]) && (!g.nodes[k].comment || inside(at(g.nodes[k]), at(N(c))))) { held[k] = 1; heldIn.back().push_back(int(k)); }
	}
	const Layout L = layoutBlocks(g, o, held);
	std::vector<std::vector<int>> in(n), member(L.blocks.size());
	for (size_t k = 0; k < n; ++k) if (L.placed[k]) member[size_t(L.blockOf[k])].push_back(int(k));
	std::vector<int> open; if (o.keepComments) for (int c : mine) if (!held[size_t(c)]) { open.push_back(c); for (size_t k = 0; k < n; ++k) if (L.placed[k] && holds(N(c), g.nodes[k])) in[size_t(c)].push_back(int(k)); }
	auto has = [&](int c, int k) { return std::binary_search(in[size_t(c)].begin(), in[size_t(c)].end(), k); };
	for (size_t b = 0; b < L.blocks.size(); ++b) if (!L.blocks[b].live) for (int k : member[b]) out.neverRuns[size_t(k)] = 1;

	// ---- what stays together
	const bool several = L.blocks.size() > 1 || !locked.empty() || o.part; std::vector<Unit> units; std::vector<int> group(L.blocks.size(), -1); std::vector<char> used(n, 0);
	if (several) for (int c : open)
	{
		std::vector<int> q; for (size_t i = 0; i < L.blocks.size(); ++i) if (L.blocks[i].live && group[i] < 0 && has(c, L.blocks[i].root)) q.push_back(int(i));
		if (q.size() < 2 || q.back() - q.front() + 1 != int(q.size())) continue;
		for (int i : q) group[size_t(i)] = c;
		used[size_t(c)] = 1;
	}
	for (size_t i = 0; i < L.blocks.size(); ++i)
	{
		const bool dead = !L.blocks[i].live;
		if (units.empty() || !((dead && units.back().dead) || (!dead && group[i] >= 0 && units.back().comment == group[i]))) { units.emplace_back(); units.back().dead = dead; units.back().comment = dead ? -1 : group[i]; }
		units.back().blocks.push_back(int(i));
	}
	const bool boxed = several && o.eventBoxes;
	for (Unit& u : units)
	{
		const bool frame = u.dead ? several && o.neverRunsBox : boxed || several; const double side = (frame ? Pad : 0) + (u.comment >= 0 ? GroupPad : 0); double y = u.comment >= 0 ? GroupHead : 0;
		for (size_t j = 0; j < u.blocks.size(); ++j)
		{
			const Rect& r = L.blocks[size_t(u.blocks[j])].r; if (frame && (!u.dead || j == 0)) y += Head;
			u.at.push_back(Point{gridUp(side, o.grid), gridUp(y, o.grid)}); y = u.at.back().y + r.h(); u.w = std::max(u.w, r.w() + 2 * side);
			if (u.dead) y += j + 1 < u.blocks.size() ? 2 * o.gapY : frame ? Pad : 0; else y += (frame ? Pad : 0) + (j + 1 < u.blocks.size() ? Between : 0);
		}
		u.h = y + (u.comment >= 0 ? GroupPad : 0);
	}
	for (size_t i = 0; i < locked.size(); ++i) { Unit u; u.held = int(i); u.w = N(locked[i]).w; u.h = N(locked[i]).h; size_t p = 0; while (p < units.size() && !units[p].dead) ++p; units.insert(units.begin() + std::ptrdiff_t(p), u); }

	// ---- columns
	std::vector<Point> shift(L.blocks.size()), unitAt(units.size());
	{
		std::vector<Point> size; for (const Unit& u : units) size.push_back(Point{u.w, u.h});
		double x = 0; for (const auto& col : units.empty() ? std::vector<std::vector<int>>() : packColumns(size, o.columns))
		{
			double y = 0, w = 0; for (int i : col) { unitAt[size_t(i)] = Point{gridUp(x, o.grid), gridUp(y, o.grid)}; y = unitAt[size_t(i)].y + units[size_t(i)].h + Between; w = std::max(w, units[size_t(i)].w); }
			x += w + ColumnGap;
		}
		// The first event stays where it is, so the view does not jump.
		Point move; if (!L.blocks.empty() && !units.empty() && units[0].held < 0 && L.blocks[0].root >= 0)
		{
			const int r = L.blocks[0].root; const Point p{unitAt[0].x + units[0].at[0].x + L.pos[size_t(r)].x, unitAt[0].y + units[0].at[0].y + L.pos[size_t(r)].y - L.blocks[0].r.y0};
			move = Point{snapTo(N(r).x - p.x, o.grid), snapTo(N(r).y - p.y, o.grid)};
			if (o.grid > 1) { move.x += snapTo(p.x, o.grid) - p.x; move.y += snapTo(p.y, o.grid) - p.y; }
		}
		for (size_t i = 0; i < units.size(); ++i)
		{
			unitAt[i].x += move.x; unitAt[i].y += move.y;
			for (size_t j = 0; j < units[i].blocks.size(); ++j) { const size_t b = size_t(units[i].blocks[j]); shift[b] = Point{unitAt[i].x + units[i].at[j].x, unitAt[i].y + units[i].at[j].y - L.blocks[b].r.y0}; }
			if (units[i].held >= 0) for (int k : heldIn[size_t(units[i].held)]) out.pos[size_t(k)] = Point{N(k).x - N(locked[size_t(units[i].held)]).x + unitAt[i].x, N(k).y - N(locked[size_t(units[i].held)]).y + unitAt[i].y};
		}
	}
	for (size_t k = 0; k < n; ++k) if (L.placed[k]) { const Point d = shift[size_t(L.blockOf[k])]; out.pos[k] = Point{L.pos[k].x + d.x, L.pos[k].y + d.y}; }

	// ---- boxes
	std::vector<Box>& B = out.boxes;
	auto add = [&](const Rect& r, const std::string& title, int kind, int head, int level, double font, int comment = -1)
	{
		Box b; b.r = r; b.kind = kind; b.head = head; b.level = level; b.comment = comment; b.title = title;
		const TextSize t = textSize(title); b.font = std::floor(std::max(12.0, std::min(font, (r.w() - 20) / (.74 * std::max(4, t.longest)))));
		if (comment < 0) b.title = cutText(title, int((r.w() - 20) / (.74 * b.font)));
		B.push_back(b);
	};
	auto frameOf = [&](size_t b) { const Rect& r = L.blocks[b].r; const Point d = shift[b]; return Rect{d.x - Pad, d.y + r.y0 - Head + 8, d.x + r.w() + Pad, d.y + r.y1 + Pad}; };
	const std::vector<std::string> titles = eventTitles(g, L);
	auto text = [&](int c) { return N(c).title.empty() ? std::string("Comment") : N(c).title; };
	if (several) for (size_t i = 0; i < units.size(); ++i)
	{
		const Unit& u = units[i];
		if (u.held >= 0) { for (int k : heldIn[size_t(u.held)]) if (N(k).comment) { const Point p = out.pos[size_t(k)]; Box b; b.r = Rect{p.x, p.y, p.x + N(k).w, p.y + N(k).h}; b.title = N(k).title; b.comment = k; b.kind = 7; b.font = N(k).font; B.push_back(b); ++out.commentsKept; } continue; }
		if (u.dead)
		{
			if (!o.neverRunsBox) continue;
			Rect r = frameOf(size_t(u.blocks[0])); for (int b : u.blocks) { Rect q = frameOf(size_t(b)); q.y0 = std::max(q.y0, r.y0); grow(r, q); }
			add(r, r.w() > 380 ? "Never runs: not connected to any event" : "Never runs", 5, -1, 0, 40); continue;
		}
		if (u.comment >= 0) { add(Rect{unitAt[i].x, unitAt[i].y, unitAt[i].x + u.w, unitAt[i].y + u.h}, text(u.comment), 7, -1, 0, std::max(44.0, N(u.comment).font), u.comment); ++out.commentsKept; }
		for (int b : u.blocks)
		{
			// A hand-made box round this one event is its box.
			const std::vector<int>& s = member[size_t(b)]; int own = -1; const int root = L.blocks[size_t(b)].root;
			for (auto c = open.rbegin(); c != open.rend(); ++c)
			{
				if (used[size_t(*c)] || !has(*c, root)) continue;
				size_t q = 0; for (int k : s) q += has(*c, k); const size_t all = in[size_t(*c)].size(); if (2 * q >= s.size() && 2 * (all - q) <= all) own = *c;
			}
			if (own >= 0) { used[size_t(own)] = 1; ++out.commentsKept; add(frameOf(size_t(b)), text(own), 7, root, 1, std::max(40.0, N(own).font), own); continue; }
			if (!boxed || (s.size() < 3 && u.comment < 0)) continue;
			const Node& e = N(root); const std::string t = titles[size_t(root)].empty() ? "Event" : titles[size_t(root)];
			static const int kind[] = {0, 1, 3, 3, 2, 3, 4, 4}; add(frameOf(size_t(b)), t, kind[size_t(e.rank)], root, 1, 40);
		}
	}
	{
		std::unordered_map<int, double> left; for (const Section& s : L.sections) { auto f = left.find(s.splitter); if (f == left.end()) left[s.splitter] = s.r.x0; else f->second = std::min(f->second, s.r.x0); }
		for (const Section& s : L.sections)
		{
			const Point d = shift[size_t(L.blockOf[size_t(s.splitter)])]; const double y0 = L.blocks[size_t(L.blockOf[size_t(s.splitter)])].r.y0; (void)y0;
			// The boxes of one list line up on the left, unless a node stands in between.
			Rect r = s.r; const double x0 = left[s.splitter];
			if (r.x0 - x0 < 40 && r.x0 > x0)
			{
				const Rect strip{x0 + d.x - 8, r.y0 + d.y - 8, r.x0 + d.x, r.y1 + d.y + 8}; bool free = true;
				for (int k : member[size_t(L.blockOf[size_t(s.splitter)])]) { const Rect a = at(N(k), out.pos[size_t(k)]); free = free && !(a.x0 < strip.x1 && strip.x0 < a.x1 && a.y0 < strip.y1 && strip.y0 < a.y1); }
				if (free) r.x0 = x0;
			}
			std::vector<int> run; for (int k : s.members) if (!N(k).gist.empty() && L.ownerOf[size_t(k)] == k) run.push_back(k);
			std::vector<std::string> names; for (int k : L.order) { if (names.size() >= 3) break; if (std::find(run.begin(), run.end(), k) != run.end() && std::find(names.begin(), names.end(), N(k).gist) == names.end()) names.push_back(N(k).gist); }
			std::string t = g.pins[size_t(s.pin)].label; if (!names.empty()) t += (t.empty() ? "" : ": ") + join(names, 3);
			add(Rect{r.x0 + d.x, r.y0 + d.y, r.x1 + d.x, r.y1 + d.y}, t, 6, s.splitter, 1 + s.level, s.level < 2 ? 26 : 20);
		}
	}

	// ---- the other hand-made boxes: smallest first, so that a bigger one can hold it
	std::vector<Rect> R; std::vector<int> id; for (size_t k = 0; k < n; ++k) if (!g.nodes[k].comment) { R.push_back(at(g.nodes[k], out.pos[k])); id.push_back(int(k)); }
	const Space S(R); std::vector<int> when(n, 1 << 30); for (size_t i = 0; i < L.order.size(); ++i) when[size_t(L.order[i])] = int(i);
	std::vector<std::vector<int>> hang(n); for (size_t k = 0; k < n; ++k) if (L.placed[k]) hang[size_t(L.ownerOf[k])].push_back(int(k));
	std::vector<int> notes; std::vector<std::pair<int, std::vector<int>>> kids;      // finished box -> what it holds
	for (auto it = open.rbegin(); it != open.rend(); ++it)
	{
		const int c = *it; if (used[size_t(c)]) continue;
		std::vector<int> heads; for (int k : in[size_t(c)]) heads.push_back(L.ownerOf[size_t(k)]);
		std::sort(heads.begin(), heads.end(), [&](int a, int b) { return when[size_t(a)] != when[size_t(b)] ? when[size_t(a)] < when[size_t(b)] : a < b; }); heads.erase(std::unique(heads.begin(), heads.end()), heads.end());
		std::vector<int> own; for (int h : heads) if (has(c, h)) own.push_back(h);
		if (!own.empty()) heads = own;
		if (heads.empty()) { notes.push_back(c); continue; }
		const TextSize ts = textSize(text(c)); Rect good; size_t most = 0; std::set<int> goodIn; double goodFont = 0; bool covered = false;      // covered: a node hides a part of the text
		std::vector<char> isIn(n, 0);
		for (int look = 0; look < 2 && (!most || covered); ++look)
			for (size_t from = 0; from < std::min<size_t>(3, heads.size()) && most < heads.size() - from + covered; ++from)
			{
				std::fill(isIn.begin(), isIn.end(), char(0)); Rect body; bool any = false;
				for (size_t to = from; to < heads.size(); ++to)
				{
					for (int k : hang[size_t(heads[to])]) { const Rect r = at(N(k), out.pos[size_t(k)]); if (any) grow(body, r); else { body = r; any = true; } isIn[size_t(k)] = 1; }
					Rect full = body; const double pad = look ? 6 : 14; double top = 0;
					for (size_t q = 0; q < kids.size(); ++q) { bool all = true; for (int k : kids[q].second) all = all && isIn[size_t(k)]; if (all) { Rect z = B[size_t(kids[q].first)].r; if (z.y0 < full.y0) top = 6; grow(full, z); } }
					double font = look ? 12 : std::min(std::max(12.0, N(c).font), std::max(12.0, (full.w() + 2 * pad - 20) / (.74 * std::max(4, ts.longest)))); font = std::floor(std::min(font, 24.0));
					auto other = [&](int j) { return !isIn[size_t(id[size_t(j)])]; };
					auto box = [&](double w, int lines) { return Rect{full.x0 - pad, full.y0 - barHeight(font, lines) - 4 - top, full.x0 - pad + w, full.y1 + pad}; };
					auto clean = [&](const Rect& r, int lines)
					{
						if (S.any(r, other)) return false;
						const Rect bar{r.x0, r.y0, r.x1, r.y0 + barHeight(font, lines)};
						for (const Box& b : B) if (cuts(r, b.r) || touch(bar, Rect{b.r.x0, b.r.y0, b.r.x1, b.r.y0 + barHeight(b.font, textLines(b.title, b.r.w(), b.font))})) return false;
						return true;
					};
					// A text that does not fit is broken into more lines. A wider box is tried first, as far as there is room on the right, then a higher one.
					const double narrow = full.w() + 2 * pad; Rect r = box(narrow, ts.lines); const int broken = textLines(text(c), narrow, font); bool hides = broken > ts.lines, found = false;
					if (hides)
					{
						double wide = std::min(ts.longest * .74 * font + 21, std::max(narrow, 640.0)); const double x = r.x0;
						S.any(Rect{r.x0, r.y0, x + wide + 40, r.y1}, [&](int j) { if (other(j)) wide = std::min(wide, S.all()[size_t(j)].x0 - 40 - x); return false; });
						for (const Box& b : B) if (b.r.y0 < r.y1 && r.y0 < b.r.y1 && b.r.x1 > x + narrow) wide = std::min(wide, (b.r.x0 > x + narrow ? b.r.x0 : b.r.x1) - 8 - x);
						const int lines = textLines(text(c), wide, font);
						if (wide > narrow && lines <= 4 && clean(box(wide, lines), lines)) { r = box(wide, lines); found = true; }
						else if (broken <= 4 && clean(box(narrow, broken), broken)) { r = box(narrow, broken); found = true; }
						hides = !found;
					}
					if (!found && !clean(r, ts.lines)) { if (to - from > 24) break; continue; }
					if (to - from + 1 > most || (to - from + 1 == most && covered && !hides)) { most = to - from + 1; good = r; goodFont = font; covered = hides; goodIn.clear(); for (size_t e = from; e <= to; ++e) for (int k : hang[size_t(heads[e])]) goodIn.insert(k); }
				}
			}
		if (!most) { notes.push_back(c); continue; }
		add(good, text(c), 7, heads[0], 3, goodFont, c); kids.push_back({int(B.size()) - 1, std::vector<int>(goodIn.begin(), goodIn.end())}); ++out.commentsKept; out.commentsPartly += most < heads.size();
	}
	if (!notes.empty())
	{
		// Notes that hold no node, or found no clean room: a row above everything, in their old size.
		Rect all; bool any = false; for (const Rect& r : R) { if (any) grow(all, r); else { all = r; any = true; } } for (const Box& b : B) { if (any) grow(all, b.r); else { all = b.r; any = true; } }
		double x = all.x0, bottom = all.y0 - Between; std::reverse(notes.begin(), notes.end()); std::stable_sort(notes.begin(), notes.end(), [&](int a, int b) { return N(a).x < N(b).x; });
		if (!any) { for (int c : notes) { Box b; b.r = at(N(c)); b.title = text(c); b.comment = c; b.kind = 7; b.font = N(c).font; B.push_back(b); ++out.commentsKept; } }
		else for (int c : notes)
		{
			const bool empty = in[size_t(c)].empty(); const double w = empty ? N(c).w : std::min(N(c).w, 600.0), h = empty ? N(c).h : std::min(N(c).h, 160.0);
			Box b; b.r = Rect{x, bottom - h, x + w, bottom}; b.title = text(c); b.comment = c; b.kind = 7; b.font = N(c).font; B.push_back(b); x += w + 40; ++out.commentsKept; out.commentsPartly += !empty;
		}
	}
	for (const Box& b : B) if (b.comment >= 0) out.pos[size_t(b.comment)] = Point{b.r.x0, b.r.y0};
	if (o.wires != Wires::Leave) out.routes = route(applied(g, out), o);
	return out;
}

Graph applied(const Graph& g, const Result& r)
{
	Graph a = g; for (size_t i = 0; i < a.nodes.size(); ++i) { a.nodes[i].x = r.pos[i].x; a.nodes[i].y = r.pos[i].y; if (a.nodes[i].ours) a.nodes[i].w = a.nodes[i].h = 0; }
	for (const Box& b : r.boxes)
	{
		if (b.comment < 0) { Node c; c.comment = c.ours = true; a.nodes.push_back(c); }
		Node& c = b.comment < 0 ? a.nodes.back() : a.nodes[size_t(b.comment)];
		c.x = b.r.x0; c.y = b.r.y0; c.w = b.r.w(); c.h = b.r.h(); c.font = b.font; c.title = b.title;
	}
	return a;
}
}
