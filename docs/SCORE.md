# The score

`Check graph` gives a graph a number from 0 to 100 without changing it. It counts things that make a graph hard to read. It says nothing about whether the logic is good.

A graph starts at 100 and loses points:

| What is counted | Most it can cost | Full cost is reached at |
|---|---|---|
| Pairs of nodes that lie on top of each other | 30 | 1 pair per 10 nodes |
| Wires that run behind a node | 25 | 1 in 4 wires |
| Crossings between wires | 20 | 3 per wire |
| Wires that run backwards (right to left) | 10 | 1 in 4 wires |
| Long wires | 10 | 2,400 units on average; up to 400 is free |
| Comment boxes that cut through each other or through a node | 5 | 1 per 2 boxes |

Below the full cost the loss grows evenly: 1 hidden wire in 8 costs 12.5 points.

**What this means in practice**

- Wires are measured along the curve the editor really draws, not along a straight line between two pins.
- Two wires that share a node do not count as crossing each other. A wire may touch the two nodes it connects, but it counts as hidden when it passes behind one of them.
- Loops need at least one wire that runs backwards, so a graph with loops may not reach 100.
- The weights are a choice, not a law. They live in one place, at the end of `Source/UnspaghettiCore/Private/Measure.cpp`.
- Scores can only be compared when the node sizes come from the same place. Inside Unreal the real sizes are used; the command-line tool uses the sizes in the file.
